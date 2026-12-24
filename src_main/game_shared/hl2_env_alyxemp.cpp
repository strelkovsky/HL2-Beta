// Orange Box EMP tool used by the Nova Prospekt choreography.
#include "cbase.h"
#ifdef CLIENT_DLL
#include "particles_simple.h"
#else
#include "beam_shared.h"
#endif
#include "tier0/memdbgon.h"

enum { EMP_OFF, EMP_CHARGING, EMP_DISCHARGING };

#ifndef CLIENT_DLL
static const char *const s_empBeam = "effects/laser1.vmt";

class CAlyxEmpEffect : public CBaseEntity
{
	DECLARE_CLASS( CAlyxEmpEffect, CBaseEntity );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	void Precache()
	{
		engine->PrecacheModel( s_empBeam );
		PrecacheScriptSound( "AlyxEMP.Charge" );
		PrecacheScriptSound( "AlyxEMP.Discharge" );
		PrecacheScriptSound( "AlyxEMP.Stop" );
	}

	void Spawn()
	{
		Precache();
		AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	}

	void UpdateOnRemove()
	{
		RemoveBeam();
		BaseClass::UpdateOnRemove();
	}

	void RemoveBeam()
	{
		if ( m_hBeam )
			UTIL_Remove( m_hBeam );
		m_hBeam = NULL;
	}

	void InputSetTargetEnt( inputdata_t &data )
	{
		m_strTargetName = AllocPooledString( data.value.String() );
	}

	void InputStartCharge( inputdata_t &data )
	{
		RemoveBeam();
		m_nState = EMP_CHARGING;
		m_flStartTime = gpGlobals->curtime;
		m_flDuration = data.value.Float();
		EmitSound( "AlyxEMP.Charge" );
	}

	void InputStartDischarge( inputdata_t & )
	{
		m_nState = EMP_DISCHARGING;
		m_flStartTime = gpGlobals->curtime;
		EmitSound( "AlyxEMP.Discharge" );

		if ( m_hBeam || m_strTargetName == NULL_STRING )
			return;
		CBaseEntity *target = gEntList.FindEntityByName( NULL, m_strTargetName, this );
		if ( !target )
		{
			DevWarning( 1, "EMP target %s not found\n", STRING( m_strTargetName ) );
			return;
		}

		CBeam *beam = CBeam::BeamCreate( s_empBeam, 8 );
		if ( !beam )
			return;
		m_hBeam = beam;
		beam->PointEntInit( target->GetAbsOrigin(), this );
		beam->SetStartEntity( target );
		beam->SetWidth( 4 );
		beam->SetEndWidth( 8 );
		beam->SetBrightness( 255 );
		beam->SetColor( 255, 255, 255 );
		beam->SetNoise( 16 );
		beam->RelinkBeam();

		Vector dir = GetAbsOrigin() - target->GetAbsOrigin();
		VectorNormalize( dir );
		CPVSFilter filter( target->GetAbsOrigin() );
		te->GaussExplosion( filter, 0, target->GetAbsOrigin() - dir * 4, RandomVector( -1, 1 ), 0 );
		DevMsg( 2, "Alyx EMP discharge to %s\n", target->GetDebugName() );
	}

	void InputStop( inputdata_t &data )
	{
		RemoveBeam();
		m_nState = EMP_OFF;
		m_flStartTime = gpGlobals->curtime;
		m_flDuration = data.value.Float();
		EmitSound( "AlyxEMP.Stop" );
	}

	CNetworkVar( int, m_nState );
	CNetworkVar( float, m_flStartTime );
	CNetworkVar( float, m_flDuration );
	string_t m_strTargetName;
	EHANDLE m_hBeam;
};

LINK_ENTITY_TO_CLASS( env_alyxemp, CAlyxEmpEffect );
BEGIN_DATADESC( CAlyxEmpEffect )
	DEFINE_KEYFIELD( CAlyxEmpEffect, m_strTargetName, FIELD_STRING, "EndTargetName" ),
	DEFINE_FIELD( CAlyxEmpEffect, m_nState, FIELD_INTEGER ),
	DEFINE_FIELD( CAlyxEmpEffect, m_flStartTime, FIELD_TIME ),
	DEFINE_FIELD( CAlyxEmpEffect, m_flDuration, FIELD_FLOAT ),
	DEFINE_FIELD( CAlyxEmpEffect, m_hBeam, FIELD_EHANDLE ),
	DEFINE_INPUTFUNC( CAlyxEmpEffect, FIELD_STRING, "SetTargetEnt", InputSetTargetEnt ),
	DEFINE_INPUTFUNC( CAlyxEmpEffect, FIELD_FLOAT, "StartCharge", InputStartCharge ),
	DEFINE_INPUTFUNC( CAlyxEmpEffect, FIELD_VOID, "StartDischarge", InputStartDischarge ),
	DEFINE_INPUTFUNC( CAlyxEmpEffect, FIELD_FLOAT, "Stop", InputStop ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CAlyxEmpEffect, DT_AlyxEmpEffect )
	SendPropInt( SENDINFO( m_nState ), 8, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO( m_flDuration ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flStartTime ), 0, SPROP_NOSCALE ),
END_SEND_TABLE()

#else

class C_AlyxEmpEffect : public C_BaseEntity
{
	DECLARE_CLASS( C_AlyxEmpEffect, C_BaseEntity );
	DECLARE_CLIENTCLASS();
public:
	void OnDataChanged( DataUpdateType_t type )
	{
		BaseClass::OnDataChanged( type );
		if ( type == DATA_UPDATE_CREATED )
			m_spawn.Init( 32 );
		SetNextClientThink( m_nState == EMP_OFF ? CLIENT_THINK_NEVER : CLIENT_THINK_ALWAYS );
	}

	void Emit( float life, int alpha, int start, int end, const Vector &velocity )
	{
		SimpleParticle *p = (SimpleParticle *)m_emitter->AddParticle( sizeof( SimpleParticle ),
			m_emitter->GetPMaterial( "effects/ar2_altfire1b" ), GetAbsOrigin() );
		if ( !p )
			return;
		p->m_vecVelocity = velocity;
		p->m_flDieTime = life;
		p->m_flLifetime = 0;
		p->m_flRoll = random->RandomInt( 0, 360 );
		p->m_flRollDelta = 0;
		p->m_uchColor[0] = p->m_uchColor[1] = p->m_uchColor[2] = p->m_uchStartAlpha = alpha;
		p->m_uchEndAlpha = 0;
		p->m_uchStartSize = start;
		p->m_uchEndSize = end;
	}

	void ClientThink()
	{
		float dt = gpGlobals->frametime;
		if ( dt <= 0 || m_nState == EMP_OFF || IsDormant() )
			return;
		if ( !m_emitter.IsValid() )
			m_emitter = CSimpleEmitter::Create( "AlyxEMP" );
		if ( !m_emitter.IsValid() )
			return;
		m_emitter->SetSortOrigin( GetAbsOrigin() );
		while ( m_spawn.NextEvent( dt ) )
		{
			if ( m_nState == EMP_CHARGING )
			{
				float t = m_flDuration > 0 ? clamp( ( gpGlobals->curtime - m_flStartTime ) / m_flDuration, 0.0f, 1.0f ) : 1.0f;
				Emit( 0.1f, int(255*t), int(2*t), int(4*t), vec3_origin );
			}
			else
			{
				Emit( 0.25f, 64, 16, 0, vec3_origin );
				Emit( 0.1f, 128, 0, 8, vec3_origin );
				Emit( 0.2f, 255, 4, 0, RandomVector( -32, 32 ) );
			}
		}
	}

	int m_nState;
	float m_flStartTime, m_flDuration;
	TimedEvent m_spawn;
	CSmartPtr<CSimpleEmitter> m_emitter;
};

IMPLEMENT_CLIENTCLASS_DT( C_AlyxEmpEffect, DT_AlyxEmpEffect, CAlyxEmpEffect )
	RecvPropInt( RECVINFO( m_nState ) ),
	RecvPropFloat( RECVINFO( m_flDuration ) ),
	RecvPropFloat( RECVINFO( m_flStartTime ) ),
END_RECV_TABLE()

#endif
