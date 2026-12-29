//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
//=============================================================================//

#include "cbase.h"
#include "npcevent.h"
#include "prisoner_pod_view.h"
#include "vehicle_base.h"
#include "engine/IEngineSound.h"
#include "in_buttons.h"
#include "soundenvelope.h"
#include "soundent.h"
#include "physics_saverestore.h"
#include "vphysics/constraints.h"
#include "vcollide_parse.h"
#include "ndebugoverlay.h"
#include "hl2_player.h"
#include "props.h"

// memdbgon must be the last include file in a .cpp file!!!

#define VEHICLE_HITBOX_DRIVER 1
enum { AE_POD_OPEN = 1, AE_POD_CLOSE = 2 };

class CPrisonerPodServerVehicle : public CBaseServerVehicle
{
public:
	void GetVehicleViewPosition( int nRole, Vector *pAbsOrigin, QAngle *pAbsAngles );
	void ItemPostFrame( CBasePlayer *pPlayer );
	float DamageModifier( CTakeDamageInfo &info )
	{
		int damage = info.GetDamageType();
		return (damage & DMG_VEHICLE) || !(damage & (DMG_RADIATION | DMG_BLAST)) ? 1.0f : 0.0f;
	}
	bool NPC_CanDrive() { return false; }
};

class CPropVehiclePrisonerPod : public CPhysicsProp, public IDrivableVehicle
{
	DECLARE_CLASS( CPropVehiclePrisonerPod, CPhysicsProp );
public:
	DECLARE_DATADESC();
	DECLARE_SERVERCLASS();

	CPropVehiclePrisonerPod() { m_ServerVehicle.SetVehicle( this ); }
	void Precache();
	void Spawn();
	void Activate() override;
	void Think();
	int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE; }
	bool OverridePropdata() { return true; }
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	Vector BodyTarget( const Vector &posSrc, bool bNoisy = true );
	void TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr );
	int OnTakeDamage( const CTakeDamageInfo &info );
	void GetVectors( Vector *pForward, Vector *pRight, Vector *pUp ) const;
	void HandleAnimEvent( animevent_t *pEvent );

	void InputEnterVehicleImmediate( inputdata_t &inputdata );
	void InputEnterVehicle( inputdata_t &inputdata );
	void InputExitVehicle( inputdata_t &inputdata );
	void InputLock( inputdata_t &inputdata );
	void InputUnlock( inputdata_t &inputdata );
	void InputOpen( inputdata_t &inputdata );
	void InputClose( inputdata_t &inputdata );

	IServerVehicle *GetServerVehicle() { return &m_ServerVehicle; }
	CBaseEntity *GetDriver() { return m_hPlayer; }
	void ProcessMovement( CBasePlayer *, CMoveData * ) {}
	void FinishMove( CBasePlayer *, CUserCmd *, CMoveData * ) {}
	void SetupMove( CBasePlayer *, CUserCmd *, IMoveHelper *, CMoveData * ) {}
	void ItemPostFrame( CBasePlayer *pPlayer );
	bool CanEnterVehicle( CBaseEntity *pEntity );
	bool CanExitVehicle( CBaseEntity *pEntity );
	void EnterVehicle( CBasePlayer *pPlayer );
	void ExitVehicle( int nRole );
	bool PlayExitAnimation();

private:
	void Board( CBasePlayer *pPlayer, bool bAllowOutside, bool bImmediate );
	void StartAnim( int nSequence );
	CPrisonerPodServerVehicle m_ServerVehicle;
	CNetworkHandle( CBasePlayer, m_hPlayer );
	CNetworkVar( bool, m_bEnterAnimOn );
	CNetworkVar( bool, m_bExitAnimOn );
	CNetworkVector( m_vecEyeExitEndpoint );
	QAngle m_angExit;
	bool m_bLocked;
	bool m_bForcedExit;
	string_t m_vehicleScript;
	COutputEvent m_playerOn;
	COutputEvent m_playerOff;
	COutputEvent m_OnOpen;
	COutputEvent m_OnClose;
};

LINK_ENTITY_TO_CLASS( prop_vehicle_prisoner_pod, CPropVehiclePrisonerPod );


BEGIN_DATADESC( CPropVehiclePrisonerPod )

	// Inputs
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "Lock",	InputLock ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "Unlock",	InputUnlock ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "EnterVehicle", InputEnterVehicle ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "EnterVehicleImmediate", InputEnterVehicleImmediate ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "ExitVehicle", InputExitVehicle ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "Open", InputOpen ),
	DEFINE_INPUTFUNC( CPropVehiclePrisonerPod, FIELD_VOID, "Close", InputClose ),

	// Keys
	DEFINE_EMBEDDED( CPropVehiclePrisonerPod, m_ServerVehicle ),

	DEFINE_FIELD( CPropVehiclePrisonerPod, m_hPlayer, FIELD_EHANDLE ),
	DEFINE_FIELD( CPropVehiclePrisonerPod, m_bEnterAnimOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropVehiclePrisonerPod, m_bExitAnimOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropVehiclePrisonerPod, m_bForcedExit, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropVehiclePrisonerPod, m_vecEyeExitEndpoint, FIELD_POSITION_VECTOR ),

	DEFINE_KEYFIELD( CPropVehiclePrisonerPod, m_vehicleScript, FIELD_STRING, "vehiclescript" ),
	DEFINE_KEYFIELD( CPropVehiclePrisonerPod, m_bLocked, FIELD_BOOLEAN, "vehiclelocked" ),

	DEFINE_OUTPUT( CPropVehiclePrisonerPod, m_playerOn, "PlayerOn" ),
	DEFINE_OUTPUT( CPropVehiclePrisonerPod, m_playerOff, "PlayerOff" ),
	DEFINE_OUTPUT( CPropVehiclePrisonerPod, m_OnOpen, "OnOpen" ),
	DEFINE_OUTPUT( CPropVehiclePrisonerPod, m_OnClose, "OnClose" ),

	DEFINE_FIELD( CPropVehiclePrisonerPod, m_angExit, FIELD_VECTOR ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST(CPropVehiclePrisonerPod, DT_PropVehiclePrisonerPod)
	SendPropEHandle(SENDINFO(m_hPlayer)),
	SendPropBool(SENDINFO(m_bEnterAnimOn)),
	SendPropBool(SENDINFO(m_bExitAnimOn)),
	SendPropVector(SENDINFO(m_vecEyeExitEndpoint), -1, SPROP_COORD),
END_SEND_TABLE();


void CPropVehiclePrisonerPod::Precache()
{
	BaseClass::Precache();
	PrecacheScriptSound( "d3_citadel.pod_open" );
	PrecacheScriptSound( "d3_citadel.pod_close" );
	if ( !m_ServerVehicle.m_vehicleSounds.pGears.Count() &&
		( m_vehicleScript == NULL_STRING || !m_ServerVehicle.Initialize( STRING( m_vehicleScript ) ) ) )
		m_ServerVehicle.Initialize( "scripts/vehicles/prisoner_pod.txt" );
}

void CPropVehiclePrisonerPod::Spawn()
{
	SetCollisionGroup( COLLISION_GROUP_VEHICLE );
	BaseClass::Spawn();
	NetworkStateManualMode( false );
	m_takedamage = DAMAGE_EVENTS_ONLY;
	SetNextThink( gpGlobals->curtime );
}

void CPropVehiclePrisonerPod::Activate()
{
	BaseClass::Activate();

	// The arm drives the pod through its attachment. Use the same shadow
	// as other parented solids once the map's parent links have resolved.
	if ( GetMoveParent() && GetMoveType() == MOVETYPE_VPHYSICS )
	{
		VPhysicsDestroyObject();
		SetMoveType( MOVETYPE_NONE );
		VPhysicsInitShadow( false, false );
	}
}

void CPropVehiclePrisonerPod::StartAnim( int nSequence )
{
	m_flCycle = 0;
	m_flAnimTime = gpGlobals->curtime;
	ResetSequence( nSequence );
	ResetClientsideFrame();
	InvalidateBoneCache();
}

void CPropVehiclePrisonerPod::Think()
{
	SetNextThink( gpGlobals->curtime + 0.1f );
	StudioFrameAdvance();
	DispatchAnimEvents( this );
	if ( !m_hPlayer || !IsSequenceFinished() || !(m_bEnterAnimOn || m_bExitAnimOn) )
		return;

	if ( m_bExitAnimOn )
		m_hPlayer->LeaveVehicle( m_vecEyeExitEndpoint - VEC_VIEW, m_angExit );
	m_bExitAnimOn = m_bEnterAnimOn = false;
	int idle = LookupSequence( "idle" );
	if ( idle >= 0 )
		StartAnim( idle );
}

void CPropVehiclePrisonerPod::InputOpen( inputdata_t &inputdata )
{
	int sequence = LookupSequence( "open" );
	if ( sequence >= 0 )
	{
		StartAnim( sequence );
		EmitSound( "d3_citadel.pod_open" );
	}
}

void CPropVehiclePrisonerPod::InputClose( inputdata_t &inputdata )
{
	if ( m_bLocked || m_bEnterAnimOn )
		return;
	int sequence = LookupSequence( "close" );
	if ( sequence >= 0 )
	{
		StartAnim( sequence );
		EmitSound( "d3_citadel.pod_close" );
	}
}

void CPropVehiclePrisonerPod::HandleAnimEvent( animevent_t *pEvent )
{
	if ( pEvent->event == AE_POD_OPEN )
	{
		m_OnOpen.FireOutput( this, this );
		m_bLocked = false;
	}
	else if ( pEvent->event == AE_POD_CLOSE )
	{
		m_OnClose.FireOutput( this, this );
		m_bLocked = true;
	}
}

bool CPropVehiclePrisonerPod::CanEnterVehicle( CBaseEntity *pEntity )
{
	// Prevent entering if the vehicle's being driven by an NPC
	if ( GetDriver() && GetDriver() != pEntity )
		return false;

	// Prevent entering if the vehicle's locked
	return !m_bLocked;
}

bool CPropVehiclePrisonerPod::CanExitVehicle( CBaseEntity *pEntity )
{
	// Prevent exiting if the vehicle's locked, rotating, or playing an entry/exit anim.
	return ( !m_bLocked && (GetLocalAngularVelocity() == vec3_angle) && !m_bEnterAnimOn && !m_bExitAnimOn );
}

void CPropVehiclePrisonerPod::InputLock( inputdata_t &inputdata )
{
	m_bLocked = true;
}

void CPropVehiclePrisonerPod::InputUnlock( inputdata_t &inputdata )
{
	m_bLocked = false;
}

void CPropVehiclePrisonerPod::InputExitVehicle( inputdata_t &inputdata )
{
	m_bForcedExit = true;
}

void CPropVehiclePrisonerPod::GetVectors(Vector* pForward, Vector* pRight, Vector* pUp) const
{
	// This call is necessary to cause m_rgflCoordinateFrame to be recomputed
	const matrix3x4_t &entityToWorld = EntityToWorldTransform();

	if (pForward != NULL)
	{
		MatrixGetColumn( entityToWorld, 1, *pForward );
	}

	if (pRight != NULL)
	{
		MatrixGetColumn( entityToWorld, 0, *pRight );
	}

	if (pUp != NULL)
	{
		MatrixGetColumn( entityToWorld, 2, *pUp );
	}
}

void CPropVehiclePrisonerPod::TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr )
{
	if ( ptr->hitbox == VEHICLE_HITBOX_DRIVER )
	{
		if ( m_hPlayer != NULL )
		{
			m_hPlayer->TakeDamage( info );
		}
	}
}

int CPropVehiclePrisonerPod::OnTakeDamage( const CTakeDamageInfo &inputInfo )
{
	// Do scaled up physics damage to the pod
	CTakeDamageInfo info = inputInfo;
	info.ScaleDamage( 25 );

	// reset the damage
	info.SetDamage( inputInfo.GetDamage() );

	// Check to do damage to prisoner
	if ( m_hPlayer != NULL )
	{
		// Take no damage from physics damages
		if ( info.GetDamageType() & DMG_CRUSH )
			return 0;

		// Take the damage
		m_hPlayer->TakeDamage( info );
	}

	return 0;
}

Vector CPropVehiclePrisonerPod::BodyTarget( const Vector &posSrc, bool bNoisy )
{
	Vector	shotPos;
	matrix3x4_t	matrix;

	int eyeAttachmentIndex = LookupAttachment("vehicle_driver_eyes");
	GetAttachment( eyeAttachmentIndex, matrix );
	MatrixGetColumn( matrix, 3, shotPos );

	if ( bNoisy )
	{
		shotPos[0] += random->RandomFloat( -8.0f, 8.0f );
		shotPos[1] += random->RandomFloat( -8.0f, 8.0f );
		shotPos[2] += random->RandomFloat( -8.0f, 8.0f );
	}

	return shotPos;
}


void CPropVehiclePrisonerPod::Use( CBaseEntity *pActivator, CBaseEntity *, USE_TYPE, float value )
{
	CBasePlayer *player = ToBasePlayer( pActivator );
	if ( player )
	{
		player->m_afButtonPressed &= ~IN_USE;
		Board( player, value > 0, false );
	}
}

void CPropVehiclePrisonerPod::InputEnterVehicle( inputdata_t &inputdata )
{
	CBasePlayer *player = ToBasePlayer( inputdata.pActivator );
	bool locked = m_bLocked;
	m_bLocked = false;
	Board( player ? player : UTIL_PlayerByIndex( 1 ), true, false );
	m_bLocked = locked;
}

void CPropVehiclePrisonerPod::InputEnterVehicleImmediate( inputdata_t &inputdata )
{
	CBasePlayer *player = ToBasePlayer( inputdata.pActivator );
	Board( player ? player : UTIL_PlayerByIndex( 1 ), true, true );
}

void CPropVehiclePrisonerPod::Board( CBasePlayer *player, bool allowOutside, bool immediate )
{
	if ( !player || m_hPlayer || m_bEnterAnimOn || m_bExitAnimOn )
		return;

	if ( immediate )
	{
		if ( player->IsInAVehicle() )
			player->LeaveVehicle();
	}
	else
	{
		if ( player->IsInAVehicle() || !CanEnterVehicle( player ) )
			return;
		int entry = m_ServerVehicle.GetEntryAnimForPoint( player->EyePosition() );
		if ( entry == ACTIVITY_NOT_AVAILABLE && allowOutside && m_ServerVehicle.m_EntryAnimations.Count() )
			entry = LookupSequence( m_ServerVehicle.m_EntryAnimations[0].szAnimName );
		if ( entry == ACTIVITY_NOT_AVAILABLE )
			return;
		StartAnim( entry );
		m_bEnterAnimOn = true;
	}
	player->GetInVehicle( &m_ServerVehicle, VEHICLE_DRIVER );
	if ( !m_hPlayer )
		m_bEnterAnimOn = false;
}

void CPropVehiclePrisonerPod::EnterVehicle( CBasePlayer *player )
{
	m_hPlayer = player;
	m_playerOn.FireOutput( player, this );
	m_ServerVehicle.SoundStart();
}

void CPropVehiclePrisonerPod::ExitVehicle( int nRole )
{
	CBasePlayer *player = m_hPlayer;
	if ( !player )
		return;
	m_hPlayer = NULL;
	m_bForcedExit = false;
	m_bExitAnimOn = m_bEnterAnimOn = false;
	player->m_afButtonPressed &= ~IN_USE;
	m_playerOff.FireOutput( player, this );
	m_ServerVehicle.SoundShutdown( 1.0f );
}

void CPrisonerPodServerVehicle::ItemPostFrame( CBasePlayer *player )
{
	GetDrivableVehicle()->ItemPostFrame( player );
}

void CPropVehiclePrisonerPod::ItemPostFrame( CBasePlayer *player )
{
	if ( (player->m_afButtonPressed & IN_USE) || m_bForcedExit )
	{
		m_bForcedExit = false;
		if ( CanExitVehicle( player ) && !PlayExitAnimation() )
			player->LeaveVehicle();
	}
}

bool CPropVehiclePrisonerPod::PlayExitAnimation()
{
	// Choose a clear landing at the model's exit attachment. Keep the final
	// position in world space so a save during the animation restores it.
	if ( !m_ServerVehicle.m_bParsedAnimations )
	{
		m_ServerVehicle.ParseEntryExitAnims();
		m_ServerVehicle.m_bParsedAnimations = true;
	}
	int sequence = ACTIVITY_NOT_AVAILABLE;
	float best = -2.0f;
	Vector forward;
	m_hPlayer->EyeVectors( &forward );
	Vector eye = m_hPlayer->EyePosition();
	for ( int i = 0; i < m_ServerVehicle.m_ExitAnimations.Count(); ++i )
	{
		const char *name = m_ServerVehicle.m_ExitAnimations[i].szAnimName;
		Vector endpoint;
		QAngle angles;
		int anim = LookupSequence( name );
		if ( anim < 0 || !GetAttachment( name, endpoint, angles ) )
			continue;
		Vector dir = endpoint - eye;
		dir.z = 0;
		VectorNormalize( dir );
		float score = DotProduct( dir, forward );
		if ( score < best )
			continue;

		Vector feet = endpoint - VEC_VIEW;
		Vector step( 0, 0, 64 );
		trace_t tr;
		UTIL_TraceHull( feet + step, feet - step, VEC_HULL_MIN, Vector( VEC_HULL_MAX.x, VEC_HULL_MAX.y, 0 ),
			MASK_PLAYERSOLID, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.allsolid )
			continue;
		Vector landing = tr.endpos;
		UTIL_TraceHull( landing, landing, VEC_HULL_MIN, VEC_HULL_MAX, MASK_PLAYERSOLID, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid )
			continue;
		UTIL_TraceLine( eye, landing, MASK_PLAYERSOLID, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 1.0f )
			continue;
		sequence = anim;
		best = score;
		m_vecEyeExitEndpoint = landing + VEC_VIEW;
		m_angExit = angles;
	}
	if ( sequence == ACTIVITY_NOT_AVAILABLE )
		return false;
	StartAnim( sequence );
	m_bExitAnimOn = true;
	return true;
}

void CPrisonerPodServerVehicle::GetVehicleViewPosition( int nRole, Vector *pAbsOrigin, QAngle *pAbsAngles )
{
	Assert( nRole == VEHICLE_DRIVER );
	CBasePlayer *pPlayer = ToBasePlayer( GetDrivableVehicle()->GetDriver() );
	Assert( pPlayer );

	*pAbsAngles = pPlayer->EyeAngles();
	QAngle eyes;
	if ( m_pVehicle->GetBaseAnimating()->GetAttachment( "vehicle_driver_eyes", *pAbsOrigin, eyes ) )
		PodViewAngles( eyes, *pAbsAngles );
	else
		*pAbsOrigin = m_pVehicle->GetAbsOrigin();
}
