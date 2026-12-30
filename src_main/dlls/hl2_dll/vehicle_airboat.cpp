//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "vehicle_base.h"
#include "engine/IEngineSound.h"
#include "in_buttons.h"
#include "ammodef.h"
#include "IEffects.h"
#include "beam_shared.h"
#include "weapon_gauss.h"
#include "weapon_rpg.h"
#include "soundenvelope.h"
#include "decals.h"
#include "soundent.h"
#include "te_effect_dispatch.h"
#include "physics_saverestore.h"

#define	VEHICLE_HITBOX_DRIVER	1

#define AIRBOAT_LOCK_SPEED 10.0f // m_nSpeed is the absolute speed in mph.

#define AIRBOAT_SPLASH_RIPPLE	0
#define AIRBOAT_SPLASH_SPRAY	1
#define AIRBOAT_SPLASH_RIPPLE_SIZE	20.0f

static ConVar sk_airboat_max_ammo( "sk_airboat_max_ammo", "100" );
static ConVar sk_airboat_recharge_rate( "sk_airboat_recharge_rate", "15" );

class CPropAirboat : public CPropVehicleDriveable
{
	DECLARE_CLASS( CPropAirboat, CPropVehicleDriveable );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

public:

	virtual Vector BodyTarget( const Vector &posSrc, bool bNoisy );
	virtual Vector GetSmoothedVelocity();
	CPropAirboat() : m_bRestoringBoat( false ) {}
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_USE_IN_RADIUS; }
	bool ShouldSavePhysics() { return false; }
	bool CreateVPhysics();
	int Restore( IRestore &restore );
	virtual void OnRestore();

	// Blast damage arrives through the hull. Do not also damage the driver
	// via the direct radius trace or contacts with the boat itself.
	virtual bool PassengerShouldReceiveDamage( CTakeDamageInfo &info )
	{
		int type = info.GetDamageType();
		return ( type & DMG_VEHICLE ) || !( type & ( DMG_CRUSH | DMG_BLAST | DMG_RADIATION ) );
	}

	// CPropVehicle
	virtual void	ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMoveData );
	virtual void	DriveVehicle( CBasePlayer *pPlayer, CUserCmd *ucmd );
	virtual void	SetupMove( CBasePlayer *player, CUserCmd *ucmd, IMoveHelper *pHelper, CMoveData *move );

	// CBaseEntity
	void			Think(void);
	void			Precache( void );
	void			Spawn( void );

	virtual void	TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr );
	virtual int		OnTakeDamage( const CTakeDamageInfo &info );

	void InputEnableGun( inputdata_t &data );
	void ExitVehicle( int role );
	void MakeTracer( const Vector &start, const trace_t &tr, int type );
	void DoCustomImpactEffect( const trace_t &tr );

private:
	void UpdateGun( bool attack );
	void StopGun();
	void FireGun( int attachment, const Vector &muzzle, const Vector &direction );

	bool m_bHasGun;
	bool m_bGunFiring;
	// Keep the fractional charge in existing saves. Only replicate the
	// whole units shown on the HUD, with -1 reserved for an absent gun.
	void UpdateAmmoCount()
	{
		m_nAmmoCount = m_bHasGun ? clamp( (int)ceilf( m_flGunCharge - 0.0001f ), 0, 255 ) : -1;
	}
	CNetworkVar( int, m_nAmmoCount );
	float m_flGunCharge;
	float m_flNextHeavyShotTime;
	float m_flLastImpactEffectTime;

	void			UpdateSplashEffects( void );
	void			CreateSplash( int nSplashType );

private:

	bool m_bRestoringBoat;
	float						m_flHandbrakeTime;				// handbrake after the fact to keep vehicles from rolling
	bool						m_bInitialHandbrake;
};

LINK_ENTITY_TO_CLASS( prop_vehicle_airboat, CPropAirboat );

IMPLEMENT_SERVERCLASS_ST( CPropAirboat, DT_PropAirboat )
	SendPropInt( SENDINFO( m_nAmmoCount ), 9 ),
END_SEND_TABLE()

//---------------------------------------------------------
// Save/Restore
//---------------------------------------------------------
BEGIN_DATADESC( CPropAirboat )
	DEFINE_KEYFIELD( CPropAirboat, m_bHasGun, FIELD_BOOLEAN, "EnableGun" ),
	DEFINE_INPUTFUNC( CPropAirboat, FIELD_BOOLEAN, "EnableGun", InputEnableGun ),
	DEFINE_FIELD( CPropAirboat, m_flGunCharge, FIELD_FLOAT ),
	DEFINE_FIELD( CPropAirboat, m_flNextHeavyShotTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAirboat, m_flHandbrakeTime,			FIELD_TIME ),
	DEFINE_FIELD( CPropAirboat, m_bInitialHandbrake,		FIELD_BOOLEAN ),
END_DATADESC()

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAirboat::Precache( void )
{
	BaseClass::Precache();
	PrecacheScriptSound( "Airboat.FireGunLoop" );
	PrecacheScriptSound( "Airboat.FireGunRevDown" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CPropAirboat::Restore( IRestore &restore )
{
	m_bRestoringBoat = true;
	int result = BaseClass::Restore( restore );
	// Legacy saves inherit the driveable base's standstill-only default.
	m_flMinimumSpeedToEnterExit = AIRBOAT_LOCK_SPEED;
	return result;
}

void CPropAirboat::OnRestore()
{
	BaseClass::OnRestore();
	SetBodygroup( 1, m_bHasGun );
	m_bGunFiring = false;
	UpdateAmmoCount();

	// Older barnacle grabs could leave a walking driver parented to the
	// boat with world coordinates stored as a seat offset. Restore only
	// this inconsistent state, after both entities have been loaded.
	CBasePlayer *driver = ToBasePlayer( GetDriver() );
	if ( !driver || driver->GetVehicleEntity() != this || driver->GetMoveParent() != this ||
		 driver->GetMoveType() != MOVETYPE_WALK )
		return;

	Vector seat = GetAbsOrigin();
	QAngle angles = driver->GetAbsAngles();
	GetServerVehicle()->GetPassengerStartPoint( VEHICLE_DRIVER, &seat, &angles );
	driver->SetMoveType( MOVETYPE_NOCLIP );
	driver->SetAbsOrigin( seat );
}

// The raycast controller needs the current server's water traces. Recreate
// it from the script instead of deserializing IVP wheel and controller data.
bool CPropAirboat::CreateVPhysics()
{
	if ( !m_bRestoringBoat )
		return BaseClass::CreateVPhysics();
	// The physics block may request creation for the body, wheels and controller.
	if ( m_VehiclePhysics.GetVehicle() )
		return true;
	if ( !m_VehiclePhysics.Initialize( STRING( m_vehicleScript ), VEHICLE_TYPE_AIRBOAT_RAYCAST ) )
		return false;
	VPhysicsGetObject()->SetBuoyancyRatio( 0.0f );
	VPhysicsGetObject()->SetVelocity( &GetAbsVelocity(), NULL );
	// Normalize the old limit on load. The controller already reduces reverse thrust.
	m_VehiclePhysics.SetMaxReverseThrottle( -1.0f );
	return true;
}

void CPropAirboat::Spawn( void )
{
	// Setup vehicle as a ray-cast airboat.
	SetVehicleType( VEHICLE_TYPE_AIRBOAT_RAYCAST );
	SetCollisionGroup( COLLISION_GROUP_VEHICLE );

	BaseClass::Spawn();
	SetBodygroup( 1, m_bHasGun );
	m_flGunCharge = 0.0f;
	UpdateAmmoCount();

	// Handbrake data.
	m_flHandbrakeTime = gpGlobals->curtime + 0.1;
	m_bInitialHandbrake = false;
	m_VehiclePhysics.SetHasBrakePedal( false );
	m_flMinimumSpeedToEnterExit = AIRBOAT_LOCK_SPEED;

	m_takedamage = DAMAGE_EVENTS_ONLY;

	// Get the physics object so we can adjust the buoyancy.
	IPhysicsObject *pPhysAirboat = VPhysicsGetObject();
	if ( pPhysAirboat )
	{
		pPhysAirboat->SetBuoyancyRatio( 0.0f );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
Vector CPropAirboat::BodyTarget( const Vector &posSrc, bool bNoisy )
{
	IServerVehicle *vehicle = GetServerVehicle();
	if ( !vehicle || !vehicle->GetPassenger() )
		return WorldSpaceCenter();

	Vector eyes;
	QAngle angles;
	vehicle->GetVehicleViewPosition( VEHICLE_DRIVER, &eyes, &angles );
	return eyes;
}

// At low speed the hull can drift sideways. Predict travel along its bow
// until measured velocity becomes reliable, as in the Orange Box airboat.
Vector CPropAirboat::GetSmoothedVelocity()
{
	Vector velocity = BaseClass::GetSmoothedVelocity();
	float speed = velocity.Length();
	if ( speed >= 150.0f )
		return velocity;

	Vector forward;
	GetVectors( &forward, NULL, NULL );
	forward *= max( speed, 1.0f );
	if ( speed <= 75.0f )
		return forward;

	float blend = SimpleSplineRemapVal( speed, 75.0f, 150.0f, 0.0f, 1.0f );
	return forward + ( velocity - forward ) * blend;
}

void CPropAirboat::TraceAttack( const CTakeDamageInfo &info, const Vector &vecDir, trace_t *ptr )
{
	if ( ptr->hitbox == VEHICLE_HITBOX_DRIVER )
	{
		if ( m_hPlayer != NULL )
		{
			m_hPlayer->TakeDamage( info );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CPropAirboat::OnTakeDamage( const CTakeDamageInfo &info )
{
	//Do scaled up physic damage to the car
	CTakeDamageInfo physDmg = info;
	physDmg.ScaleDamage( 5 );
	if ( info.GetDamageType() & DMG_BLAST )
		physDmg.SetDamageForce( info.GetDamageForce() * 10 );
	VPhysicsTakeDamage( physDmg );

	if ( m_hPlayer && !( info.GetDamageType() & ( DMG_CRUSH | DMG_RADIATION ) ) )
	{
		CTakeDamageInfo passengerDamage = info;
		passengerDamage.SetDamageType( info.GetDamageType() | DMG_VEHICLE );
		m_hPlayer->TakeDamage( passengerDamage );
	}

	return 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAirboat::Think(void)
{
	BaseClass::Think();
	if ( m_bHasGun && !m_bGunFiring && (!m_hPlayer || !(m_hPlayer->m_nButtons & IN_ATTACK)) )
	{
		float capacity = sk_airboat_max_ammo.GetFloat();
		m_flGunCharge = min( capacity, m_flGunCharge + sk_airboat_recharge_rate.GetFloat() * gpGlobals->frametime );
		UpdateAmmoCount();
	}
	
	// set handbrake after physics sim settles down
	if ( gpGlobals->curtime < m_flHandbrakeTime )
	{
		SetNextThink( gpGlobals->curtime );
	}
	else if ( !m_bInitialHandbrake )	// after initial timer expires, set the handbrake
	{
		m_bInitialHandbrake = true;
		m_VehiclePhysics.SetHandbrake( true );
		m_VehiclePhysics.Think();
	}

	// play enter animation
	if ( (m_bEnterAnimOn || m_bExitAnimOn) && !IsSequenceFinished() )
	{
		StudioFrameAdvance();
	}
	else if ( IsSequenceFinished() )
	{
		if ( m_bExitAnimOn )
		{
			CBasePlayer *pPlayer = UTIL_PlayerByIndex(1);
			if ( pPlayer )
			{
				pPlayer->LeaveVehicle();		// now that sequence is finished, leave car
				Vector vecEyes;
				QAngle vecEyeAng;
				GetAttachment( "vehicle_driver_eyes", vecEyes, vecEyeAng );
				vecEyeAng.x = 0;
				vecEyeAng.z = 0;
				pPlayer->SnapEyeAngles( vecEyeAng );			
			}
			m_bExitAnimOn = false;
		}
		m_bEnterAnimOn = false;
		int iSequence = SelectWeightedSequence( ACT_IDLE );
		if ( iSequence > ACTIVITY_NOT_AVAILABLE )
		{
			m_flCycle = 0;
			m_flAnimTime = gpGlobals->curtime;
			ResetSequence( iSequence );
			ResetClientsideFrame();
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CPropAirboat::InputEnableGun( inputdata_t &data )
{
	StopGun();
	m_bHasGun = data.value.Bool();
	SetBodygroup( 1, m_bHasGun );
	m_flGunCharge = m_bHasGun ? sk_airboat_max_ammo.GetFloat() : 0.0f;
	UpdateAmmoCount();
	m_vecLookCrosshair = vec3_origin;
	m_vecGunCrosshair = vec3_origin;
}

void CPropAirboat::StopGun()
{
	if ( !m_bGunFiring )
		return;

	StopSound( "Airboat.FireGunLoop" );
	EmitSound( "Airboat.FireGunRevDown" );
	m_bGunFiring = false;
}

void CPropAirboat::ExitVehicle( int role )
{
	StopGun();
	BaseClass::ExitVehicle( role );
}

extern ConVar g_debug_vehicledriver;

// The missile hull is a point. Allow near misses within the Orange Box
// aiming cone and deflect incoming rockets away from the hull.
static void InterceptAPCMissile( CPropAirboat *boat, const Vector &origin, const Vector &sight, const Vector &ray )
{
	CMissile *missile = FindAPCMissileInCone( origin, sight, 2.5f );
	if ( !missile || missile->GetHealth() <= 0 )
		return;

	CTakeDamageInfo info( boat, boat, 1, DMG_AIRBOAT );
	CalculateBulletDamageForce( &info, GetAmmoDef()->Index( "AirboatGun" ), ray, missile->WorldSpaceCenter() );
	int before = missile->GetHealth();
	missile->TakeDamage( info );
	if ( g_debug_vehicledriver.GetBool() && before > missile->AugerHealth() && missile->GetHealth() <= missile->AugerHealth() )
		DevMsg( "Airboat intercepted APC missile %d at %d health\n", missile->entindex(), missile->GetHealth() );

	Vector push;
	CrossProduct( Vector( 0, 0, 1 ), ray, push );
	if ( VectorNormalize( push ) > 0.001f )
	{
		Vector heading;
		boat->GetVectors( &heading, NULL, NULL );
		if ( DotProduct( push, heading ) > 0 )
			push *= -1;
		missile->SetAbsVelocity( missile->GetAbsVelocity() + push * random->RandomFloat( 15, 25 ) );
	}
}

void CPropAirboat::UpdateGun( bool attack )
{
	// Use the driver sight line within the mount's travel. Outside it the
	// barrel, not the driver's view, determines where bullets land.
	Vector forward;
	m_hPlayer->EyeVectors( &forward );
	Vector eye = m_hPlayer->EyePosition();
	const Vector sight = forward;
	trace_t tr;
	UTIL_TraceLine( eye, eye + forward * MAX_TRACE_LENGTH, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	Vector aim = tr.endpos;
	int gun = LookupAttachment( "gun" );
	int barrel = LookupAttachment( "muzzle" );
	matrix3x4_t transform;
	if ( gun <= 0 || barrel <= 0 || !GetAttachment( gun, transform ) )
	{
		StopGun();
		return;
	}

	Vector local;
	VectorITransform( aim, transform, local );
	QAngle angles;
	VectorAngles( local, angles );
	float yaw = GetPoseParameter( "vehicle_weapon_yaw" ) + UTIL_AngleDiff( angles.y, 0 );
	float pitch = GetPoseParameter( "vehicle_weapon_pitch" ) + UTIL_AngleDiff( angles.x, 0 );
	float gunYaw = clamp( yaw, -165.0f, 75.0f );
	float gunPitch = clamp( pitch, -60.0f, 30.0f );
	SetPoseParameter( "vehicle_weapon_yaw", gunYaw );
	SetPoseParameter( "vehicle_weapon_pitch", gunPitch );
	InvalidateBoneCache();

	Vector muzzle;
	if ( !GetAttachment( barrel, muzzle, &forward ) )
	{
		StopGun();
		return;
	}
	m_vecLookCrosshair = aim;
	bool clamped = yaw != gunYaw || pitch != gunPitch;
	if ( clamped )
	{
		UTIL_TraceLine( muzzle, muzzle + forward * 4096, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		m_vecGunCrosshair = tr.endpos;
	}
	else
	{
		forward = aim - muzzle;
		VectorNormalize( forward );
		m_vecGunCrosshair = aim;
	}

	if ( !attack || m_flGunCharge <= 0.0f || m_bEnterAnimOn || m_bExitAnimOn )
	{
		StopGun();
		return;
	}

	if ( !m_bGunFiring )
	{
		EmitSound( "Airboat.FireGunLoop" );
		m_bGunFiring = true;
	}
	FireGun( barrel, muzzle, forward );
	InterceptAPCMissile( this, clamped ? muzzle : eye, clamped ? forward : sight, forward );
	// Three firing commands per charge unit, including fractional drain.
	m_flGunCharge = max( 0.0f, m_flGunCharge - 1.0f / 3.0f );
	UpdateAmmoCount();
	if ( m_flGunCharge <= 0.0f )
		StopGun();
}

void CPropAirboat::FireGun( int attachment, const Vector &muzzle, const Vector &direction )
{
	bool heavy = gpGlobals->curtime >= m_flNextHeavyShotTime;
	FireBulletsWithPlayerDamage( 0, heavy ? 1 : 2, muzzle, direction,
		heavy ? vec3_origin : VECTOR_CONE_5DEGREES, 4096, GetAmmoDef()->Index( "AirboatGun" ),
		1, -1, -1, 0, m_hPlayer, false, m_hPlayer, heavy ? 1000.0f : 1.0f );
	if ( heavy )
		m_flNextHeavyShotTime = gpGlobals->curtime + 0.2f;

	CEffectData data;
	data.m_nEntIndex = entindex();
	data.m_nHitBox = attachment;
	data.m_flScale = 1.0f;
	DispatchEffect( "AirboatMuzzleFlash", data );
}

void CPropAirboat::MakeTracer( const Vector &start, const trace_t &tr, int type )
{
	bool heavy = gpGlobals->curtime >= m_flNextHeavyShotTime;
	UTIL_Tracer( start, tr.endpos, entindex(), TRACER_DONT_USE_ATTACHMENT, 0, false,
		heavy ? "AirboatGunHeavyTracer" : "AirboatGunTracer" );
}

void CPropAirboat::DoCustomImpactEffect( const trace_t &tr )
{
	if ( m_flLastImpactEffectTime == gpGlobals->curtime )
		return;
	m_flLastImpactEffectTime = gpGlobals->curtime;
	trace_t impact = tr;
	UTIL_ImpactTrace( &impact, DMG_AIRBOAT, "AirboatGunImpact" );
}

void CPropAirboat::UpdateSplashEffects( void )
{
	// Splash effects.
	CreateSplash( AIRBOAT_SPLASH_RIPPLE );
//	CreateSplash( AIRBOAT_SPLASH_SPRAY );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAirboat::DriveVehicle( CBasePlayer *pPlayer, CUserCmd *ucmd )
{
	//Lose control when the player dies
	if ( pPlayer->IsAlive() == false )
		return;

	if ( m_bHasGun )
		UpdateGun( (ucmd->buttons & IN_ATTACK) != 0 );

	m_VehiclePhysics.UpdateDriverControls( ucmd->buttons, ucmd->frametime );

	// Create splashes.
	UpdateSplashEffects();

	// Save this data.
	m_nSpeed = m_VehiclePhysics.GetSpeed();
	m_nRPM = m_VehiclePhysics.GetRPM();	
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pPlayer - 
//			*pMoveData - 
//-----------------------------------------------------------------------------
void CPropAirboat::ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMoveData )
{
	BaseClass::ProcessMovement( pPlayer, pMoveData );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAirboat::SetupMove( CBasePlayer *player, CUserCmd *ucmd, IMoveHelper *pHelper, CMoveData *move )
{
	DriveVehicle( player, ucmd );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAirboat::CreateSplash( int nSplashType )
{
	Vector vecSplashPoint;
	QAngle vecSplashAngles;
	GetAttachment( "splash_pt", vecSplashPoint, vecSplashAngles );

	Vector vecForward, vecUp;
	AngleVectors( vecSplashAngles, &vecForward, &vecUp, NULL );

	CEffectData	data;
	data.m_vOrigin = vecSplashPoint;
	
	switch ( nSplashType )
	{
	case AIRBOAT_SPLASH_SPRAY:
		{
			Vector vecSplashDir;
			vecSplashDir = ( vecForward + vecUp ) * 0.5f;
			VectorNormalize( vecSplashDir );
			data.m_vNormal = vecSplashDir;
			data.m_flScale = 10.0f + random->RandomFloat( 0, 10.0f * 0.25 );
			DispatchEffect( "waterripple", data );
			DispatchEffect( "watersplash", data );
		}
	case AIRBOAT_SPLASH_RIPPLE:
		{
			Vector vecSplashDir;
			vecSplashDir = vecUp;
			data.m_vNormal = vecSplashDir;
			data.m_flScale = AIRBOAT_SPLASH_RIPPLE_SIZE + random->RandomFloat( 0, AIRBOAT_SPLASH_RIPPLE_SIZE * 0.25 );
			DispatchEffect( "waterripple", data );
		}
	default:
		{
			return;
		}
	}
}
