//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Game-specific impact effect hooks
//
//=============================================================================
#include "cbase.h"
#include "fx.h"
#include "c_te_effect_dispatch.h"
#include "clientsideeffects.h"
#include "particles_simple.h"
#include "ClientEffectPrecacheSystem.h"
#include "vstdlib/random.h"

CLIENTEFFECT_REGISTER_BEGIN( PrecacheCombineMuzzle )
	CLIENTEFFECT_MATERIAL( "effects/combinemuzzle1" )
	CLIENTEFFECT_MATERIAL( "effects/combinemuzzle2" )
	CLIENTEFFECT_MATERIAL( "effects/strider_muzzle" )
	CLIENTEFFECT_MATERIAL( "effects/gunshiptracer" )
	CLIENTEFFECT_MATERIAL( "sprites/ar2_muzzle1" )
	CLIENTEFFECT_MATERIAL( "effects/combinemuzzle2_nocull" )
CLIENTEFFECT_REGISTER_END()

extern Vector GetTracerOrigin( const CEffectData &data );

static void AR2TracerCallback( const CEffectData &data )
{
	Vector start = GetTracerOrigin( data );
	Vector direction = data.m_vOrigin - start;
	float distance = VectorNormalize( direction );
	if ( distance < 128.0f )
		return;

	float velocity = data.m_flScale > 0 ? data.m_flScale : 8000.0f;
	float length = random->RandomFloat( 128.0f, 256.0f );
	FX_AddDiscreetLine( start, direction, velocity, length, distance, random->RandomFloat( 0.5f, 1.5f ),
		( distance + length ) / velocity, "effects/gunshiptracer" );
}

DECLARE_CLIENT_EFFECT( "AR2Tracer", AR2TracerCallback );

static void AirboatTracer( const CEffectData &data, bool heavy )
{
	Vector start = GetTracerOrigin( data );
	Vector dir = data.m_vOrigin - start;
	float distance = VectorNormalize( dir );
	if ( distance <= 64.0f )
		return;

	float speed = data.m_flScale > 0 ? data.m_flScale : ( heavy ? 8000.0f : 10000.0f );
	float length = heavy ? random->RandomFloat( 300, 400 ) : random->RandomFloat( 256, 384 );
	FX_AddDiscreetLine( start, dir, speed, length, distance, heavy ? 5.0f : 2.0f,
		( distance + length ) / speed, "effects/gunshiptracer" );
}

static void AirboatGunTracerCallback( const CEffectData &data ) { AirboatTracer( data, false ); }
static void AirboatGunHeavyTracerCallback( const CEffectData &data ) { AirboatTracer( data, true ); }
DECLARE_CLIENT_EFFECT( "AirboatGunTracer", AirboatGunTracerCallback );
DECLARE_CLIENT_EFFECT( "AirboatGunHeavyTracer", AirboatGunHeavyTracerCallback );

static void AirboatMuzzleFlashCallback( const CEffectData &data )
{
	C_BaseEntity *model = ClientEntityList().GetEnt( data.m_nEntIndex );
	Vector origin, forward;
	QAngle angles;
	if ( !model || !model->GetAttachment( data.m_nHitBox, origin, angles ) )
		return;
	AngleVectors( angles, &forward );
	CSmartPtr<CSimpleEmitter> emitter = CSimpleEmitter::Create( "AirboatMuzzleFlash" );
	emitter->SetSortOrigin( origin );
	PMaterialHandle flashes[] = { emitter->GetPMaterial( "effects/combinemuzzle1" ),
		emitter->GetPMaterial( "effects/combinemuzzle2" ), emitter->GetPMaterial( "sprites/ar2_muzzle1" ) };

	float scale = random->RandomFloat( 0.75f, 2.5f );
	for ( int i = 0; i <= 6; ++i )
	{
		Vector pos = origin + forward * ( i * 6.0f * scale );
		int material = i ? random->RandomInt( 0, 1 ) : 2;
		SimpleParticle *p = (SimpleParticle *)emitter->AddParticle( sizeof( SimpleParticle ), flashes[material], pos );
		if ( !p )
			return;
		p->m_flLifetime = 0;
		p->m_flDieTime = i ? 0.01f : 0.05f;
		p->m_vecVelocity.Init();
		p->m_uchColor[0] = p->m_uchColor[1] = p->m_uchColor[2] = 255;
		p->m_uchStartAlpha = 255;
		p->m_uchEndAlpha = 128;
		float size = i ? random->RandomFloat( 6, 8 ) * ( 9 - i ) * scale / 7 : random->RandomFloat( 16, 24 );
		p->m_uchStartSize = p->m_uchEndSize = (unsigned char)size;
		p->m_flRoll = i ? random->RandomInt( 0, 360 ) : 60 * random->RandomInt( 0, 5 );
		p->m_flRollDelta = 0;
	}
}
DECLARE_CLIENT_EFFECT( "AirboatMuzzleFlash", AirboatMuzzleFlashCallback );

static void CombineMuzzleFlashCallback( const CEffectData &data )
{
	C_BaseEntity *model = ClientEntityList().GetEnt( data.m_nEntIndex );
	Vector origin;
	QAngle angles;
	if ( !model || !model->GetAttachment( data.m_nHitBox, origin, angles ) )
		return;

	CSmartPtr<CSimpleEmitter> emitter = CSimpleEmitter::Create( "CombineMuzzleFlash" );
	emitter->SetSortOrigin( origin );
	PMaterialHandle flashes[] = { emitter->GetPMaterial( "effects/combinemuzzle1" ),
		emitter->GetPMaterial( "effects/combinemuzzle2" ), emitter->GetPMaterial( "effects/strider_muzzle" ) };

	Vector forward, right, up;
	AngleVectors( angles, &forward, &right, &up );
	Vector rays[] = { forward, right - up, -right - up, up, vec3_origin };
	// Reduce overlap of the additive sprites when viewed from the controls.
	float scale = random->RandomFloat( 1.0f, 1.5f );
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	bool close = player && ( player->EyePosition() - origin ).LengthSqr() < 96.0f * 96.0f;
	if ( close )
		scale *= 0.65f;

	// One forward burst, three side bursts and a fading central glow.
	for ( int ray = 0; ray < ARRAYSIZE( rays ); ++ray )
	{
		bool center = ray == 4;
		float speed = random->RandomFloat( 50, 150 ) * ( ray == 0 ? 1.0f : 0.25f );
		for ( int i = 1; i <= ( center ? 1 : 5 ); ++i )
		{
			Vector pos = origin + rays[ray] * ( i * scale * ( ray == 0 ? 2 : 1 ) );
			int material = center ? 2 : random->RandomInt( 0, 1 );
			SimpleParticle *p = (SimpleParticle *)emitter->AddParticle( sizeof( SimpleParticle ), flashes[material], pos );
			if ( !p )
				return;

			p->m_flLifetime = 0;
			p->m_flDieTime = center ? random->RandomFloat( 0.3f, 0.4f ) : ( ray == 0 ? 0.1f : 0.2f );
			p->m_vecVelocity = rays[ray] * speed;
			p->m_uchColor[0] = p->m_uchColor[1] = p->m_uchColor[2] = 255;
			p->m_uchStartAlpha = close ? 128 : 255;
			p->m_uchEndAlpha = 0;
			float size = center ? random->RandomFloat( 12, 16 ) : ( ray == 0 ?
				random->RandomFloat( 6, 8 ) * ( 7.5f - i ) / 6 : random->RandomFloat( 2, 4 ) * ( 6 - i ) / 3 );
			p->m_uchStartSize = (unsigned char)max( 1.0f, size * scale );
			p->m_uchEndSize = center ? 0 : p->m_uchStartSize;
			p->m_flRoll = random->RandomFloat( 0, 360 );
			p->m_flRollDelta = 0;
		}
	}
}

DECLARE_CLIENT_EFFECT( "CombineMuzzleFlash", CombineMuzzleFlashCallback );

//-----------------------------------------------------------------------------
// Purpose: Gunship's Tracer
//-----------------------------------------------------------------------------
void GunshipTracerCallback( const CEffectData &data )
{
	float flVelocity = data.m_flScale;
	bool bWhiz = (data.m_fFlags & TRACER_FLAG_WHIZ);
	FX_GunshipTracer( (Vector&)data.m_vStart, (Vector&)data.m_vOrigin, flVelocity, bWhiz );
}

DECLARE_CLIENT_EFFECT( "GunshipTracer", GunshipTracerCallback );


//-----------------------------------------------------------------------------
// Purpose: Strider's Tracer
//-----------------------------------------------------------------------------
void StriderTracerCallback( const CEffectData &data )
{
	float flVelocity = data.m_flScale;
	bool bWhiz = (data.m_fFlags & TRACER_FLAG_WHIZ);
	FX_StriderTracer( (Vector&)data.m_vStart, (Vector&)data.m_vOrigin, flVelocity, bWhiz );
}

DECLARE_CLIENT_EFFECT( "StriderTracer", StriderTracerCallback );


//-----------------------------------------------------------------------------
// Purpose: Gauss Gun's Tracer
//-----------------------------------------------------------------------------
void GaussTracerCallback( const CEffectData &data )
{
	float flVelocity = data.m_flScale;
	bool bWhiz = (data.m_fFlags & TRACER_FLAG_WHIZ);
	FX_GaussTracer( (Vector&)data.m_vStart, (Vector&)data.m_vOrigin, flVelocity, bWhiz );
}

DECLARE_CLIENT_EFFECT( "GaussTracer", GaussTracerCallback );
