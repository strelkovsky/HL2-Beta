//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================
#include "cbase.h"
#include "vehicle_base.h"
#include "ammodef.h"
#include "IEffects.h"
#include "engine/IEngineSound.h"
#include "grenade_ar2.h"
#include "in_buttons.h"
#include "globalstate.h"
#include "basegrenade_shared.h"
#include "soundent.h"
#include "ai_basenpc.h"
#include "ndebugoverlay.h"
#include "npc_vehicledriver.h"
#include "weapon_rpg.h"
#include "explode.h"
#include "te_effect_dispatch.h"
#include "EntityFlame.h"
#include "gib.h"
#include "shake.h"
#include "apc_missile.inl"

extern ConVar g_debug_vehicledriver;
static const float APC_ROCKET_RANGE = 5500.0f;
static const float APC_GUN_RANGE = 1250.0f;

#define	COVER_TIME		( 15.0 )
static ConVar sk_apc_health( "sk_apc_health", "750" );

extern short g_sModelIndexFireball;
static const char *s_APCChunks[] =
{
	"models/gibs/helicopter_brokenpiece_01.mdl",
	"models/gibs/helicopter_brokenpiece_02.mdl",
	"models/gibs/helicopter_brokenpiece_03.mdl"
};

static const char *s_APCWreck[] =
{
	"models/combine_apc_destroyed_gib01.mdl",
	"models/combine_apc_destroyed_gib02.mdl",
	"models/combine_apc_destroyed_gib03.mdl",
	"models/combine_apc_destroyed_gib04.mdl",
	"models/combine_apc_destroyed_gib05.mdl",
	"models/combine_apc_destroyed_gib06.mdl"
};

// Spawn Flags
#define SF_APC_DRONE	1

#define CANNON_MAX_UP_PITCH		30
#define CANNON_MAX_DOWN_PITCH	10
#define CANNON_MAX_LEFT_YAW		30
#define CANNON_MAX_RIGHT_YAW	30

#define CANNON_BURST_SIZE		8
#define GRENADE_SALVO_SIZE		3

//-----------------------------------------------------------------------------
// Purpose: Four wheel physics vehicle server vehicle with weaponry
//-----------------------------------------------------------------------------
class CAPCFourWheelServerVehicle : public CFourWheelServerVehicle
{
	typedef CFourWheelServerVehicle BaseClass;
// IServerVehicle
public:
	bool		NPC_HasPrimaryWeapon( void ) { return true; }
	void		NPC_AimPrimaryWeapon( Vector vecTarget );
	bool		NPC_HasSecondaryWeapon( void ) { return true; }
	void		NPC_AimSecondaryWeapon( Vector vecTarget );

	// Weaponry
	void		Weapon_PrimaryRanges( float *flMinRange, float *flMaxRange );
	void		Weapon_SecondaryRanges( float *flMinRange, float *flMaxRange );
	float		Weapon_PrimaryCanFireAt( void );		// Return the time at which this vehicle's primary weapon can fire again
	float		Weapon_SecondaryCanFireAt( void );		// Return the time at which this vehicle's secondary weapon can fire again
};

//-----------------------------------------------------------------------------
// A driveable vehicle with a gun that shoots wherever the driver looks.
//-----------------------------------------------------------------------------
class CPropAPC : public CPropVehicleDriveable
{
	DECLARE_CLASS( CPropAPC, CPropVehicleDriveable );
public:
	// Look over the hull, even on a sloped embankment.
	virtual Vector EyePosition()
	{
		Vector roof = EntitySpaceCenter();
		roof.z = EntitySpaceMaxs().z;
		Vector eye;
		EntityToWorldSpace( roof, &eye );
		return eye;
	}

	// CBaseEntity
	virtual void Precache( void );
	void	Think( void );
	void OnRestore() override;
	void InputDestroy( inputdata_t &data );
	void FireDying();
	void CreateCorpse();
	void ThrowChunk( const Vector &origin );
	void DamageEffects( const Vector &point, int stage );
	void	Spawn(void);
	void	ItemPostFrame( CBasePlayer *player );

	// CPropVehicle
	virtual void	CreateServerVehicle( void );
	virtual void	DriveVehicle( float flFrameTime, int iButtons, int iButtonsDown, int iButtonsReleased );
	virtual void	ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMoveData );
	virtual Class_T	ClassifyPassenger( CBasePlayer *pPassenger, Class_T defaultClassification );
	virtual int		OnTakeDamage( const CTakeDamageInfo &info );
	virtual float	DamageModifier ( CTakeDamageInfo &info );
	virtual bool	CanControlVehicle( void );
	virtual void	EnterVehicle( CBasePlayer *pPlayer );

	void InitNPCWeapons() { m_iGrenadeSalvoLeft = 5; m_iCannonBurstLeft = 10; }
	void FireNPCRocket();
	void InputFireMissileAt( inputdata_t &data );
	void AimNPCGun( const Vector &target );
	bool IsInPrimaryFiringCone() const { return m_bInFiringCone; }
	void SetRocketTarget( CBaseEntity *target ) { m_hRocketTarget = target; }

	// Weaponry
	const Vector	&GetPrimaryGunOrigin( void ) { return m_vecGunOrigin; }
	void			AimPrimaryWeapon( Vector vecForward ) { m_vecGunAimForward = vecForward; }
	void			AimSecondaryWeaponAt( Vector vecTarget ) { m_vecGrenadeTarget = vecTarget; }
	float			PrimaryWeaponFireTime( void ) { return m_flCannonTime; }
	float			SecondaryWeaponFireTime( void ) { return m_flGrenadeTime; }

private:

	void	FireCannon( void );
	void	FireGrenade( void );

	float	m_flCannonTime;
	float	m_flGrenadeTime;
	float	m_flCoverTime;		// time your identity stays uncovered after firing from the apc
	float	m_flDangerSoundTime;

	// handbrake after the fact to keep vehicles from rolling
	float	m_flHandbrakeTime;
	bool	m_bInitialHandbrake;

	Vector	m_vecGunOrigin;
	Vector	m_vecGunAimForward;
	Vector	m_vecGrenadeTarget;
	bool	m_bLeftBarrel;
	bool	m_bCoverBlown;		// if you fire on someone, it will blow your cover
	int		m_iCannonBurstLeft;
	int		m_iGrenadeSalvoLeft;
	bool	m_bInFiringCone;
	EHANDLE	m_hRocketTarget;
	EHANDLE	m_hSpecificTarget;
	string_t m_iszMissileHint;
	int m_nRocketSide;
	COutputEvent m_OnFiredMissile;
	COutputEvent m_OnDamaged;
	COutputEvent m_OnDamagedByPlayer;
	COutputEvent m_OnDeath;

	DECLARE_DATADESC();
};

LINK_ENTITY_TO_CLASS( prop_vehicle_apc, CPropAPC );


BEGIN_DATADESC( CPropAPC )

	DEFINE_FIELD( CPropAPC, m_hSpecificTarget, FIELD_EHANDLE ),
	DEFINE_KEYFIELD( CPropAPC, m_iszMissileHint, FIELD_STRING, "missilehint" ),
	DEFINE_FIELD( CPropAPC, m_nRocketSide, FIELD_INTEGER ),
	DEFINE_INPUTFUNC( CPropAPC, FIELD_STRING, "FireMissileAt", InputFireMissileAt ),
	DEFINE_OUTPUT( CPropAPC, m_OnFiredMissile, "OnFiredMissile" ),
	DEFINE_FIELD( CPropAPC, m_hRocketTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( CPropAPC, m_bInFiringCone, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropAPC, m_flCannonTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAPC, m_flGrenadeTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAPC, m_flCoverTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAPC, m_flDangerSoundTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAPC, m_flHandbrakeTime, FIELD_TIME ),
	DEFINE_FIELD( CPropAPC, m_bInitialHandbrake, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropAPC, m_vecGunOrigin, FIELD_VECTOR ),
	DEFINE_FIELD( CPropAPC, m_vecGunAimForward, FIELD_VECTOR ),
	DEFINE_FIELD( CPropAPC, m_vecGrenadeTarget, FIELD_VECTOR ),
	DEFINE_FIELD( CPropAPC, m_bLeftBarrel, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropAPC, m_bCoverBlown, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CPropAPC, FIELD_VOID, "Destroy", InputDestroy ),
	DEFINE_OUTPUT( CPropAPC, m_OnDamaged, "OnDamaged" ),
	DEFINE_OUTPUT( CPropAPC, m_OnDamagedByPlayer, "OnDamagedByPlayer" ),
	DEFINE_OUTPUT( CPropAPC, m_OnDeath, "OnDeath" ),
	DEFINE_FIELD( CPropAPC, m_iCannonBurstLeft, FIELD_INTEGER ),
	DEFINE_FIELD( CPropAPC, m_iGrenadeSalvoLeft, FIELD_INTEGER ),

END_DATADESC()

//------------------------------------------------
// Spawn
//------------------------------------------------
void CPropAPC::Spawn( void )
{
	BaseClass::Spawn();
	m_iHealth = m_iMaxHealth = max( sk_apc_health.GetInt(), 1 );
	m_lifeState = LIFE_ALIVE;
	m_flCycle = 0;
	m_iCannonBurstLeft = CANNON_BURST_SIZE;
	m_iGrenadeSalvoLeft = GRENADE_SALVO_SIZE;

	m_flHandbrakeTime = gpGlobals->curtime + 0.1;
	m_bInitialHandbrake = false;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::Precache( void )
{
	BaseClass::Precache();
	UTIL_PrecacheOther( "apc_missile" );
	for ( int i = 0; i < ARRAYSIZE( s_APCWreck ); ++i )
		engine->PrecacheModel( s_APCWreck[i] );
	for ( int i = 0; i < ARRAYSIZE( s_APCChunks ); ++i )
		engine->PrecacheModel( s_APCChunks[i] );
	PrecacheScriptSound( "Weapon_AR2.Single" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::CreateServerVehicle( void )
{
	// Create our armed server vehicle
	m_pServerVehicle = new CAPCFourWheelServerVehicle();
	m_pServerVehicle->SetVehicle( this );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pMoveData - 
//-----------------------------------------------------------------------------
Class_T	CPropAPC::ClassifyPassenger( CBasePlayer *pPassenger, Class_T defaultClassification )
{ 
	// indicate we're a combine if the global says to be stealth and we have not been aggressive (shot)
	if ( ( GlobalEntity_GetState("player_stealth") == GLOBAL_ON) &&
		!m_bCoverBlown )
		return CLASS_COMBINE;	
	else
		return defaultClassification; 
}

//-----------------------------------------------------------------------------
// Purpose: check to see if player can use this vehicle or if it's been disabled
//-----------------------------------------------------------------------------
bool CPropAPC::CanControlVehicle( void )
{
	return m_lifeState == LIFE_ALIVE;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
float CPropAPC::DamageModifier ( CTakeDamageInfo &info ) 
{ 
	CTakeDamageInfo DmgInfo = info;
	// bullets, slashing and headbutts don't hurt us in the apc, neither do rockets
	if( (DmgInfo.GetDamageType() & DMG_BULLET) || (DmgInfo.GetDamageType() & DMG_SLASH) ||
		(DmgInfo.GetDamageType() & DMG_CLUB) || (DmgInfo.GetDamageType() & DMG_BLAST) )
	{
		return (0);
	}
	else
	{
		return 1.0; 
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::OnRestore()
{
	BaseClass::OnRestore();
	// Legacy vehicles kept regenerating armor outside the entity health fields.
	if ( m_iMaxHealth <= 0 && m_lifeState == LIFE_ALIVE )
		m_iHealth = m_iMaxHealth = max( sk_apc_health.GetInt(), 1 );
}

void CPropAPC::InputDestroy( inputdata_t &data )
{
	CTakeDamageInfo info( this, this, m_iHealth, DMG_BLAST );
	info.SetDamagePosition( WorldSpaceCenter() );
	info.SetDamageForce( Vector( 0, 0, 1 ) );
	TakeDamage( info );
}

int CPropAPC::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( m_lifeState != LIFE_ALIVE || m_iHealth <= 0 )
		return 0;

	CBaseEntity *attacker = info.GetAttacker();
	m_OnDamaged.FireOutput( attacker, this );
	if ( attacker && attacker->IsPlayer() )
		m_OnDamagedByPlayer.FireOutput( attacker, this );

	if ( m_hPlayer )
		m_hPlayer->TakeDamage( info );

	if ( !( info.GetDamageType() & ( DMG_BLAST | DMG_AIRBOAT ) ) || info.GetDamage() <= 0 )
		return 1;

	int previous = m_iHealth;
	m_iHealth = max( 0, (int)( previous - info.GetDamage() ) );
	if ( g_debug_vehicledriver.GetBool() )
		DevMsg( "APC %s health %d -> %d\n", GetDebugName(), previous, (int)m_iHealth );
	if ( m_iHealth == 0 )
	{
		// Let map outputs release suspended vehicles before the death volley.
		m_lifeState = LIFE_DYING;
		m_OnDeath.FireOutput( attacker, this );

		CPASFilter filter( GetAbsOrigin() );
		for ( int i = 0; i < 5; ++i )
		{
			Vector point;
			for ( int axis = 0; axis < 3; ++axis )
				point[axis] = random->RandomFloat( GetAbsMins()[axis], GetAbsMaxs()[axis] );
			te->Explosion( filter, random->RandomFloat( 0, 1 ), &point, g_sModelIndexFireball,
				random->RandomInt( 4, 10 ), random->RandomInt( 8, 15 ),
				TE_EXPLFLAG_NODLIGHTS | ( i < 2 ? 0 : TE_EXPLFLAG_NOPARTICLES ), 100, 0 );
		}
		int count = random->RandomInt( 1, 4 );
		for ( int i = 0; i < count; ++i )
			ThrowChunk( WorldSpaceCenter() );

		m_iGrenadeSalvoLeft = 4;
		m_flGrenadeTime = gpGlobals->curtime;
		SetNextThink( gpGlobals->curtime );
		return 0;
	}

	int stage = previous * 4 / m_iMaxHealth;
	if ( stage != m_iHealth * 4 / m_iMaxHealth )
		DamageEffects( info.GetDamagePosition(), 4 - stage );
	return 1;
}

void CPropAPC::ThrowChunk( const Vector &origin )
{
	CGib *chunk = static_cast<CGib *>( CreateEntityByName( "gib" ) );
	if ( !chunk )
		return;

	chunk->SetAbsOrigin( origin );
	chunk->SetAbsAngles( QAngle( random->RandomFloat( -90, 90 ), random->RandomFloat( -90, 90 ), 0 ) );
	chunk->Spawn( s_APCChunks[random->RandomInt( 0, ARRAYSIZE( s_APCChunks ) - 1 )] );
	chunk->SetBloodColor( DONT_BLEED );
	chunk->SetOwnerEntity( this );
	chunk->m_lifeTime = random->RandomFloat( 6, 8 );
	Vector velocity;
	AngleVectors( QAngle( random->RandomFloat( -40, 0 ), random->RandomFloat( 0, 360 ), 0 ), &velocity );
	velocity *= random->RandomFloat( 300, 900 );
	velocity += GetAbsVelocity();
	chunk->SetAbsVelocity( velocity );
	IPhysicsObject *body = chunk->VPhysicsInitNormal( SOLID_VPHYSICS, chunk->GetSolidFlags(), false );
	if ( body )
	{
		AngularImpulse spin = RandomAngularImpulse( -180, 180 );
		body->SetVelocity( &velocity, &spin );
	}
	CEntityFlame *flame = CEntityFlame::Create( chunk );
	if ( flame )
		flame->SetLifetime( chunk->m_lifeTime );
}

void CPropAPC::DamageEffects( const Vector &point, int stage )
{
	Vector origin = point == vec3_origin ? WorldSpaceCenter() : point;
	SmokeTrail *trail = SmokeTrail::CreateSmokeTrail();
	if ( trail )
	{
		char name[16];
		Q_snprintf( name, sizeof( name ), "damage%d", stage );
		int attachment = LookupAttachment( name );
		trail->m_SpawnRate = 4;
		trail->m_ParticleLifetime = 5;
		trail->m_StartColor.Init( 0.7f, 0.7f, 0.7f );
		trail->m_EndColor.Init( 0.6f, 0.6f, 0.6f );
		trail->m_StartSize = 32;
		trail->m_EndSize = 64;
		trail->m_SpawnRadius = 4;
		trail->m_Opacity = 0.5f;
		trail->m_MinSpeed = trail->m_MaxSpeed = 16;
		trail->m_MinDirectedSpeed = trail->m_MaxDirectedSpeed = 16;
		trail->SetLifetime( 5 );
		trail->SetParent( this, max( attachment, 0 ) );
		if ( attachment > 0 )
			trail->SetLocalOrigin( vec3_origin );
		else
			trail->SetAbsOrigin( origin );
		trail->SetLocalAngles( QAngle( -90, 0, 0 ) );
	}
	ExplosionCreate( origin, vec3_angle, this, 1000, 500, false,
		SF_ENVEXPLOSION_NOSPARKS | SF_ENVEXPLOSION_NODLIGHTS | SF_ENVEXPLOSION_NOSMOKE );
	UTIL_ScreenShake( origin, 25, 150, 1, 750, SHAKE_START );
	ThrowChunk( origin );
}

void CPropAPC::FireDying()
{
	Vector source;
	if ( GetAttachment( "cannon_muzzle", source ) )
	{
		Vector direction;
		direction.Random( -1, 1 );
		direction.z = fabs( direction.z );
		VectorNormalize( direction );
		QAngle angles;
		VectorAngles( direction, angles );
		CAPCMissile *rocket = static_cast<CAPCMissile *>( CBaseEntity::Create( "apc_missile", source, angles, this ) );
		if ( rocket )
			rocket->LaunchDying( direction * random->RandomFloat( 600, 1000 ) );
	}
	if ( --m_iGrenadeSalvoLeft <= 0 )
	{
		CreateCorpse();
		return;
	}
	m_flGrenadeTime = gpGlobals->curtime + random->RandomFloat( 0.166f, 0.333f );
	SetNextThink( m_flGrenadeTime );
}

void CPropAPC::CreateCorpse()
{
	m_lifeState = LIFE_DEAD;
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_fEffects |= EF_NODRAW;
	if ( m_hNPCDriver )
		UTIL_Remove( m_hNPCDriver );
	for ( int i = 0; i < ARRAYSIZE( s_APCWreck ); ++i )
	{
		CBaseEntity *piece = CBaseEntity::CreateNoSpawn( "prop_physics", GetAbsOrigin(), GetAbsAngles() );
		if ( !piece )
			continue;
		piece->SetModelName( AllocPooledString( s_APCWreck[i] ) );
		if ( DispatchSpawn( piece ) < 0 )
			continue;
		IPhysicsObject *body = piece->VPhysicsGetObject();
		if ( !body )
			continue;
		float mass = body->GetMass();
		Vector velocity = GetAbsVelocity();
		AngularImpulse spin( 0, 0, 0 );
		if ( mass > 0 && mass < 200 )
		{
			Vector outward = piece->WorldSpaceCenter() - WorldSpaceCenter();
			outward.z = fabs( outward.z );
			VectorNormalize( outward );
			velocity += outward * ( random->RandomFloat( 150, 300 ) * 100 / mass );
			velocity.z += 100;
			spin = RandomAngularImpulse( -500, 500 );
			piece->SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		}
		body->SetVelocity( &velocity, &spin );
		CEntityFlame *flame = CEntityFlame::Create( piece );
		if ( flame )
			flame->SetLifetime( 60 );
	}
	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pMoveData - 
//-----------------------------------------------------------------------------
void CPropAPC::ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMoveData )
{
	BaseClass::ProcessMovement( pPlayer, pMoveData );

	if ( m_flDangerSoundTime > gpGlobals->curtime )
		return;

	QAngle vehicleAngles = GetLocalAngles();
	Vector vecStart = GetAbsOrigin();
	Vector vecDir;

	GetVectors( &vecDir, NULL, NULL );

	// Make danger sounds ahead of the APC
	trace_t	tr;
	Vector	vecSpot, vecLeftDir, vecRightDir;

	// lay down sound path
	vecSpot = vecStart + vecDir * 600;
	CSoundEnt::InsertSound( SOUND_DANGER, vecSpot, 400, 0.1, this );

	// put sounds a bit to left and right but slightly closer to APC to make a "cone" of sound 
	// in front of it
	QAngle leftAngles = vehicleAngles;
	leftAngles[YAW] += 20;
	VehicleAngleVectors( leftAngles, &vecLeftDir, NULL, NULL );
	vecSpot = vecStart + vecLeftDir * 400;
	UTIL_TraceLine( vecStart, vecSpot, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	CSoundEnt::InsertSound( SOUND_DANGER, vecSpot, 400, 0.1, this );

	QAngle rightAngles = vehicleAngles;
	rightAngles[YAW] -= 20;
	VehicleAngleVectors( rightAngles, &vecRightDir, NULL, NULL );
	vecSpot = vecStart + vecRightDir * 400;
	UTIL_TraceLine( vecStart, vecSpot, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	CSoundEnt::InsertSound( SOUND_DANGER, vecSpot, 400, 0.1, this);

	m_flDangerSoundTime = gpGlobals->curtime + 0.3;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::Think( void )
{
	if ( m_lifeState == LIFE_DYING )
	{
		if ( gpGlobals->curtime >= m_flGrenadeTime )
			FireDying();
		else
			SetNextThink( m_flGrenadeTime );
		return;
	}

	BaseClass::Think();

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

	StudioFrameAdvance();

	if ( IsSequenceFinished() )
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
void CPropAPC::DriveVehicle( float flFrameTime, int iButtons, int iButtonsDown, int iButtonsReleased )
{
	VectorTransform( Vector( 0, 42, 84 ), EntityToWorldTransform(), m_vecGunOrigin );

	if ( iButtons & IN_ATTACK )
	{
		FireCannon();
		m_bCoverBlown = true;
		m_flCoverTime = gpGlobals->curtime + COVER_TIME;
	}
	else if ( iButtons & IN_ATTACK2 )
	{
		if ( m_hNPCDriver )
			FireNPCRocket();
		else
			FireGrenade();
		m_bCoverBlown = true;
		m_flCoverTime = gpGlobals->curtime + COVER_TIME;
	}

	// need to reset cover blown flag??
	if ( gpGlobals->curtime > m_flCoverTime )
	{
		m_bCoverBlown = false;
	}

	BaseClass::DriveVehicle( flFrameTime, iButtons, iButtonsDown, iButtonsReleased );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::ItemPostFrame( CBasePlayer *player )
{
	// Aim the cannon
	QAngle	transAngles = m_hPlayer->EyeAngles();
	Vector	viewDir;
	// constrain the firing pitch (don't fire at ground, etc.)
	if ( (transAngles[PITCH] < 90) && ( transAngles[PITCH] > CANNON_MAX_DOWN_PITCH) )
		transAngles[PITCH] = CANNON_MAX_DOWN_PITCH;
	if ( (transAngles[PITCH] > 180) && (transAngles[PITCH] < 360 - CANNON_MAX_UP_PITCH ) )	// pointing too high?
		transAngles[PITCH] = 360 - CANNON_MAX_UP_PITCH;
	//transAngles[PITCH] -= 3;		// adjust shot angle
	AngleVectors( transAngles, &viewDir );
	AimPrimaryWeapon( viewDir );

	// Aim the grenade launcher
	Vector vecForward;
	trace_t	tr;
	m_hPlayer->EyeVectors( &vecForward, NULL, NULL );
	Vector	endPos = m_hPlayer->EyePosition() + ( vecForward * MAX_TRACE_LENGTH );
	UTIL_TraceLine( m_hPlayer->EyePosition(), endPos, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	AimSecondaryWeaponAt( tr.endpos );
}


//-----------------------------------------------------------------------------
void CPropAPC::FireCannon( void )
{
	if ( m_flCannonTime > gpGlobals->curtime )
		return;

	// If we're still firing the salvo, fire quickly
	if ( m_hNPCDriver )
	{
		if ( !m_bInFiringCone || !GetAttachment( "muzzle", m_vecGunOrigin, &m_vecGunAimForward ) )
			return;
		m_flCannonTime = gpGlobals->curtime + 0.075f;
		if ( --m_iCannonBurstLeft <= 0 )
		{
			m_iCannonBurstLeft = 10;
			m_flCannonTime = gpGlobals->curtime + 2.0f;
		}
		FireBullets( 1, m_vecGunOrigin, m_vecGunAimForward, VECTOR_CONE_8DEGREES,
			MAX_TRACE_LENGTH, GetAmmoDef()->Index( "MediumRound" ), 1 );
		QAngle flash;
		VectorAngles( m_vecGunAimForward, flash );
		g_pEffects->MuzzleFlash( m_vecGunOrigin, flash, 2.0f, MUZZLEFLASH_TYPE_DEFAULT );
		EmitSound( "Weapon_AR2.Single" );
		return;
	}

	m_iCannonBurstLeft--;
	if ( m_iCannonBurstLeft > 0 )
	{
		m_flCannonTime = gpGlobals->curtime + RandomFloat( 0.1, 0.2 );
	}
	else
	{
		// Reload the salvo
		m_iCannonBurstLeft = CANNON_BURST_SIZE;
		m_flCannonTime = gpGlobals->curtime + 4.0f;
	}

	QAngle vecAngles;
	VectorAngles( m_vecGunAimForward, vecAngles );
	Vector vecRight;
	AngleVectors( vecAngles, NULL, &vecRight, NULL );

	// Alternate barrels
	Vector shotOfs;
	if ( m_bLeftBarrel )
	{
		shotOfs = m_vecGunOrigin + ( vecRight * -8.0f );
	}
	else
	{
		shotOfs = m_vecGunOrigin + ( vecRight * 8.0f );
	}
	m_bLeftBarrel = !m_bLeftBarrel;

	// Fire the round
	int	bulletType = GetAmmoDef()->Index("MediumRound");
	FireBullets( 1, shotOfs, m_vecGunAimForward, VECTOR_CONE_4DEGREES, MAX_TRACE_LENGTH, bulletType, 1 );
	g_pEffects->MuzzleFlash( shotOfs, vecAngles, 2.0f, MUZZLEFLASH_TYPE_DEFAULT );

	EmitSound( "PropAPC.FireCannon" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CPropAPC::FireGrenade( void )
{
	if ( m_flGrenadeTime > gpGlobals->curtime )
		return;

	// Launch a grenade to hit the current grenade target
	Vector vecGrenOrg = GetLocalOrigin() + Vector(0,0,32);
	Vector vecVelocity = VecCheckToss( this, vecGrenOrg, m_vecGrenadeTarget, -1, 0.5, true );
	if ( vecVelocity == vec3_origin )
		return;

	// If we're still firing the salvo, fire quickly
	m_iGrenadeSalvoLeft--;
	if ( m_iGrenadeSalvoLeft > 0 )
	{
		m_flGrenadeTime = gpGlobals->curtime + RandomFloat( 0.1,0.3 );
	}
	else
	{
		// Reload the salvo
		m_iGrenadeSalvoLeft = GRENADE_SALVO_SIZE;
		m_flGrenadeTime = gpGlobals->curtime + 4.0f;
	}

	// Launch the grenade
	CBaseGrenade *pGrenade = (CBaseGrenade*)CreateNoSpawn( "npc_contactgrenade", vecGrenOrg, vec3_angle, this );
	pGrenade->Spawn();
	pGrenade->SetOwner( (CBaseCombatCharacter*)GetDriver() );
	pGrenade->SetOwnerEntity( this );
	QAngle vecSpin;
	vecSpin.x = random->RandomFloat( -1000.0, 1000.0 );
	vecSpin.y = random->RandomFloat( -1000.0, 1000.0 );
	vecSpin.z = random->RandomFloat( -1000.0, 1000.0 );
	pGrenade->SetAbsVelocity( vecVelocity );
	pGrenade->SetLocalAngularVelocity( vecSpin );

	EmitSound( "PropAPC.FireRocket" );
	UTIL_Smoke(m_vecGunOrigin,random->RandomInt(10, 15), 10);
}

//-------------------------------------------------------------
// EnterVehicle -- play animation of getting into the vehicle
//-------------------------------------------------------------
void CPropAPC::EnterVehicle( CBasePlayer *pPlayer )
{
	BaseClass::EnterVehicle( pPlayer );

	// setup to play "enter" sequence
	int iSequence = LookupSequence( "enter" );
	// skip if no animation present
	if ( iSequence > ACTIVITY_NOT_AVAILABLE )
	{
		m_flCycle = 0;
		m_flAnimTime = gpGlobals->curtime;
		ResetSequence( iSequence );
		ResetClientsideFrame();
		m_bEnterAnimOn = true;
	}
}

//========================================================================================================================================
// APC FOUR WHEEL PHYSICS VEHICLE SERVER VEHICLE
//========================================================================================================================================
//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAPCFourWheelServerVehicle::NPC_AimPrimaryWeapon( Vector vecTarget )
{
	CPropAPC *pAPC = ((CPropAPC*)m_pVehicle);

	if ( pAPC->m_hNPCDriver )
	{
		pAPC->AimNPCGun( vecTarget );
		return;
	}
	Vector vecToTarget = ( vecTarget - pAPC->GetPrimaryGunOrigin() );
	VectorNormalize( vecToTarget );
	pAPC->AimPrimaryWeapon( vecToTarget );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAPCFourWheelServerVehicle::NPC_AimSecondaryWeapon( Vector vecTarget )
{
	// Add some random noise
	Vector vecOffset = vecTarget + RandomVector( -128, 128 );
	((CPropAPC*)m_pVehicle)->AimSecondaryWeaponAt( vecOffset );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAPCFourWheelServerVehicle::Weapon_PrimaryRanges( float *flMinRange, float *flMaxRange )
{
	*flMinRange = 0;
	*flMaxRange = APC_GUN_RANGE;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CAPCFourWheelServerVehicle::Weapon_SecondaryRanges( float *flMinRange, float *flMaxRange )
{
	*flMinRange = APC_GUN_RANGE;
	*flMaxRange = APC_ROCKET_RANGE;
}

//-----------------------------------------------------------------------------
// Purpose: Return the time at which this vehicle's primary weapon can fire again
//-----------------------------------------------------------------------------
float CAPCFourWheelServerVehicle::Weapon_PrimaryCanFireAt( void )
{
	return ((CPropAPC*)m_pVehicle)->PrimaryWeaponFireTime();
}

//-----------------------------------------------------------------------------
// Purpose: Return the time at which this vehicle's secondary weapon can fire again
//-----------------------------------------------------------------------------
float CAPCFourWheelServerVehicle::Weapon_SecondaryCanFireAt( void )
{
	return ((CPropAPC*)m_pVehicle)->SecondaryWeaponFireTime();;
}

void CPropAPC::AimNPCGun( const Vector &target )
{
	m_bInFiringCone = false;
	matrix3x4_t base;
	Vector barrel;
	if ( !GetAttachment( LookupAttachment( "gun_base" ), base ) || !GetAttachment( "gun_def", barrel ) )
		return;

	Vector local, offset;
	VectorITransform( target, base, local );
	VectorITransform( barrel, base, offset );
	float d2 = local.LengthSqr();
	if ( d2 <= offset.LengthSqr() )
		return;

	float yaw = RAD2DEG( atan2( local.y, local.x ) + atan2( offset.y, sqrt( d2 - offset.y * offset.y ) ) );
	float pitch = -RAD2DEG( atan2( local.z, local.Length2D() ) + atan2( -offset.z, sqrt( d2 - offset.z * offset.z ) ) );
	SetPoseParameter( "vehicle_weapon_yaw", yaw );
	SetPoseParameter( "vehicle_weapon_pitch", pitch );
	m_bInFiringCone = fabs( GetPoseParameter( "vehicle_weapon_pitch" ) - pitch ) < 1e-3f &&
		fabs( GetPoseParameter( "vehicle_weapon_yaw" ) - yaw ) < 1e-3f;
}

void CPropAPC::InputFireMissileAt( inputdata_t &data )
{
	m_hSpecificTarget = gEntList.FindEntityByName( NULL, data.value.String(), data.pActivator );
	if ( !m_hSpecificTarget )
		DevWarning( 2, "%s cannot find missile target %s\n", GetDebugName(), data.value.String() );
}

void CPropAPC::FireNPCRocket()
{
	if ( gpGlobals->curtime < m_flGrenadeTime || ( !m_hRocketTarget && !m_hSpecificTarget ) )
		return;

	Vector source;
	if ( !GetAttachment( "cannon_muzzle", source ) )
		return;
	static const float sides[] = { 0.966f, 0.866f, 0.5f, -0.5f, -0.866f, -0.966f };
	Vector forward;
	GetVectors( &forward, NULL, NULL );
	float side = sides[m_nRocketSide];
	Vector direction( -forward.y * side, forward.x * side, 1 );
	VectorNormalize( direction );
	QAngle angles;
	VectorAngles( direction, angles );
	CAPCMissile *rocket = static_cast<CAPCMissile *>( CBaseEntity::Create( "apc_missile", source, angles, this ) );
	if ( !rocket )
		return;

	m_nRocketSide = ( m_nRocketSide + 1 ) % ARRAYSIZE( sides );
	m_flGrenadeTime = gpGlobals->curtime + 1.5f;
	if ( --m_iGrenadeSalvoLeft <= 0 )
	{
		m_iGrenadeSalvoLeft = 5;
		m_flGrenadeTime = gpGlobals->curtime + random->RandomFloat( 3.0f, 4.0f );
	}
	CBaseEntity *target = m_hSpecificTarget ? m_hSpecificTarget.Get() : m_hRocketTarget.Get();
	rocket->Launch( target, m_hSpecificTarget ? NULL_STRING : m_iszMissileHint, direction * 800.0f );
	m_hSpecificTarget = NULL;
	EmitSound( "PropAPC.FireRocket" );
	if ( g_debug_vehicledriver.GetBool() )
		DevMsg( "APC %s fired at %s\n", GetDebugName(), target->GetDebugName() );
	m_OnFiredMissile.FireOutput( this, this );
}

#include "npc_apcdriver.inl"
