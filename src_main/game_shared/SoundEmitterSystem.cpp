//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include <KeyValues.h>
#include "filesystem.h"
#include "engine/IEngineSound.h"
#include "SoundEmitterSystem/isoundemittersystembase.h"
#include "igamesystem.h"

#ifndef CLIENT_DLL
#include "envmicrophone.h"
#endif

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
extern ISoundEmitterSystemBase *soundemitterbase;

class CSoundEmitterSystem : public CAutoGameSystem
{
public:
	CSoundEmitterSystem()
	{
	}

	static gender_t GetActorGender( int index )
	{
		CBaseEntity *actor = (index > 0 && index < MAX_EDICTS) ? CBaseEntity::Instance( index ) : NULL;
		const char *model = actor && actor->GetModelName() != NULL_STRING ? STRING( actor->GetModelName() ) : NULL;
		gender_t gender = soundemitterbase->GetActorGender( model );
		// Beta models can use $gender without an entry in global_actors.txt.
		if ( gender == GENDER_NONE && model )
			return Q_stristr( model, "female" ) ? GENDER_FEMALE : GENDER_MALE;
		return gender;
	}

	virtual bool Init()
	{
		Assert( soundemitterbase );
		return soundemitterbase->ModInit();
	}

	virtual void Shutdown()
	{
		Assert( soundemitterbase );
		soundemitterbase->ModShutdown();
	}

	// Precache all wave files referenced in wave or rndwave keys
	virtual void LevelInitPreEntity()
	{
		char mapname[ 256 ];
#if !defined( CLIENT_DLL )
		Q_snprintf( mapname, sizeof( mapname ), "maps/%s", STRING( gpGlobals->mapname ) );
#else
		Q_strncpy( mapname, engine->GetLevelName(), sizeof( mapname ) );
#endif

		V_FixSlashes( mapname, '/' );
		Q_strnlwr( mapname, sizeof( mapname ) );

		// Load in any map specific overrides
		char scriptfile[ 512 ];
		V_StripExtension( mapname, scriptfile, sizeof( scriptfile ) );
		V_strncat( scriptfile, "_level_sounds.txt", sizeof( scriptfile ), COPY_ALL_CHARACTERS );

		if ( filesystem->FileExists( scriptfile, "GAME" ) )
		{
			soundemitterbase->AddSoundOverrides( scriptfile );
		}

#if !defined( CLIENT_DLL )
		for ( int i=soundemitterbase->First(); i != soundemitterbase->InvalidIndex(); i=soundemitterbase->Next( i ) )
		{
			CSoundParametersInternal *pParams = soundemitterbase->InternalGetParametersForSound( i );
			if ( pParams->ShouldPreload() )
			{
				InternalPrecacheWaves( i );
			}
		}
#endif
	}

	virtual void LevelInitPostEntity()
	{
	}

	virtual void LevelShutdownPostEntity()
	{
		soundemitterbase->ClearSoundOverrides();
	}

	void InternalPrecacheWaves( int soundIndex, bool preload = false )
	{
		CSoundParametersInternal *internal = soundemitterbase->InternalGetParametersForSound( soundIndex );
		if ( !internal )
			return;

		int waveCount = internal->NumSoundNames();
		if ( !waveCount )
		{
			DevMsg( "CSoundEmitterSystem:  sounds.txt entry '%s' has no waves listed under 'wave' or 'rndwave' key!!!\n",
				soundemitterbase->GetSoundName( soundIndex ) );
		}
		else
		{
			for( int wave = 0; wave < waveCount; wave++ )
			{
				enginesound->PrecacheSound( soundemitterbase->GetWaveName( internal->GetSoundNames()[ wave ].symbol ), preload );
			}
		}
	}

	void PrecacheSoundScript( const char *scriptfile )
	{
		for ( int i = soundemitterbase->First(); i != soundemitterbase->InvalidIndex(); i = soundemitterbase->Next( i ) )
		{
			if ( !Q_stricmp( soundemitterbase->GetSourceFileForSound( i ), scriptfile ) )
				InternalPrecacheWaves( i );
		}
	}

	void PrecacheScriptSound( const char *soundname, bool preload )
	{
		int soundIndex = soundemitterbase->GetSoundIndex( soundname );
		if ( soundemitterbase->IsValidIndex( soundIndex ) )
			InternalPrecacheWaves( soundIndex, preload );
	}

	void EmitSound( IRecipientFilter& filter, int entindex, const char *soundname, float flVolume, int iFlags, int iPitch, const Vector *pOrigin, float soundtime /*= 0.0f*/ )
	{
		// Pull data from parameters
		CSoundParameters params;

		if ( !soundemitterbase->GetParametersForSound( soundname, params, GetActorGender( entindex ), true ) )
		{
			return;
		}

		if ( !params.soundname[0] )
			return;

		if ( !Q_strncasecmp( params.soundname, "vo", 2 ) &&
			!( params.channel == CHAN_STREAM ||
			   params.channel == CHAN_VOICE ) )
		{
			DevMsg( "EmitSound:  Voice .wav file %s doesn't specify CHAN_VOICE or CHAN_STREAM for sound %s\n",
				params.soundname, soundname );
		}

		// handle SND_CHANGEPITCH/SND_CHANGEVOL and other sound flags.etc.
		if( iFlags & SND_CHANGE_PITCH )
		{
			params.pitch = iPitch;
		}

		if( iFlags & SND_CHANGE_VOL )
		{
			params.volume = flVolume;
		}

#if !defined( CLIENT_DLL )
		// Loop through all registered microphones and tell them the sound was just played
		int iCount = g_Microphones.Count();
		bool bSwallowed = false;
		for ( int i = 0; i < iCount; i++ )
		{
			if ( g_Microphones[i] )
			{
				if ( g_Microphones[i]->SoundPlayed( entindex, params.soundname, params.soundlevel, params.volume, iFlags, params.pitch, pOrigin, soundtime ) )
				{
					// Microphone told us to swallow it
					bSwallowed = true;
				}
			}
		}
		if ( bSwallowed )
			return;
#endif

		float st = soundtime;
		if ( !st &&
			params.delay_msec != 0 )
		{
			st = gpGlobals->curtime + (float)params.delay_msec / 1000.f;
		}

		enginesound->EmitSound( 
			filter, 
			entindex, 
			params.channel, 
			params.soundname,
			params.volume,
			(soundlevel_t)params.soundlevel,
			iFlags,
			params.pitch,
			pOrigin,
			NULL,
			true,
			st );
	}

	void EmitAmbientSound( CBaseEntity *entity, const Vector& origin, const char *soundname, float flVolume, int iFlags, int iPitch, float soundtime /*= 0.0f*/ )
	{
		// Pull data from parameters
		CSoundParameters params;

		if ( !soundemitterbase->GetParametersForSound( soundname, params, entity ? GetActorGender( entity->entindex() ) : GENDER_NONE, true ) )
		{
			return;
		}

		if( iFlags & SND_CHANGE_PITCH )
		{
			params.pitch = iPitch;
		}

		if( iFlags & SND_CHANGE_VOL )
		{
			params.volume = flVolume;
		}

#if defined( CLIENT_DLL )
		enginesound->EmitAmbientSound( params.soundname, params.volume, params.pitch, iFlags, soundtime );
#else
		engine->EmitAmbientSound( entity->edict(), origin, params.soundname, params.volume, params.soundlevel, iFlags, params.pitch, soundtime );
#endif
	}

	void StopSound( int entindex, const char *soundname )
	{
		// Pull data from parameters
		CSoundParameters params;
		if ( !soundemitterbase->GetParametersForSound( soundname, params, GetActorGender( entindex ) ) )
		{
			return;
		}

		if ( !params.soundname[ 0 ] )
			return;

		// TODO:  SND_CHANGEPITCH/SND_CHANGEVOL and other sound flags need persistent state to handle modulation, etc.
		enginesound->StopSound( 
			entindex, 
			params.channel, 
			params.soundname );
	}

	// HACK:  Pass all sound calls through here so that if the sample doesn't end in .wav, we can try to play it from
	// sounds.txt as a named token, instead
	void EmitSound( IRecipientFilter& filter, int iEntIndex, int iChannel, const char *pSample, 
		float flVolume, float flAttenuation, int iFlags, int iPitch, 
		const Vector *pOrigin, float soundtime /*= 0.0f*/ )
	{
		if ( pSample && ( Q_stristr( pSample, ".wav" ) || pSample[0] == '!' ) )
		{
			enginesound->EmitSound( filter, iEntIndex, iChannel, pSample, flVolume, flAttenuation, iFlags, iPitch, pOrigin, NULL, true, soundtime );
		}
		else
		{
			// Look it up in sounds.txt and ignore other parameters
			EmitSound( filter, iEntIndex, pSample, flVolume, iFlags, iPitch, pOrigin, soundtime );
		}
	}

	void EmitSound( IRecipientFilter& filter, int iEntIndex, int iChannel, const char *pSample, 
		float flVolume, soundlevel_t iSoundlevel, int iFlags, int iPitch, const Vector *pOrigin, float soundtime /*= 0.0f*/ )
	{
		if ( pSample && ( Q_stristr( pSample, ".wav" ) || pSample[0] == '!' ) )
		{
			enginesound->EmitSound( filter, iEntIndex, iChannel, pSample, flVolume, iSoundlevel, iFlags, iPitch, pOrigin, NULL, true, soundtime );
		}
		else
		{
			// Look it up in sounds.txt and ignore other parameters
			EmitSound( filter, iEntIndex, pSample, flVolume, iFlags, iPitch, pOrigin, soundtime );
		}
	}

	void StopSound( int iEntIndex, int iChannel, const char *pSample )
	{
		if ( pSample && ( Q_stristr( pSample, ".wav" ) || pSample[0] == '!' ) )
		{
			enginesound->StopSound( iEntIndex, iChannel, pSample );
		}
		else
		{
			// Look it up in sounds.txt and ignore other parameters
			StopSound( iEntIndex, pSample );
		}
	}

	void EmitAmbientSound( CBaseEntity *entity, const Vector &origin, const char *pSample, float volume, soundlevel_t soundlevel, int flags, int pitch, float soundtime /*= 0.0f*/ )
	{
		if ( pSample && Q_stristr( pSample, ".wav" ) )
		{
#if defined( CLIENT_DLL )
			enginesound->EmitAmbientSound( pSample, volume, pitch, flags, soundtime );
#else
			engine->EmitAmbientSound( entity->pev, origin, pSample, volume, soundlevel, flags, pitch, soundtime );
#endif
		}
		else
		{
			EmitAmbientSound( entity, origin, pSample, volume, flags, pitch, soundtime );
		}
	}
};

static CSoundEmitterSystem g_SoundEmitterSystem;

#if defined( CLIENT_DLL )
CON_COMMAND( cl_soundemitter_flush, "Flushes the sounds.txt system (client only)" )
#else
CON_COMMAND( sv_soundemitter_flush, "Flushes the sounds.txt system (server only)" )
#endif
{
	// save the current soundscape
	// kill the system
	g_SoundEmitterSystem.Shutdown();

	// restart the system
	g_SoundEmitterSystem.Init();

#if !defined( CLIENT_DLL )
	// Redo precache all .wav files... (this should work now that we have dynamic string tables)
	g_SoundEmitterSystem.LevelInitPreEntity();
#endif

	// TODO:  when we go to a handle system, we'll need to invalidate handles somehow
}

#if !defined( CLIENT_DLL )
CON_COMMAND( sv_soundemitter_filecheck, "Report missing .wav files for sounds and game_sounds files." )
{
	int missing = soundemitterbase->CheckForMissingWavFiles( true );
	DevMsg( "---------------------------\nTotal missing files %i\n", missing );
}
#endif
//-----------------------------------------------------------------------------
// Purpose:  Non-static override for doing the general case of CPASAttenuationFilter( this ), and EmitSound( filter, entindex(), etc. );
// Input  : *soundname - 
//-----------------------------------------------------------------------------
void CBaseEntity::EmitSound( const char *soundname, float soundtime /*= 0.0f*/ )
{
	CPASAttenuationFilter filter( this, soundname );
	EmitSound( filter, entindex(), soundname, NULL, soundtime );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *soundname - 
//-----------------------------------------------------------------------------
void CBaseEntity::StopSound( const char *soundname )
{
	StopSound( entindex(), soundname );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : filter - 
//			iEntIndex - 
//			*soundname - 
//			*pOrigin - 
//-----------------------------------------------------------------------------
void CBaseEntity::EmitSound( IRecipientFilter& filter, int iEntIndex, const char *soundname, const Vector *pOrigin /*= NULL*/, float soundtime /*= 0.0f*/ )
{
	g_SoundEmitterSystem.EmitSound( filter, iEntIndex, soundname, 0.0, 0, 0, pOrigin, soundtime );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : iEntIndex - 
//			*soundname - 
//-----------------------------------------------------------------------------
void CBaseEntity::StopSound( int iEntIndex, const char *soundname )
{
	g_SoundEmitterSystem.StopSound( iEntIndex, soundname );
}

void CBaseEntity::EmitSound( IRecipientFilter& filter, int iEntIndex, int iChannel, const char *pSample, 
	float flVolume, float flAttenuation, int iFlags /* = 0*/, int iPitch /*= PITCH_NORM*/, 
	const Vector *pOrigin /*= NULL*/, float soundtime /*= 0.0f*/ )
{
	g_SoundEmitterSystem.EmitSound( filter, iEntIndex, iChannel, pSample, flVolume, flAttenuation, iFlags, iPitch, pOrigin, soundtime );
}

void CBaseEntity::EmitSound( IRecipientFilter& filter, int iEntIndex, int iChannel, const char *pSample, 
	float flVolume, soundlevel_t iSoundlevel, int iFlags /* = 0*/, int iPitch /*= PITCH_NORM*/, 
	const Vector *pOrigin /*= NULL*/, float soundtime /*= 0.0f*/ )
{
	g_SoundEmitterSystem.EmitSound( filter, iEntIndex, iChannel, pSample, flVolume, iSoundlevel, iFlags, iPitch, pOrigin, soundtime );
}

void CBaseEntity::StopSound( int iEntIndex, int iChannel, const char *pSample )
{
	g_SoundEmitterSystem.StopSound( iEntIndex, iChannel, pSample );
}

soundlevel_t CBaseEntity::LookupSoundLevel( const char *soundname )
{
	return soundemitterbase->LookupSoundLevel( soundname );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *entity - 
//			origin - 
//			flags - 
//			*soundname - 
//-----------------------------------------------------------------------------
void CBaseEntity::EmitAmbientSound( CBaseEntity *entity, const Vector& origin, const char *soundname, int flags, float soundtime /*= 0.0f*/ )
{
	g_SoundEmitterSystem.EmitAmbientSound( entity, origin, soundname, 0.0, flags, 0, soundtime );
}

// HACK HACK:  Do we need to pull the entire SENTENCEG_* wrapper over to the client .dll?
#if defined( CLIENT_DLL )
int SENTENCEG_Lookup(const char *sample)
{
	return engine->SentenceIndexFromName( sample + 1 );
}
#endif

void UTIL_EmitAmbientSound( CBaseEntity *entity, const Vector &vecOrigin, const char *samp, float vol, soundlevel_t soundlevel, int fFlags, int pitch, float soundtime /*= 0.0f*/ )
{
	if (samp && *samp == '!')
	{
		int sentenceIndex = SENTENCEG_Lookup(samp);
		if (sentenceIndex >= 0)
		{
			char name[32];
			Q_snprintf( name, sizeof(name), "!%d", sentenceIndex );
#if !defined( CLIENT_DLL )
			engine->EmitAmbientSound( entity->pev, vecOrigin, name, vol, soundlevel, fFlags, pitch, soundtime );
#else
			enginesound->EmitAmbientSound( name, vol, pitch, fFlags, soundtime );
#endif
		}
	}
	else
	{
		g_SoundEmitterSystem.EmitAmbientSound( entity, vecOrigin, samp, vol, soundlevel, fFlags, pitch, soundtime );
	}
}

const char *UTIL_TranslateSoundName( const char *soundname )
{
	Assert( soundname );

	if ( Q_stristr( soundname, ".wav" ) )
		return soundname;

	return soundemitterbase->GetWavFileForSound( soundname, GENDER_NONE );
}

bool CBaseEntity::GetParametersForSound( const char *soundname, CSoundParameters &params )
{
	return soundemitterbase->GetParametersForSound( soundname, params, GENDER_NONE );
}

const char *CBaseEntity::GetWavFileForSound( const char *soundname )
{
	return soundemitterbase->GetWavFileForSound( soundname, GENDER_NONE );
}

void CBaseEntity::PrecacheSoundScript( const char *scriptfile )
{
// Ignore this on the client
#if !defined( CLIENT_DLL )
	g_SoundEmitterSystem.PrecacheSoundScript( scriptfile );
#endif
}

void CBaseEntity::PrecacheScriptSound( const char *soundname, bool preload /*= false*/ )
{
#if !defined( CLIENT_DLL )
	g_SoundEmitterSystem.PrecacheScriptSound( soundname, preload );
#endif
}
