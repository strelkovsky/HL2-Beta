/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   This source code contains proprietary and confidential information of
*   Valve LLC and its suppliers.  Access to this code is restricted to
*   persons who have executed a written SDK license with Valve.  Any access,
*   use or distribution of this code by or to any unlicensed person is illegal.
*
****/
#include "cbase.h"
#include "AI_Network.h"
#include "AI_Memory.h"
#include "AI_Default.h"
#include "AI_Schedule.h"
#include "AI_Hull.h"
#include "AI_Node.h"
#include "AI_Task.h"
#include "entitylist.h"
#include "basecombatweapon.h"
#include "soundenvelope.h"
#include "gib.h"
#include "gamerules.h"
#include "ammodef.h"
#include "grenade_homer.h"
#include "CBaseHelicopter.h"
#include "engine/IEngineSound.h"
#include "ieffects.h"
#include "globals.h"
#include "explode.h"
#include "te_effect_dispatch.h"
#include "player.h"
#include "trains.h"
#include "movevars_shared.h"


// -------------------------------------
// Bone controllers
// -------------------------------------
#define CHOPPER_BC_GUN_YAW			0
#define CHOPPER_BC_GUN_PITCH		1

// -------------------------------------
// Attachment points
// -------------------------------------
#define CHOPPER_AP_GUN_TIP			1
#define CHOPPER_AP_GUN_BASE			2

#define CHOPPER_MAX_SPEED			400.0f
#define CHOPPER_MAX_FIRING_SPEED	250.0f
#define CHOPPER_MAX_GUN_DIST		2000.0f

// -------------------------------------
// Pathing data
#define	CHOPPER_LEAD_DISTANCE			800.0f
#define	CHOPPER_MIN_CHASE_DIST_DIFF		128.0f	// Distance threshold used to determine when a target has moved enough to update our navigation to it
#define	CHOPPER_AVOID_DIST				256.0f

// CVars
static ConVar g_helicopter_chargetime( "g_helicopter_chargetime", "2.0" );
static ConVar g_helicopter_idletime( "g_helicopter_idletime", "3.0" );
static ConVar g_helicopter_maxfiringdist( "g_helicopter_maxfiringdist", "2500" );
static ConVar sk_helicopter_firingcone( "sk_helicopter_firingcone", "20" );
static ConVar sk_helicopter_roundsperburst( "sk_helicopter_roundsperburst", "5" );
ConVar	sk_helicopter_health( "sk_helicopter_health","5600");

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
static const char *const s_BombModel = "models/combine_helicopter/helicopter_bomb01.mdl";
ConVar sk_helicopter_grenadedamage( "sk_helicopter_grenadedamage", "25" );
ConVar sk_helicopter_grenaderadius( "sk_helicopter_grenaderadius", "275" );

class CGrenadeHelicopter : public CBaseGrenade
{
public:
	DECLARE_CLASS( CGrenadeHelicopter, CBaseGrenade );
	DECLARE_DATADESC();

	void Spawn();
	void Precache();
	void UpdateOnRemove();
	void VPhysicsCollision( int index, gamevcollisionevent_t *event );
	int OnTakeDamage( const CTakeDamageInfo &info );
	void Detonate();

private:
	void BombThink();
	bool TouchingWater();
	void BombTouch( CBaseEntity *other );
	void Arm( bool immediate );
	bool m_bArmed;
	CSoundPatch *m_pWarning;
};

LINK_ENTITY_TO_CLASS( grenade_helicopter, CGrenadeHelicopter );

BEGIN_DATADESC( CGrenadeHelicopter )
	DEFINE_FIELD( CGrenadeHelicopter, m_bArmed, FIELD_BOOLEAN ),
	DEFINE_SOUNDPATCH( CGrenadeHelicopter, m_pWarning ),
	DEFINE_THINKFUNC( CGrenadeHelicopter, BombThink ),
	DEFINE_ENTITYFUNC( CGrenadeHelicopter, BombTouch ),
END_DATADESC()

void CGrenadeHelicopter::Precache()
{
	engine->PrecacheModel( s_BombModel );
}

void CGrenadeHelicopter::Spawn()
{
	Precache();
	SetModel( s_BombModel );
	SetMoveType( MOVETYPE_VPHYSICS );
	if ( !VPhysicsInitNormal( SOLID_VPHYSICS, GetSolidFlags(), false ) )
	{
		UTIL_Remove( this );
		return;
	}
	m_takedamage = DAMAGE_YES;
	m_iHealth = 1;
	SetTouch( &CGrenadeHelicopter::BombTouch );
	SetThink( &CGrenadeHelicopter::BombThink );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGrenadeHelicopter::UpdateOnRemove()
{
	if ( m_pWarning )
	{
		CSoundEnvelopeController::GetController().SoundDestroy( m_pWarning );
		m_pWarning = NULL;
	}
	BaseClass::UpdateOnRemove();
}

// Keep explosions and sound creation outside VPhysics callbacks. Repeated
// contacts on the water or canal floor must never extend the fuse.
void CGrenadeHelicopter::Arm( bool immediate )
{
	if ( IsMarkedForDeletion() || ( m_bArmed && !immediate ) )
		return;

	m_bArmed = true;
	m_flDetonateTime = gpGlobals->curtime + ( immediate ? 0.0f : 2.5f );
	SetNextThink( gpGlobals->curtime );
}

void CGrenadeHelicopter::VPhysicsCollision( int index, gamevcollisionevent_t *event )
{
	BaseClass::VPhysicsCollision( index, event );
	Arm( false );
}

void CGrenadeHelicopter::BombTouch( CBaseEntity *other )
{
	if ( other && other->entindex() != 0 && other != GetOwnerEntity() && other->IsSolid() )
		Arm( true );
}

int CGrenadeHelicopter::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( info.GetDamageType() & DMG_BLAST )
		return 0;
	Arm( true );
	return 1;
}

// The legacy physics environment does not forward ENTITY_EVENT_WATER_TOUCH.
// Buoyant mines can float with their centre above the waterline.
bool CGrenadeHelicopter::TouchingWater()
{
	Vector bottom = WorldSpaceCenter();
	bottom.z = GetAbsOrigin().z + WorldAlignMins().z;
	return GetWaterLevel() || ( enginetrace->GetPointContents( bottom ) & MASK_WATER );
}

void CGrenadeHelicopter::BombThink()
{
	if ( !m_bArmed && TouchingWater() )
		Arm( false );

	if ( !m_bArmed )
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		return;
	}

	float left = m_flDetonateTime - gpGlobals->curtime;
	if ( left <= 0.0f )
	{
		Detonate();
		return;
	}

	CSoundEnvelopeController &sound = CSoundEnvelopeController::GetController();
	if ( !m_pWarning )
	{
		CBroadcastRecipientFilter filter;
		filter.MakeReliable();
		m_pWarning = sound.SoundCreate( filter, entindex(), "NPC_AttackHelicopterGrenade.Ping" );
		if ( m_pWarning )
			sound.Play( m_pWarning, 1.0f, PITCH_NORM );
	}
	if ( left > 1.0f )
	{
		SetNextThink( m_flDetonateTime - 1.0f );
		return;
	}
	if ( m_pWarning )
		sound.SoundChangePitch( m_pWarning, 140, left );
	SetNextThink( m_flDetonateTime );
}

void CGrenadeHelicopter::Detonate()
{
	if ( IsMarkedForDeletion() )
		return;

	m_takedamage = DAMAGE_NO;
	SetTouch( NULL );
	SetSolid( SOLID_NONE );
	bool water = TouchingWater();
	int flags = SF_ENVEXPLOSION_NOSPARKS | SF_ENVEXPLOSION_NODECAL | SF_ENVEXPLOSION_NODLIGHTS;
	if ( water )
	{
		flags |= SF_ENVEXPLOSION_NOFIREBALL | SF_ENVEXPLOSION_NOPARTICLES;
		CEffectData data;
		data.m_vOrigin = WorldSpaceCenter();
		data.m_flMagnitude = data.m_flScale = 128;
		data.m_fFlags = 0;
		DispatchEffect( "WaterSurfaceExplosion", data );
	}
	int radius = sk_helicopter_grenaderadius.GetInt();
	ExplosionCreate( GetAbsOrigin(), GetAbsAngles(), GetOwnerEntity() ? GetOwnerEntity() : this,
		sk_helicopter_grenadedamage.GetInt(), radius, true, flags );
	UTIL_ScreenShake( GetAbsOrigin(), 25, 150, 1, radius * 2, SHAKE_START );
	DevMsg( 2, "grenade_helicopter: detonate (water %d)\n", water );
	UTIL_Remove( this );
}

// Map filters identify the moving bomb attachment by its own classname.
// Use a solid for trigger queries but exclude it from physical collisions.
class CBombDropSensor : public CBaseEntity
{
public:
	DECLARE_CLASS( CBombDropSensor, CBaseEntity );
	void Spawn()
	{
		BaseClass::Spawn();
		SetCollisionGroup( COLLISION_GROUP_IN_VEHICLE );
		UTIL_SetSize( this, Vector( -30, -30, -30 ), Vector( 30, 30, 30 ) );
		SetSolid( SOLID_BBOX );
	}
};

LINK_ENTITY_TO_CLASS( npc_helicoptersensor, CBombDropSensor );

class CNPC_AttackHelicopter : public CBaseHelicopter
{
public:
	DECLARE_CLASS( CNPC_AttackHelicopter, CBaseHelicopter );
	DECLARE_DATADESC();

	~CNPC_AttackHelicopter();

	void	Spawn( void );
	void	Precache( void );
	int		BloodColor( void ) { return DONT_BLEED; }
	Class_T Classify ( void ) { return CLASS_COMBINE_GUNSHIP; }

	void	InitializeRotorSound( void );
	void	DoRotorWash( void );

	// Weaponry
	bool	FireGun( void );
	void UpdateTrackNavigation();
	bool ShouldUseFixedPatrolLogic() const { return true; }
	int EnemySearchDistance() const { return 6000; }
	void InputStartLongCycleShooting( inputdata_t &data ) { m_bLongCycle = true; }
	void InputStartBombingVehicle( inputdata_t &data ) { SetVehicleMode( MODE_BOMB, 1500 ); }
	void InputStartAlwaysLeadingVehicle( inputdata_t &data ) { SetVehicleMode( MODE_LEAD, 0 ); }
	void InputStartDefaultBehavior( inputdata_t &data ) { SetVehicleMode( MODE_DEFAULT, 0 ); }
	void	InputResetIdleTime( inputdata_t &inputdata );
	virtual float GetFarthestPathDistance() const { return CHOPPER_MAX_GUN_DIST; }

	// Damage handling
	void	TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr );
	void	Event_Killed( const CTakeDamageInfo &info );
	int		OnTakeDamage_Alive( const CTakeDamageInfo &info );
	void	InputBecomeIndestructible( inputdata_t &data ) { m_bIndestructible = true; }
	void	InputSetHealthFraction( inputdata_t &data )
	{
		if ( data.value.Float() > 0 )
			SetHealth( GetMaxHealth() * data.value.Float() * 0.01f );
	}

	// Map volumes let the helicopter follow a player under cover.
	// This only affects point selection, not line of sight for firing.
	virtual bool TestPathVisibility() const { return !m_bIgnorePathVisibilityTests; }
	void SetPathVisibilityTests( bool enable )
	{
		GetEnemies()->SetUnforgettable( GetEnemy(), !enable );
		if ( m_bIgnorePathVisibilityTests != !enable )
		{
			m_bIgnorePathVisibilityTests = !enable;
			InvalidatePathTarget();
		}
	}
	void InputEnablePathVisibilityTests( inputdata_t &data ) { SetPathVisibilityTests( true ); }
	void InputDisablePathVisibilityTests( inputdata_t &data ) { SetPathVisibilityTests( false ); }
	bool m_bIgnorePathVisibilityTests;
	bool m_bIndestructible;
	COutputInt m_OnHealthChanged;

private:
	enum { MODE_DEFAULT, MODE_BOMB, MODE_LEAD };
	void SetVehicleMode( int mode, float lead );
	CBaseEntity *EnemyVehicle();
	bool FireLongCycle();
	bool m_bLongCycle;
	bool m_bChargingGun;
	int m_nRemainingBursts;
	int m_nHitsLeft;
	float m_flChargeEnd;
	float m_flAvoidMetric;
	float m_flLastTurnRate;
	bool ShouldDropBombs( CBaseEntity *vehicle );
	void DropVehicleBomb();
	void InputDropBombDelay( inputdata_t &data );
	void EnsureBombSensor();
	void UpdateOnRemove();
	bool IsBombDropFair( const Vector &origin, const Vector &drop );
	bool SpawnBomb( const Vector &origin, const Vector &drop );
	void DropBombAtTarget( inputdata_t &data, bool checkFairness );
	void InputDropBombAtTarget( inputdata_t &data ) { DropBombAtTarget( data, true ); }
	void InputDropBombAtTargetAlways( inputdata_t &data ) { DropBombAtTarget( data, false ); }
	EHANDLE m_hBombSensor;
	float m_flNextScriptedDrop;
	int m_nVehicleMode;
	int m_nBombsLeft;
	float m_flVehicleLead;
	float m_flLastFastTime;
	// Computed for this Hunt tick, before FireGun.
	float m_flSpeedAlongPath;
	bool m_bFollowingVehicle;

	Vector			m_angGun;
	int				m_iAmmoType;
	float			m_flLastCorpseFall;
};

LINK_ENTITY_TO_CLASS( npc_helicopter, CNPC_AttackHelicopter );

BEGIN_DATADESC( CNPC_AttackHelicopter )
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "StartLongCycleShooting", InputStartLongCycleShooting ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_bLongCycle, FIELD_BOOLEAN ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_bChargingGun, FIELD_BOOLEAN ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_nRemainingBursts, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_nHitsLeft, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flChargeEnd, FIELD_TIME ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flAvoidMetric, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flLastTurnRate, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_hBombSensor, FIELD_EHANDLE ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flNextScriptedDrop, FIELD_TIME ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_FLOAT, "DropBombDelay", InputDropBombDelay ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_STRING, "DropBombAtTarget", InputDropBombAtTarget ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_STRING, "DropBombAtTargetAlways", InputDropBombAtTargetAlways ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "StartBombingVehicle", InputStartBombingVehicle ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "StartAlwaysLeadingVehicle", InputStartAlwaysLeadingVehicle ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "StartDefaultBehavior", InputStartDefaultBehavior ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_nVehicleMode, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_nBombsLeft, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flVehicleLead, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flLastFastTime, FIELD_TIME ),

	DEFINE_FIELD( CNPC_AttackHelicopter, m_bIgnorePathVisibilityTests, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "EnablePathVisibilityTests", InputEnablePathVisibilityTests ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "DisablePathVisibilityTests", InputDisablePathVisibilityTests ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_bIndestructible, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "BecomeIndestructible", InputBecomeIndestructible ),
	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_FLOAT, "SetHealthFraction", InputSetHealthFraction ),
	DEFINE_OUTPUT( CNPC_AttackHelicopter, m_OnHealthChanged, "OnHealthChanged" ),

	DEFINE_INPUTFUNC( CNPC_AttackHelicopter, FIELD_VOID, "ResetIdleTime", InputResetIdleTime ),

	DEFINE_ENTITYFUNC( CNPC_AttackHelicopter, FlyTouch ),

	DEFINE_FIELD( CNPC_AttackHelicopter, m_flForce,				FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_fHelicopterFlags,	FIELD_INTEGER),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_vecTarget,			FIELD_VECTOR ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_angGun,				FIELD_VECTOR ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flLastSeen,			FIELD_TIME ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flPrevSeen,			FIELD_TIME ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flGoalSpeed,			FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_iAmmoType,			FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_AttackHelicopter, m_flLastCorpseFall,	FIELD_TIME ),

END_DATADESC()

void CNPC_AttackHelicopter::InputResetIdleTime( inputdata_t &inputdata )
{
	// Cancel the idle delay without skipping a charge already in progress.
	m_flNextAttack = gpGlobals->curtime;
}

//------------------------------------------------------------------------------
// Purpose :
//------------------------------------------------------------------------------
void CNPC_AttackHelicopter::Spawn( void )
{
	Precache( );

	SetModel( "models/combine_helicopter.mdl" );
	ExtractBbox( SelectHeaviestSequence( ACT_IDLE ), m_cullBoxMins, m_cullBoxMaxs ); 
	BaseClass::Spawn();

	InitPathingData( CHOPPER_LEAD_DISTANCE, CHOPPER_MIN_CHASE_DIST_DIFF, CHOPPER_AVOID_DIST );
	SetPathPointPreference( true );

	m_takedamage = DAMAGE_YES;

	SetHullType(HULL_LARGE_CENTERED);
	SetHullSizeNormal();

	m_bIgnorePathVisibilityTests = false;
	m_iMaxHealth = m_iHealth = sk_helicopter_health.GetInt();

	m_flFieldOfView = -0.707; // 270 degrees

	m_iAmmoType = GetAmmoDef()->Index("MediumRound"); 

	InitBoneControllers();

	m_fHelicopterFlags = BITS_HELICOPTER_GUN_ON;
}

//------------------------------------------------------------------------------
// Purpose :
//------------------------------------------------------------------------------
CNPC_AttackHelicopter::~CNPC_AttackHelicopter(void)
{
}

//------------------------------------------------------------------------------
// Purpose :
//------------------------------------------------------------------------------
void CNPC_AttackHelicopter::Precache( void )
{
	PrecacheScriptSound( "NPC_AttackHelicopter.ChargeGun" );
	UTIL_PrecacheOther( "grenade_helicopter" );
	engine->PrecacheModel("models/combine_helicopter.mdl");
	engine->PrecacheModel("models/combine_soldier.mdl");

	BaseClass::Precache();
}

//------------------------------------------------------------------------------
// Purpose : Create our rotor sound
//------------------------------------------------------------------------------
void CNPC_AttackHelicopter::InitializeRotorSound( void )
{
	CSoundEnvelopeController &controller = CSoundEnvelopeController::GetController();
	CPASAttenuationFilter filter( this );
	m_pRotorSound = controller.SoundCreate( filter, entindex(), "NPC_AttackHelicopter.Rotors" );
	m_pRotorBlast = controller.SoundCreate( filter, entindex(), "NPC_AttackHelicopter.RotorBlast" );

	BaseClass::InitializeRotorSound();
}

//-----------------------------------------------------------------------------
// Purpose: Play a different sound when I'm over water
//-----------------------------------------------------------------------------
void CNPC_AttackHelicopter::DoRotorWash( void )
{
	BaseClass::DoRotorWash();
}

//------------------------------------------------------------------------------
// Purpose :
//------------------------------------------------------------------------------
void CNPC_AttackHelicopter::SetVehicleMode( int mode, float lead )
{
	m_nVehicleMode = mode;
	m_flVehicleLead = lead;
	m_nBombsLeft = 6;
	m_flMaxSpeed = mode == MODE_DEFAULT ? CHOPPER_MAX_SPEED : 60.0f * 17.6f;
	InvalidatePathTarget();
}

CBaseEntity *CNPC_AttackHelicopter::EnemyVehicle()
{
	CBasePlayer *player = ToBasePlayer( GetEnemy() );
	return player ? player->GetVehicleEntity() : NULL;
}

// The vehicle is below the flight path. Project horizontally, preserving the
// interpolated altitude. Track nodes can be several thousand units apart.
static CPathTrack *ProjectToFlightPath( CPathTrack *start, const Vector &pos, Vector &point, Vector &tangent )
{
	CPathTrack *best = NULL;
	float nearest = FLT_MAX;
	for ( int dir = 0; dir < 2; ++dir )
	{
		CPathTrack *track = start;
		for ( int i = 0; track && i < 256; ++i )
		{
			CPathTrack *next = dir ? track->GetPrevious() : track->GetNext();
			if ( !next )
				break;
			CPathTrack *a = dir ? next : track;
			CPathTrack *b = dir ? track : next;
			Vector delta = b->GetAbsOrigin() - a->GetAbsOrigin();
			Vector axis( delta.x, delta.y, 0 );
			float length = VectorNormalize( axis );
			if ( length > 0.001f )
			{
				float t = DotProduct( pos - a->GetAbsOrigin(), axis ) / length;
				Vector projected = a->GetAbsOrigin() + delta * clamp( t, 0.0f, 1.0f );
				float distance = ( pos - projected ).Length2D();
				if ( distance < nearest )
				{
					nearest = distance;
					best = a;
					point = projected;
					tangent = axis;
				}
			}
			track = next;
			if ( track == start )
				break;
		}
	}
	return best;
}

void CNPC_AttackHelicopter::UpdateTrackNavigation()
{
	// Also covers helicopters restored from saves predating the sensor.
	EnsureBombSensor();
	BaseClass::UpdateTrackNavigation();
	m_bFollowingVehicle = false;
	if ( m_nVehicleMode == MODE_DEFAULT || IsInForcedMove() )
		return;

	CBaseEntity *vehicle = EnemyVehicle();
	if ( !vehicle )
		return;
	Vector goal, tangent;
	CPathTrack *track = ProjectToFlightPath( GetDestPathTarget(), vehicle->WorldSpaceCenter(), goal, tangent );
	if ( !track )
		return;

	m_bFollowingVehicle = true;
	Vector velocity = vehicle->GetSmoothedVelocity();
	m_flSpeedAlongPath = DotProduct( velocity, tangent );
	float speed = velocity.Length2D();
	if ( speed <= 300.0f )
	{
		float lead = 1000.0f * SimpleSpline( speed / 300.0f );
		m_flVehicleLead = Approach( lead, m_flVehicleLead, 400.0f * ( gpGlobals->curtime - GetLastThink() ) );
	}
	else
	{
		float sign = ( m_nVehicleMode == MODE_LEAD && m_flSpeedAlongPath < 0 ) ? -1.0f : 1.0f;
		float t = clamp( ( sign * m_flSpeedAlongPath - 200.0f ) / 400.0f, 0.0f, 1.0f );
		m_flVehicleLead = sign * ( 1000.0f + 1000.0f * SimpleSpline( t ) );
	}
	track->LookAhead( goal, m_flVehicleLead, 1 );
	SetDesiredPosition( goal );
}

void CNPC_AttackHelicopter::EnsureBombSensor()
{
	if ( m_hBombSensor )
		return;

	int attachment = LookupAttachment( "bomb" );
	if ( attachment <= 0 )
		return;

	CBaseEntity *sensor = CBaseEntity::Create( "npc_helicoptersensor", GetAbsOrigin(), GetAbsAngles(), this );
	if ( sensor )
	{
		sensor->SetParent( this, attachment );
		sensor->SetLocalOrigin( vec3_origin );
		sensor->SetLocalAngles( vec3_angle );
		m_hBombSensor = sensor;
	}
}

void CNPC_AttackHelicopter::UpdateOnRemove()
{
	if ( m_hBombSensor )
		UTIL_Remove( m_hBombSensor );
	BaseClass::UpdateOnRemove();
}

bool CNPC_AttackHelicopter::IsBombDropFair( const Vector &origin, const Vector &drop )
{
	if ( !GetEnemy() )
		return false;
	CBaseEntity *vehicle = EnemyVehicle();
	Vector velocity = vehicle ? vehicle->GetSmoothedVelocity() : GetEnemy()->GetSmoothedVelocity();
	if ( !GetEnemy()->IsPlayer() || velocity.Length2D() < 250.0f )
		return true;

	// Compare predicted horizontal positions at the height of the driver.
	Vector offset = origin - GetEnemy()->BodyTarget( GetAbsOrigin(), false );
	float gravity = sv_gravity.GetFloat();
	float dt = ( offset.z > 0 && gravity > 0 ) ? sqrtf( 2 * offset.z / gravity ) : 0;
	return ( offset + ( drop - velocity ) * dt ).Length2D() >= 600.0f;
}

bool CNPC_AttackHelicopter::SpawnBomb( const Vector &origin, const Vector &drop )
{
	CBaseEntity *bomb = CBaseEntity::Create( "grenade_helicopter", origin, vec3_angle, this );
	if ( !bomb || !bomb->VPhysicsGetObject() )
		return false;

	AngularImpulse spin( random->RandomFloat( -500, -100 ), 0, 0 );
	bomb->VPhysicsGetObject()->SetVelocity( &drop, &spin );
	return true;
}

void CNPC_AttackHelicopter::DropBombAtTarget( inputdata_t &data, bool checkFairness )
{
	if ( m_flNextScriptedDrop > gpGlobals->curtime )
		return;
	m_flNextScriptedDrop = gpGlobals->curtime + 0.01f;

	CBaseEntity *target = gEntList.FindEntityByName( NULL, data.value.String(), data.pActivator );
	if ( !target )
	{
		Warning( "%s: missing bomb target %s\n", GetDebugName(), data.value.String() );
		return;
	}

	Vector origin;
	if ( !GetAttachment( "bomb", origin ) )
		return;
	Vector drop = target->BodyTarget( GetAbsOrigin(), false ) - origin;
	float gravity = sv_gravity.GetFloat();
	if ( drop.z >= 0 || gravity <= 0 )
	{
		Warning( "%s: no falling trajectory to %s\n", GetDebugName(), target->GetDebugName() );
		return;
	}

	float time = sqrtf( -2.0f * drop.z / gravity );
	drop /= time;
	drop.z = 0;
	if ( checkFairness && !IsBombDropFair( origin, drop ) )
		return;
	if ( !SpawnBomb( origin, drop ) )
		return;

	DevMsg( 2, "%s: targeted mine at %s (flight %.2f)\n", GetDebugName(), target->GetDebugName(), time );
	if ( ShouldDropBombs( EnemyVehicle() ) )
		m_flNextAttack = gpGlobals->curtime + random->RandomFloat( 1.6f, 1.7f );
}

void CNPC_AttackHelicopter::InputDropBombDelay( inputdata_t &data )
{
	// A row of adjacent triggers can cover a single opening in the roof.
	m_flNextScriptedDrop = gpGlobals->curtime + data.value.Float();
	if ( ShouldDropBombs( EnemyVehicle() ) )
		m_flNextAttack = m_flNextScriptedDrop;
}

bool CNPC_AttackHelicopter::ShouldDropBombs( CBaseEntity *vehicle )
{
	if ( !vehicle || !m_bFollowingVehicle || m_nVehicleMode == MODE_DEFAULT )
		return false;

	if ( vehicle->GetSmoothedVelocity().Length2D() >= 150.0f )
		m_flLastFastTime = gpGlobals->curtime;
	else if ( gpGlobals->curtime - m_flLastFastTime < 1.5f )
		return false;

	if ( m_nVehicleMode == MODE_BOMB )
		return m_flSpeedAlongPath > -150.0f;
	return fabs( m_flSpeedAlongPath ) >= 50.0f;
}

void CNPC_AttackHelicopter::DropVehicleBomb()
{
	CBaseEntity *vehicle = EnemyVehicle();
	if ( !ShouldDropBombs( vehicle ) || m_flNextAttack > gpGlobals->curtime )
		return;

	float speed = vehicle->GetSmoothedVelocity().Length2D();
	Vector origin;
	if ( !GetAttachment( "bomb", origin ) )
		return;
	Vector drop = GetAbsVelocity();
	Vector across( drop.y, -drop.x, 0 );
	VectorNormalize( across );
	drop += across * ( random->RandomFloat( 10, 30 ) * ( random->RandomInt( 0, 1 ) ? 1 : -1 ) );
	drop.z = min( drop.z, 0.0f );

	if ( speed > 250.0f )
	{
		Vector closest, tangent;
		if ( !ProjectToFlightPath( GetDestPathTarget(), GetAbsOrigin(), closest, tangent ) ||
			( closest - GetDesiredPosition() ).Length2D() > fabs( m_flVehicleLead ) * 0.75f )
			return;
	}
	if ( !IsBombDropFair( origin, drop ) || !SpawnBomb( origin, drop ) )
		return;
	EmitSound( "NPC_AttackHelicopter.DropMine" );
	DevMsg( 2, "%s: dropped mine at %.0f %.0f %.0f (vehicle speed %.0f)\n",
		GetDebugName(), origin.x, origin.y, origin.z, speed );
	m_flNextAttack = gpGlobals->curtime + 0.5f + random->RandomFloat( 0.3f, 0.6f );
	if ( --m_nBombsLeft <= 0 )
	{
		m_nBombsLeft = 6;
		m_flNextAttack += random->RandomFloat( 1.5f, 3.0f );
	}
}

bool CNPC_AttackHelicopter::FireLongCycle()
{
	CBaseEntity *target = GetEnemy();
	if ( !target || m_flLastSeen + 1 <= gpGlobals->curtime )
	{
		m_bChargingGun = false;
		m_nRemainingBursts = 0;
		return false;
	}

	Vector base, muzzle;
	if ( !GetAttachment( "gun", base ) )
		return false;
	Vector direction = m_vecTargetPosition - base;
	float range = VectorNormalize( direction );
	Vector local;
	VectorIRotate( direction, EntityToWorldTransform(), local );
	QAngle angles;
	VectorAngles( local, angles );
	m_angGun.x = UTIL_Approach( UTIL_AngleDiff( angles.x, 0 ), m_angGun.x, 12 );
	m_angGun.y = UTIL_Approach( UTIL_AngleDiff( angles.y, 0 ), m_angGun.y, 12 );
	SetPoseParameter( "weapon_pitch", -m_angGun.x );
	SetPoseParameter( "weapon_yaw", m_angGun.y );
	InvalidateBoneCache();
	if ( !GetAttachment( "muzzle", muzzle ) )
		return false;
	Vector barrel = muzzle - base;
	VectorNormalize( barrel );

	CBaseEntity *boat = EnemyVehicle();
	float halfCone = clamp( sk_helicopter_firingcone.GetFloat() * 0.5f, 0.0f, 90.0f );
	if ( !m_nRemainingBursts && !m_bChargingGun )
	{
		if ( m_flNextAttack > gpGlobals->curtime ||
			range > (boat ? 8000.0f : g_helicopter_maxfiringdist.GetFloat()) ||
			DotProduct( barrel, direction ) < cosf( DEG2RAD( max( halfCone, 15.0f ) ) ) )
			return false;
		m_flAvoidMetric = m_flLastTurnRate = 0;
		m_flChargeEnd = gpGlobals->curtime + g_helicopter_chargetime.GetFloat() * random->RandomFloat( 0.9f, 1.1f );
		m_bChargingGun = true;
		EmitSound( "NPC_AttackHelicopter.ChargeGun" );
		return false;
	}

	if ( m_bChargingGun )
	{
		Vector velocity;
		if ( boat )
		{
			QAngle turn;
			boat->GetVelocity( &velocity, &turn );
			m_flAvoidMetric += fabsf( turn.y - m_flLastTurnRate );
			m_flLastTurnRate = turn.y;
		}
		if ( gpGlobals->curtime < m_flChargeEnd )
			return false;

		m_bChargingGun = false;
		m_nRemainingBursts = 60;
		if ( boat )
		{
			// Speed and changes in yaw rate during the warning both reduce
			// the hit budget. Long cycles double the usual allowance.
			float speed = clamp( (velocity.Length() - 150) / 450, 0.0f, 1.0f );
			float turns = clamp( (m_flAvoidMetric - 100) / 300, 0.0f, 1.0f );
			int hits = (int)( 7.5f - 3.75f * (speed + turns) );
			m_nHitsLeft = 2 * random->RandomInt( max( hits - 1, 0 ), hits + 1 );
		}
		else
			m_nHitsLeft = 2 * random->RandomInt( 6, 9 );
		DevMsg( 2, "%s: long burst at %s (%d salvos)\n", GetDebugName(), target->GetDebugName(), m_nRemainingBursts );
	}

	// The initial target can be a scripted bullseye. Keep the stream
	// aligned with the actual barrel until the map switches relationships.
	int rounds = clamp( sk_helicopter_roundsperburst.GetInt(), 1, 64 );
	CBasePlayer *player = ToBasePlayer( target );
	EmitSound( "NPC_AttackHelicopter.FireGun" );
	if ( player && m_nHitsLeft > 0 )
	{
		Vector aim = player->EyePosition() - muzzle;
		VectorNormalize( aim );
		int before = player->GetHealth() + player->ArmorValue();
		FireBullets( 1, muzzle, aim, VECTOR_CONE_1DEGREES, 8192, m_iAmmoType, 1 );
		if ( player->GetHealth() + player->ArmorValue() < before )
			--m_nHitsLeft;
		--rounds;
	}
	if ( rounds )
	{
		float spread = sinf( DEG2RAD( halfCone ) );
		FireBulletsWithPlayerDamage( 0, rounds, muzzle, barrel, Vector( spread, spread, spread ),
			8192, m_iAmmoType, 1, -1, -1, 0, this, false, player );
	}
	if ( --m_nRemainingBursts == 0 )
		m_flNextAttack = gpGlobals->curtime + g_helicopter_idletime.GetFloat() * random->RandomFloat( 0.9f, 1.1f );
	return true;
}

bool CNPC_AttackHelicopter::FireGun( void )
{
	if ( m_nVehicleMode != MODE_DEFAULT )
	{
		DropVehicleBomb();
		return false;
	}

	if ( m_bLongCycle )
		return FireLongCycle();

	// HACK: CBaseHelicopter ignores this, and fire forever at the last place it saw the player. Why?
	if ( !((m_flLastSeen + 1 > gpGlobals->curtime) && (m_flPrevSeen + 2 < gpGlobals->curtime)) )
		return false;

	Vector forward, right, up;
	AngleVectors( GetLocalAngles(), &forward, &right, &up );
		
	// Get gun attachment points
	Vector vBasePos;
	QAngle vBaseAng;
	GetAttachment( CHOPPER_AP_GUN_BASE, vBasePos, vBaseAng );
	Vector vTipPos;
	QAngle vTipAng;
	GetAttachment( CHOPPER_AP_GUN_TIP, vTipPos, vTipAng );

	Vector vTargetDir = m_vecTargetPosition - vBasePos;
	VectorNormalize( vTargetDir );

	Vector vecOut;
	vecOut.x = DotProduct( forward, vTargetDir );
	vecOut.y = -DotProduct( right, vTargetDir );
	vecOut.z = DotProduct( up, vTargetDir );

	QAngle angles;
	VectorAngles(vecOut, angles);

	if (angles.y > 180)
		angles.y = angles.y - 360;
	if (angles.y < -180)
		angles.y = angles.y + 360;
	if (angles.x > 180)
		angles.x = angles.x - 360;
	if (angles.x < -180)
		angles.x = angles.x + 360;

	if (angles.x > m_angGun.x)
		m_angGun.x = min( angles.x, m_angGun.x + 12 );
	if (angles.x < m_angGun.x)
		m_angGun.x = max( angles.x, m_angGun.x - 12 );
	if (angles.y > m_angGun.y)
		m_angGun.y = min( angles.y, m_angGun.y + 12 );
	if (angles.y < m_angGun.y)
		m_angGun.y = max( angles.y, m_angGun.y - 12 );

	m_angGun.y = SetBoneController( CHOPPER_BC_GUN_YAW,		m_angGun.y );
	m_angGun.x = SetBoneController( CHOPPER_BC_GUN_PITCH,	m_angGun.x );

	// FIXME: hack to make attack chopper shoot like a guy with a pistol
	if (m_flNextAttack > gpGlobals->curtime)
	{
		return false;
	}

	//  Don't fire if we're too far away
	if (GetEnemy())
	{
		float flDist = (GetAbsOrigin() - GetEnemy()->GetAbsOrigin()).Length();
		if (flDist > CHOPPER_MAX_GUN_DIST)
			return false;
	}
	Vector vGunDir = vBasePos - vTipPos;
	VectorNormalize( vGunDir );
	
	float fDotPr = DotProduct( vGunDir, vTargetDir );
	if (fDotPr > 0.95)
	{
		// FIXME: hack to make attack chopper shoot like a guy with a pistol
		m_flNextAttack = gpGlobals->curtime + random->RandomFloat(0.3,0.8);
		EmitSound( "NPC_AttackHelicopter.FireGun" );
		
		FireBullets( 1, vBasePos, vGunDir, VECTOR_CONE_1DEGREES, 8192, m_iAmmoType, 1 );
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Take damage from trace attacks if they hit the gunner
//-----------------------------------------------------------------------------
void CNPC_AttackHelicopter::TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr )
{
	//Msg( "%d %.0f\n", ptr->hitgroup, info.GetDamage() );

	// The base helicopter rejects trace attacks. The mounted guns in
	// the canals must damage the hull to trigger the map's retreat relay.
	if ( info.GetDamageType() & DMG_AIRBOAT )
	{
		CAI_BaseNPC::TraceAttack( info, vecDir, ptr );
		return;
	}

	// Other bullets can only hit the gunner.
	if ( ptr->hitgroup == 1 )
	{
		AddMultiDamage( info, this );
	}
	else
	{
		g_pEffects->Ricochet( ptr->endpos, ptr->plane.normal );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Report crossings of ten-percent health bands to map logic.
//-----------------------------------------------------------------------------
int CNPC_AttackHelicopter::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
	const int before = GetHealth();
	if ( m_bIndestructible && info.GetDamage() >= before )
		return 0;

	int result = BaseClass::OnTakeDamage_Alive( info );
	if ( before != GetHealth() && GetMaxHealth() > 0 )
	{
		int previous = (int)( 100.0f * before / GetMaxHealth() );
		int current = (int)( 100.0f * GetHealth() / GetMaxHealth() );
		if ( ( previous + 9 ) / 10 != ( current + 9 ) / 10 )
			m_OnHealthChanged.Set( current, this, this );
	}
	return result;
}

//-----------------------------------------------------------------------------
// Purpose: Come back to life!
//-----------------------------------------------------------------------------
void CNPC_AttackHelicopter::Event_Killed( const CTakeDamageInfo &info )
{
	if ( info.GetDamageType() & DMG_AIRBOAT )
	{
		BaseClass::Event_Killed( info );
		return;
	}

	// Don't drop another corpse if the next guy's not out on the gun yet
	if ( m_flLastCorpseFall > gpGlobals->curtime )
	{
		m_iHealth = 1;
		return;
	}

	m_flLastCorpseFall = gpGlobals->curtime + 3.0;

	// Revert back to full health
	m_iHealth = m_iMaxHealth;

	// Spawn a ragdoll combine guard
	float forceScale = info.GetDamage() * 75 * 4;
	Vector vecForceVector = RandomVector(-1,1);
	vecForceVector.z = 0.5;
	vecForceVector *= forceScale;

	CBaseEntity *pGib = CreateRagGib( "models/combine_soldier.mdl", GetAbsOrigin(), GetAbsAngles(), vecForceVector );
	if ( pGib )
	{
		pGib->SetOwnerEntity( this );
	}

	// Start the "new guy taking over the gunner spot" animation
}
