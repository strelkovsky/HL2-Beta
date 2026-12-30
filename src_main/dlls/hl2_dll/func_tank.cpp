//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "Sprite.h"
#include "EnvLaser.h"
#include "basecombatweapon.h"
#include "explode.h"
#include "EventQueue.h"
#include "gamerules.h"
#include "ammodef.h"
#include "in_buttons.h"
#include "soundent.h"
#include "soundenvelope.h"
#include "ndebugoverlay.h"
#include "grenade_beam.h"
#include "weapon_rpg.h"
#include "vstdlib/random.h"
#include "engine/IEngineSound.h"
#include "triggers.h"
#include "physics_cannister.h"
#include "decals.h"
#include "shake.h"
#include "particle_smokegrenade.h"
#include "player.h"
#include "EntityList.h"
#include "mapentities.h"
#include "ai_basenpc.h"
#include "ai_motor.h"
#include "ai_pathfinder.h"
#include "entitymapdata.h"
#include "effect_dispatch_data.h"
#include "te_effect_dispatch.h"

static const int TANK_EFFECT_AR2 = 1;
// Weapon_functank.Single from Orange Box is absent from the legacy sound manifest.
static const char *s_MountSound = "weapons/ar1/ar1_dist1.wav";

ConVar mortar_visualize("mortar_visualize", "0" );

#define SF_TANK_ACTIVE			0x0001
#define SF_TANK_PLAYER			0x0002
#define SF_TANK_HUMANS			0x0004
#define SF_TANK_ALIENS			0x0008
#define SF_TANK_LINEOFSIGHT		0x0010
#define SF_TANK_CANCONTROL		0x0020
#define	SF_TANK_DAMAGE_KICK		0x0040	// Kick when take damage
#define	SF_TANK_AIM_AT_POS		0x0080	// Aim at a particular position
#define SF_TANK_AIM_ASSISTANCE  0x0100
#define SF_TANK_NPC_CONTROLLABLE 0x0400
#define SF_TANK_NPC_SET_CONTROLLER 0x0800
#define SF_TANK_NOTSOLID        0x8000
#define SF_TANK_SOUNDON         0x10000



enum TANKBULLET
{
	TANK_BULLET_NONE	= 0,
	TANK_BULLET_SMALL	= 1,
	TANK_BULLET_MEDIUM	= 2,
	TANK_BULLET_LARGE	= 3,
};

#define FUNCTANK_FIREVOLUME	1000


//			Custom damage
//			env_laser (duration is 0.5 rate of fire)
//			rockets
//			explosion?

class CFuncTank : public CBaseEntity
{
	DECLARE_CLASS( CFuncTank, CBaseEntity );
public:
	~CFuncTank( void );
	void OnRestore();
	void PhysicsSimulate();
	void RestoreMountKeys( bool speedOnly = false );
	void ConfigureMount( bool restoring );
	void InputStopFindingNPCs( inputdata_t &data ) { m_bStopFindingNPCs = true; }
	void InputStartFindingNPCs( inputdata_t &data );
	void InputForceNPCOff( inputdata_t &data ) { ReleaseNPC(); }
	void UpdateOnRemove()
	{
		if ( m_hOperator || m_bManned ) ReleaseNPC();
		BaseClass::UpdateOnRemove();
	}
	void InputFindNPCToManTank( inputdata_t &data );
	void FindOperator( CBaseEntity *specified );
	void ReleaseNPC();
	void UpdateOperator();
	bool CanAimAt( CBaseEntity *target );
	string_t m_iszManPoint;
	EHANDLE m_hOperator, m_hStand, m_hGunEnemy;
	bool m_bStopFindingNPCs, m_bManned;
	float m_flFindTime, m_flMountDeadline, m_flLockTime;
	int m_iPlayerDamage;
	COutputEvent m_OnGotController, m_OnLostController;
	void UpdateMountPose();
	void MakeTracer( const Vector &start, const trace_t &tr, int type );
	void InputSetDamage( inputdata_t &data ) { m_iBulletDamage = data.value.Int(); }

	string_t m_iszYawPose, m_iszPitchPose, m_iszPivot, m_iszMuzzle;
	float m_flYawCenter, m_flPitchCenter;
	int m_iEffectHandling;
	int m_iPivot, m_iMuzzle;
	bool m_bUsePose;
	COutputEvent m_OnGotPlayerController, m_OnLostPlayerController;
	void	Spawn( void );
	void	Activate( void );
	void	Precache( void );
	bool	CreateVPhysics( void );
	bool	KeyValue( const char *szKeyName, const char *szValue );

	int	ObjectCaps( void ) 
	{ 
		return (BaseClass::ObjectCaps() | FCAP_IMPULSE_USE | ( ( m_bUsePose || HasSpawnFlags( SF_TANK_NOTSOLID ) ) ? FCAP_USE_IN_RADIUS : 0 ));
	}
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void	Think( void );
	void	TrackTarget( void );
	int		DrawDebugTextOverlays(void);

	virtual void FiringSequence( const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
	virtual void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );

	void	StartRotSound( void );
	void	StopRotSound( void );

	inline bool IsActive( void ) { return (m_spawnflags & SF_TANK_ACTIVE)?TRUE:FALSE; }

	// Input handlers.
	void InputActivate( inputdata_t &inputdata );
	void InputDeactivate( inputdata_t &inputdata );
	void InputSetFireRate( inputdata_t &inputdata );
	void InputSetTargetDir( inputdata_t &inputdata );
	void InputSetTargetPosition( inputdata_t &inputdata );
	void InputSetTargetEntityName( inputdata_t &inputdata );
	void InputSetTargetEntity( inputdata_t &inputdata );

	void TankActivate(void);
	void TankDeactivate(void);

	inline bool CanFire( void );
	bool		InRange( float range );

	void		TankTrace( const Vector &vecStart, const Vector &vecForward, const Vector &vecSpread, trace_t &tr );
	void		TraceAttack( CBaseEntity *pAttacker, float flDamage, const Vector &vecDir, trace_t *ptr, int bitsDamageType);

	virtual Vector WorldBarrelPosition( void )
	{
		if ( m_iMuzzle && GetParent() && GetParent()->GetBaseAnimating() )
		{
			Vector pos;
			QAngle ang;
			if ( GetParent()->GetBaseAnimating()->GetAttachment( m_iMuzzle, pos, ang ) )
				return pos;
		}
		EntityMatrix tmp;
		tmp.InitFromEntity( this );
		return tmp.LocalToWorld( m_barrelPos );
	}

	void		UpdateMatrix( void )
	{
		m_parentMatrix.InitFromEntity( GetParent(), m_iPivot );
	}
	QAngle		AimBarrelAt( const Vector &parentTarget );

	bool	ShouldSavePhysics()	{ return false; }
	
	DECLARE_DATADESC();

	bool OnControls( CBaseEntity *pTest );
	bool StartControl( CBasePlayer *pController );
	virtual void StopControl( void );
	virtual void ControllerPostFrame( void );

	CBaseEntity *FindTarget( string_t targetName, CBaseEntity *pActivator );

protected:
	CBasePlayer*	m_pController;
	float			m_flNextAttack;
	Vector			m_vecControllerUsePos;
	
	float			m_yawCenter;	// "Center" yaw
	float			m_yawRate;		// Max turn rate to track targets
	float			m_yawRange;		// Range of turning motion (one-sided: 30 is +/- 30 degress from center)
									// Zero is full rotation
	float			m_yawTolerance;	// Tolerance angle

	float			m_pitchCenter;	// "Center" pitch
	float			m_pitchRate;	// Max turn rate on pitch
	float			m_pitchRange;	// Range of pitch motion as above
	float			m_pitchTolerance;	// Tolerance angle

	float			m_fireLast;		// Last time I fired
	float			m_fireRate;		// How many rounds/second
	float			m_lastSightTime;// Last time I saw target
	float			m_persist;		// Persistence of firing (how long do I shoot when I can't see)
	float			m_persist2;		// Secondary persistence of firing (randomly shooting when I can't see)
	float			m_persist2burst;// How long secondary persistence burst lasts
	float			m_minRange;		// Minimum range to aim/track
	float			m_maxRange;		// Max range to aim/track
	int				m_iAmmoCount;	// ammo 

	Vector			m_barrelPos;	// Length of the freakin barrel
	float			m_spriteScale;	// Scale of any sprites we shoot
	string_t		m_iszSpriteSmoke;
	string_t		m_iszSpriteFlash;
	TANKBULLET		m_bulletType;	// Bullet type
	int				m_iBulletDamage; // 0 means use Bullet type's default damage
	
	Vector			m_sightOrigin;	// Last sight of target
	int				m_spread;		// firing spread
	string_t		m_iszMaster;	// Master entity (game_team_master or multisource)

	int				m_iSmallAmmoType;
	int				m_iMediumAmmoType;
	int				m_iLargeAmmoType;

	string_t		m_soundStartRotate;
	string_t		m_soundStopRotate;
	string_t		m_soundLoopRotate;

	string_t		m_targetEntityName;
	EHANDLE			m_hTarget;
	Vector			m_vTargetPosition;
	EntityMatrix	m_parentMatrix;

	COutputEvent	m_OnFire;
	COutputEvent	m_OnLoseTarget;
	COutputEvent	m_OnAquireTarget;
	COutputEvent	m_OnAmmoDepleted;


	CHandle<CBaseTrigger>	m_hControlVolume;
	string_t				m_iszControlVolume;
};


BEGIN_DATADESC( CFuncTank )

	DEFINE_KEYFIELD( CFuncTank, m_iszYawPose, FIELD_STRING, "gun_yaw_pose_param" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszPitchPose, FIELD_STRING, "gun_pitch_pose_param" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszPivot, FIELD_STRING, "gun_base_attach" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszMuzzle, FIELD_STRING, "gun_barrel_attach" ),
	DEFINE_KEYFIELD( CFuncTank, m_flYawCenter, FIELD_FLOAT, "gun_yaw_pose_center" ),
	DEFINE_KEYFIELD( CFuncTank, m_flPitchCenter, FIELD_FLOAT, "gun_pitch_pose_center" ),
	DEFINE_KEYFIELD( CFuncTank, m_iEffectHandling, FIELD_INTEGER, "effecthandling" ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_INTEGER, "SetDamage", InputSetDamage ),
	DEFINE_KEYFIELD( CFuncTank, m_iszManPoint, FIELD_STRING, "npc_man_point" ),
	DEFINE_KEYFIELD( CFuncTank, m_iPlayerDamage, FIELD_INTEGER, "bullet_damage_vs_player" ),
	DEFINE_KEYFIELD( CFuncTank, m_flLockTime, FIELD_FLOAT, "playerlocktimebeforefire" ),
	DEFINE_FIELD( CFuncTank, m_hOperator, FIELD_EHANDLE ),
	DEFINE_FIELD( CFuncTank, m_hStand, FIELD_EHANDLE ),
	DEFINE_FIELD( CFuncTank, m_hGunEnemy, FIELD_EHANDLE ),
	DEFINE_FIELD( CFuncTank, m_bStopFindingNPCs, FIELD_BOOLEAN ),
	DEFINE_FIELD( CFuncTank, m_bManned, FIELD_BOOLEAN ),
	DEFINE_FIELD( CFuncTank, m_flFindTime, FIELD_TIME ),
	DEFINE_FIELD( CFuncTank, m_flMountDeadline, FIELD_TIME ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VOID, "StartFindingNPCs", InputStartFindingNPCs ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VOID, "StopFindingNPCs", InputStopFindingNPCs ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VOID, "ForceNPCOff", InputForceNPCOff ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_STRING, "FindNPCToManTank", InputFindNPCToManTank ),
	DEFINE_OUTPUT( CFuncTank, m_OnGotController, "OnGotController" ),
	DEFINE_OUTPUT( CFuncTank, m_OnLostController, "OnLostController" ),
	DEFINE_OUTPUT( CFuncTank, m_OnGotPlayerController, "OnGotPlayerController" ),
	DEFINE_OUTPUT( CFuncTank, m_OnLostPlayerController, "OnLostPlayerController" ),

	DEFINE_KEYFIELD( CFuncTank, m_yawRate, FIELD_FLOAT, "yawrate" ),
	DEFINE_KEYFIELD( CFuncTank, m_yawRange, FIELD_FLOAT, "yawrange" ),
	DEFINE_KEYFIELD( CFuncTank, m_yawTolerance, FIELD_FLOAT, "yawtolerance" ),
	DEFINE_KEYFIELD( CFuncTank, m_pitchRate, FIELD_FLOAT, "pitchrate" ),
	DEFINE_KEYFIELD( CFuncTank, m_pitchRange, FIELD_FLOAT, "pitchrange" ),
	DEFINE_KEYFIELD( CFuncTank, m_pitchTolerance, FIELD_FLOAT, "pitchtolerance" ),
	DEFINE_KEYFIELD( CFuncTank, m_fireRate, FIELD_FLOAT, "firerate" ),
	DEFINE_KEYFIELD( CFuncTank, m_persist, FIELD_FLOAT, "persistence" ),
	DEFINE_KEYFIELD( CFuncTank, m_persist2, FIELD_FLOAT, "persistence2" ),
	DEFINE_KEYFIELD( CFuncTank, m_minRange, FIELD_FLOAT, "minRange" ),
	DEFINE_KEYFIELD( CFuncTank, m_maxRange, FIELD_FLOAT, "maxRange" ),
	DEFINE_KEYFIELD( CFuncTank, m_iAmmoCount, FIELD_INTEGER, "ammo_count" ),
	DEFINE_KEYFIELD( CFuncTank, m_spriteScale, FIELD_FLOAT, "spritescale" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszSpriteSmoke, FIELD_STRING, "spritesmoke" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszSpriteFlash, FIELD_STRING, "spriteflash" ),
	DEFINE_KEYFIELD( CFuncTank, m_bulletType, FIELD_INTEGER, "bullet" ),
	DEFINE_KEYFIELD( CFuncTank, m_spread, FIELD_INTEGER, "firespread" ),
	DEFINE_KEYFIELD( CFuncTank, m_iBulletDamage, FIELD_INTEGER, "bullet_damage" ),
	DEFINE_KEYFIELD( CFuncTank, m_iszMaster, FIELD_STRING, "master" ),
	DEFINE_FIELD( CFuncTank, m_iSmallAmmoType, FIELD_INTEGER ),
	DEFINE_FIELD( CFuncTank, m_iMediumAmmoType, FIELD_INTEGER ),
	DEFINE_FIELD( CFuncTank, m_iLargeAmmoType, FIELD_INTEGER ),
	DEFINE_KEYFIELD( CFuncTank, m_soundStartRotate, FIELD_SOUNDNAME, "rotatestartsound" ),
	DEFINE_KEYFIELD( CFuncTank, m_soundStopRotate, FIELD_SOUNDNAME, "rotatestopsound" ),
	DEFINE_KEYFIELD( CFuncTank, m_soundLoopRotate, FIELD_SOUNDNAME, "rotatesound" ),

	DEFINE_FIELD( CFuncTank, m_yawCenter, FIELD_FLOAT ),
	DEFINE_FIELD( CFuncTank, m_pitchCenter, FIELD_FLOAT ),
	DEFINE_FIELD( CFuncTank, m_fireLast, FIELD_TIME ),
	DEFINE_FIELD( CFuncTank, m_lastSightTime, FIELD_TIME ),
	DEFINE_FIELD( CFuncTank, m_barrelPos, FIELD_VECTOR ),
	DEFINE_FIELD( CFuncTank, m_sightOrigin, FIELD_VECTOR ),
	DEFINE_FIELD( CFuncTank, m_pController, FIELD_CLASSPTR ),
	DEFINE_FIELD( CFuncTank, m_vecControllerUsePos, FIELD_VECTOR ),
	DEFINE_FIELD( CFuncTank, m_flNextAttack, FIELD_TIME ),
	DEFINE_FIELD( CFuncTank, m_targetEntityName, FIELD_STRING ),
	DEFINE_FIELD( CFuncTank, m_hTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( CFuncTank, m_vTargetPosition, FIELD_VECTOR ),
	DEFINE_FIELD( CFuncTank, m_persist2burst, FIELD_FLOAT),
	//DEFINE_FIELD( CFuncTank, m_parentMatrix, FIELD_MATRIX ), // DON'T SAVE
	DEFINE_FIELD( CFuncTank, m_hControlVolume, FIELD_EHANDLE ),
	DEFINE_KEYFIELD( CFuncTank, m_iszControlVolume, FIELD_STRING, "control_volume" ),

	// Inputs
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VOID, "Activate", InputActivate ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VOID, "Deactivate", InputDeactivate ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_FLOAT, "SetFireRate", InputSetFireRate ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VECTOR, "SetTargetPosition", InputSetTargetPosition ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_VECTOR, "SetTargetDir", InputSetTargetDir ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_STRING, "SetTargetEntityName", InputSetTargetEntityName ),
	DEFINE_INPUTFUNC( CFuncTank, FIELD_EHANDLE, "SetTargetEntity", InputSetTargetEntity ),

	// Outputs
	DEFINE_OUTPUT(CFuncTank, m_OnFire,			"OnFire"),
	DEFINE_OUTPUT(CFuncTank, m_OnLoseTarget,	"OnLoseTarget"),
	DEFINE_OUTPUT(CFuncTank, m_OnAquireTarget,	"OnAquireTarget"),
	DEFINE_OUTPUT(CFuncTank, m_OnAmmoDepleted,	"OnAmmoDepleted"),

END_DATADESC()



//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CFuncTank::~CFuncTank( void )
{
	if ( m_soundLoopRotate != NULL_STRING && (m_spawnflags & SF_TANK_SOUNDON) )
	{
		StopSound( entindex(), CHAN_STATIC, STRING(m_soundLoopRotate) );
	}
}

//------------------------------------------------------------------------------
// Purpose:
//------------------------------------------------------------------------------
inline bool CFuncTank::CanFire( void )
{ 
	float flTimeDelay = gpGlobals->curtime - m_lastSightTime;
	// Fire when can't see enemy if time is less that persistence time
	if ( flTimeDelay <= m_persist)
	{
		return true;
	}
	// Fire when I'm in a persistence2 burst
	else if (flTimeDelay <= m_persist2burst)
	{
		return true;
	}
	// If less than persistence2, occasionally do another burst
	else if (flTimeDelay <= m_persist2)
	{
		if (random->RandomInt(0,30)==0)
		{
			m_persist2burst = flTimeDelay+0.5;
			return true;
		}
	}

	return false;
}


//------------------------------------------------------------------------------
// Purpose: Input handler for activating the tank.
//------------------------------------------------------------------------------
void CFuncTank::InputActivate( inputdata_t &inputdata )
{	
	TankActivate();
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CFuncTank::TankActivate(void)
{
	m_spawnflags	|= SF_TANK_ACTIVE; 
	SetNextThink( gpGlobals->curtime + 0.1f ); 
	m_fireLast		= 0;
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for deactivating the tank.
//-----------------------------------------------------------------------------
void CFuncTank::InputDeactivate( inputdata_t &inputdata )
{
	TankDeactivate();
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CFuncTank::TankDeactivate(void)
{
	m_spawnflags	&= ~SF_TANK_ACTIVE; 
	m_fireLast		= 0; 
	StopRotSound();
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for changing the name of the tank's target entity.
//-----------------------------------------------------------------------------
void CFuncTank::InputSetTargetEntityName( inputdata_t &inputdata )
{
	m_targetEntityName = inputdata.value.StringID();
	m_hTarget = FindTarget( m_targetEntityName, inputdata.pActivator );

	// No longer aim at target position if have one
	m_spawnflags		&= ~SF_TANK_AIM_AT_POS; 
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for setting a new target entity by ehandle.
//-----------------------------------------------------------------------------
void CFuncTank::InputSetTargetEntity( inputdata_t &inputdata )
{
	if (inputdata.value.Entity() != NULL)
	{
		m_targetEntityName = inputdata.value.Entity()->GetEntityName();
	}
	else
	{
		m_targetEntityName = NULL_STRING;
	}
	m_hTarget = inputdata.value.Entity();

	// No longer aim at target position if have one
	m_spawnflags		&= ~SF_TANK_AIM_AT_POS; 
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for setting the rate of fire in shots per second.
//-----------------------------------------------------------------------------
void CFuncTank::InputSetFireRate( inputdata_t &inputdata )
{
	m_fireRate = inputdata.value.Float();
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for setting the target as a position.
//-----------------------------------------------------------------------------
void CFuncTank::InputSetTargetPosition( inputdata_t &inputdata )
{
	m_spawnflags		|= SF_TANK_AIM_AT_POS; 
	m_hTarget			= NULL;

	inputdata.value.Vector3D(m_vTargetPosition);
}


//-----------------------------------------------------------------------------
// Purpose: Input handler for setting the target as a position.
//-----------------------------------------------------------------------------
void CFuncTank::InputSetTargetDir( inputdata_t &inputdata )
{
	m_spawnflags		|= SF_TANK_AIM_AT_POS; 
	m_hTarget			= NULL;

	Vector vecTargetDir;
	inputdata.value.Vector3D(vecTargetDir);
	m_vTargetPosition = GetAbsOrigin() + m_barrelPos.LengthSqr() * vecTargetDir;
}


//-----------------------------------------------------------------------------
// Purpose: Draw any debug text overlays
// Output : Current text offset from the top
//-----------------------------------------------------------------------------
int CFuncTank::DrawDebugTextOverlays(void) 
{
	int text_offset = BaseClass::DrawDebugTextOverlays();

	if (m_debugOverlays & OVERLAY_TEXT_BIT) 
	{
		// --------------
		// State
		// --------------
		char tempstr[255];
		if (IsActive()) 
		{
			Q_strncpy(tempstr,"State: Active",sizeof(tempstr));
		}
		else 
		{
			Q_strncpy(tempstr,"State: Inactive",sizeof(tempstr));
		}
		NDebugOverlay::EntityText(entindex(),text_offset,tempstr,0);
		text_offset++;
		
		// -------------------
		// Print Firing Speed
		// --------------------
		Q_snprintf(tempstr,sizeof(tempstr),"Fire Rate: %f",m_fireRate);

		NDebugOverlay::EntityText(entindex(),text_offset,tempstr,0);
		text_offset++;
		
		// --------------
		// Print Target
		// --------------
		if (m_hTarget!=NULL) 
		{
			Q_snprintf(tempstr,sizeof(tempstr),"Target: %s",m_hTarget->GetDebugName());
		}
		else
		{
			Q_snprintf(tempstr,sizeof(tempstr),"Target:   -  ");
		}
		NDebugOverlay::EntityText(entindex(),text_offset,tempstr,0);
		text_offset++;

		// --------------
		// Target Pos
		// --------------
		if (m_spawnflags & SF_TANK_AIM_AT_POS) 
		{
			Q_snprintf(tempstr,sizeof(tempstr),"Aim Pos: %3.0f %3.0f %3.0f",m_vTargetPosition.x,m_vTargetPosition.y,m_vTargetPosition.z);
		}
		else
		{
			Q_snprintf(tempstr,sizeof(tempstr),"Aim Pos:    -  ");
		}
		NDebugOverlay::EntityText(entindex(),text_offset,tempstr,0);
		text_offset++;

	}
	return text_offset;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pAttacker - 
//			flDamage - 
//			vecDir - 
//			ptr - 
//			bitsDamageType - 
//-----------------------------------------------------------------------------
void CFuncTank::TraceAttack( CBaseEntity *pAttacker, float flDamage, const Vector &vecDir, trace_t *ptr, int bitsDamageType)
{
	if (m_spawnflags & SF_TANK_DAMAGE_KICK)
	{
		// Deflect the func_tank
		// Only adjust yaw for now
		if (pAttacker)
		{
			Vector vFromAttacker = (pAttacker->EyePosition()-GetAbsOrigin());
			vFromAttacker.z = 0;
			VectorNormalize(vFromAttacker);

			Vector vFromAttacker2 = (ptr->endpos-GetAbsOrigin());
			vFromAttacker2.z = 0;
			VectorNormalize(vFromAttacker2);


			Vector vCrossProduct;
			CrossProduct(vFromAttacker,vFromAttacker2, vCrossProduct);
			Msg( "%f\n",vCrossProduct.z);
			QAngle angles;
			angles = GetLocalAngles();
			if (vCrossProduct.z > 0)
			{
				angles.y		+= 10;
			}
			else
			{
				angles.y		-= 10;
			}

			// Limit against range in y
			if ( angles.y > m_yawCenter + m_yawRange )
			{
				angles.y = m_yawCenter + m_yawRange;
			}
			else if ( angles.y < (m_yawCenter - m_yawRange) )
			{
				angles.y = (m_yawCenter - m_yawRange);
			}

			SetLocalAngles( angles );

			UTIL_Relink(this);
		}
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : targetName - 
//			pActivator - 
//-----------------------------------------------------------------------------
CBaseEntity *CFuncTank::FindTarget( string_t targetName, CBaseEntity *pActivator ) 
{
	return gEntList.FindEntityGenericNearest( STRING( targetName ), GetAbsOrigin(), 0, this, pActivator );
}


//-----------------------------------------------------------------------------
// Purpose: Caches entity key values until spawn is called.
// Input  : szKeyName - 
//			szValue - 
// Output : 
//-----------------------------------------------------------------------------
bool CFuncTank::KeyValue( const char *szKeyName, const char *szValue )
{
	if (FStrEq(szKeyName, "barrel"))
	{
		m_barrelPos.x = atof(szValue);
	}
	else if (FStrEq(szKeyName, "barrely"))
	{
		m_barrelPos.y = atof(szValue);
	}
	else if (FStrEq(szKeyName, "barrelz"))
	{
		m_barrelPos.z = atof(szValue);
	}
	else
		return BaseClass::KeyValue( szKeyName, szValue );

	return true;
}


static Vector gTankSpread[] =
{
	Vector( 0, 0, 0 ),		// perfect
	Vector( 0.025, 0.025, 0.025 ),	// small cone
	Vector( 0.05, 0.05, 0.05 ),  // medium cone
	Vector( 0.1, 0.1, 0.1 ),	// large cone
	Vector( 0.25, 0.25, 0.25 ),	// extra-large cone
};
#define MAX_FIRING_SPREADS ARRAYSIZE(gTankSpread)


void CFuncTank::Spawn( void )
{
	Precache();

	m_iSmallAmmoType	= GetAmmoDef()->Index("SmallRound");
	m_iMediumAmmoType	= GetAmmoDef()->Index("MediumRound");
	m_iLargeAmmoType	= GetAmmoDef()->Index("LargeRound");

	SetMoveType( MOVETYPE_PUSH );  // so it doesn't get pushed by anything
	SetSolid( SOLID_VPHYSICS );
	if ( HasSpawnFlags( SF_TANK_NOTSOLID ) )
		AddSolidFlags( FSOLID_NOT_SOLID );
	SetModel( STRING( GetModelName() ) );

	m_hControlVolume	= NULL;
	m_yawCenter			= GetLocalAngles().y;
	m_pitchCenter		= GetLocalAngles().x;
	m_vTargetPosition	= vec3_origin;

	if ( IsActive() )
	{
		SetNextThink( gpGlobals->curtime + 1.0f );
	}

	UpdateMatrix();

	m_sightOrigin = WorldBarrelPosition(); // Point at the end of the barrel

	if ( m_spread > MAX_FIRING_SPREADS )
	{
		m_spread = 0;
	}

	// No longer aim at target position if have one
	m_spawnflags		&= ~SF_TANK_AIM_AT_POS; 

	if (m_spawnflags & SF_TANK_DAMAGE_KICK)
	{
		m_takedamage = DAMAGE_YES;
	}

	// UNDONE: Do this?
	//m_targetEntityName = m_target;
	CreateVPhysics();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CFuncTank::Activate( void )
{
	BaseClass::Activate();
	ConfigureMount( false );
	if ( HasSpawnFlags(SF_TANK_NPC_CONTROLLABLE) )
		SetNextThink( gpGlobals->curtime + 0.2f );
}

// Older saves contain the brush and its parent but omit the retail pose
// keys and controller outputs. Recover only those keys, never replay OnFire.
void CFuncTank::RestoreMountKeys( bool speedOnly )
{
	if ( !GetParent() || !GetModelName() || STRING( GetModelName() )[0] != '*' )
		return;

	const char *data = engine->GetMapEntitiesString();
	char token[MAPKEY_MAXLENGTH], key[MAPKEY_MAXLENGTH], value[MAPKEY_MAXLENGTH];
	while ( data && (data = engine->COM_ParseFile( const_cast<char *>(data), token )) && token[0] == '{' )
	{
		CEntityMapData block( const_cast<char *>(data) );
		char model[MAPKEY_MAXLENGTH] = "";
		block.ExtractValue( "model", model );
		bool match = !Q_stricmp( model, STRING( GetModelName() ) );
		for ( bool ok = block.GetFirstKey( key, value ); ok; ok = block.GetNextKey( key, value ) )
		{
			if ( match && speedOnly )
			{
				if ( !Q_stricmp( key, "rocketspeed" ) )
					KeyValue( key, value );
			}
			else if ( match && ( !Q_strnicmp( key, "gun_", 4 ) || !Q_stricmp( key, "effecthandling" ) ||
				!Q_stricmp( key, "OnGotPlayerController" ) || !Q_stricmp( key, "OnLostPlayerController" ) ) )
				KeyValue( key, value );
		}
		if ( match )
			return;
		data = block.CurrentBufferPosition();
		if ( !data || !(data = engine->COM_ParseFile( const_cast<char *>(data), token )) || token[0] != '}' )
			break;
	}
}

void CFuncTank::OnRestore()
{
	BaseClass::OnRestore();
	bool legacy = m_iszYawPose == NULL_STRING && m_iszPitchPose == NULL_STRING;
	if ( legacy )
		RestoreMountKeys();
	ConfigureMount( !legacy );
	if ( HasSpawnFlags(SF_TANK_NPC_CONTROLLABLE) )
		SetNextThink( gpGlobals->curtime + 0.2f );
	if ( legacy && m_bUsePose )
	{
		if ( m_pController )
			m_OnGotPlayerController.FireOutput( this, this );
		else
			m_OnLostPlayerController.FireOutput( this, this );
	}
}

void CFuncTank::ConfigureMount( bool restoring )
{
	CBaseAnimating *model = GetParent() ? GetParent()->GetBaseAnimating() : NULL;
	if ( !model || !m_iszYawPose || !m_iszPitchPose )
		return;
	// Scripted mounts may animate the gun in a sequence instead of exposing
	// pose parameters. Their pivot and muzzle attachments still apply.

	if ( m_iEffectHandling == TANK_EFFECT_AR2 )
		enginesound->PrecacheSound( s_MountSound );
	// Client-side looping props do not transmit the animation clock needed
	// to interpolate networked poses. Drive this parent from the server.
	model->UseServerSideAnimation();
	m_bUsePose = true;
	m_iPivot = !m_iszPivot ? 0 : model->LookupAttachment( STRING( m_iszPivot ) );
	m_iMuzzle = !m_iszMuzzle ? 0 : model->LookupAttachment( STRING( m_iszMuzzle ) );
	// Older saves may contain an unmounted brush offset from the pivot.
	if ( m_iPivot > 0 && GetLocalOrigin() != vec3_origin )
		restoring = false;
	if ( m_iPivot > 0 && !restoring )
	{
		SetParent( model, m_iPivot );
		SetLocalOrigin( vec3_origin );
	}
	m_yawCenter = m_flYawCenter;
	m_pitchCenter = m_flPitchCenter;
	if ( !restoring )
	{
		// Measure the animated offset in the pivot frame at the neutral pose.
		SetLocalAngles( vec3_angle );
		UpdateMountPose();
		Vector muzzle;
		QAngle angles;
		if ( m_iMuzzle > 0 && model->GetAttachment( m_iMuzzle, muzzle, angles ) )
			VectorITransform( muzzle, EntityToWorldTransform(), m_barrelPos );
		SetLocalAngles( QAngle( m_pitchCenter, m_yawCenter, 0 ) );
	}

	m_fEffects |= EF_NODRAW;
	VPhysicsDestroyObject();
	SetMoveType( MOVETYPE_NOCLIP );
	SetSolid( SOLID_NONE );
	UpdateMatrix();
	UpdateMountPose();
}

void CFuncTank::UpdateMountPose()
{
	CBaseAnimating *model = GetParent() ? GetParent()->GetBaseAnimating() : NULL;
	if ( !model )
		return;
	model->SetPoseParameter( STRING( m_iszYawPose ), GetLocalAngles().y );
	model->SetPoseParameter( STRING( m_iszPitchPose ), GetLocalAngles().x );
	model->StudioFrameAdvance();
	model->InvalidateBoneCache();
	model->NetworkStateChanged();
}

void CFuncTank::PhysicsSimulate()
{
	BaseClass::PhysicsSimulate();
	if ( m_bUsePose )
		UpdateMountPose();
}

bool CFuncTank::CreateVPhysics()
{
	if ( m_bUsePose || GetSolid() == SOLID_NONE )
		return true;
	VPhysicsInitShadow( false, false );
	return true;
}


void CFuncTank::Precache( void )
{
	if ( m_iszSpriteSmoke != NULL_STRING )
		engine->PrecacheModel( STRING(m_iszSpriteSmoke) );
	if ( m_iszSpriteFlash != NULL_STRING )
		engine->PrecacheModel( STRING(m_iszSpriteFlash) );

	if ( m_soundStartRotate != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_soundStartRotate) );
	if ( m_soundStopRotate != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_soundStopRotate) );
	if ( m_soundLoopRotate != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_soundLoopRotate) );
}



//==================================================================================
// TANK CONTROLLING
bool CFuncTank::OnControls( CBaseEntity *pTest )
{
	if ( !(m_spawnflags & SF_TANK_CANCONTROL) )
		return FALSE;

	Vector offset = pTest->GetLocalOrigin() - GetLocalOrigin();

	if ( (m_vecControllerUsePos - pTest->GetLocalOrigin()).Length() < 30 )
		return TRUE;

	return FALSE;
}

bool CFuncTank::StartControl( CBasePlayer *pController )
{
	if ( m_pController != NULL || m_bManned )
		return FALSE;
	if ( m_hOperator ) ReleaseNPC();

	// Team only or disabled?
	if ( m_iszMaster != NULL_STRING )
	{
		if ( !UTIL_IsMasterTriggered( m_iszMaster, pController ) )
			return FALSE;
	}

	// Holster player's weapon
	m_pController = pController;
	if ( m_pController->GetActiveWeapon() )
	{
		m_pController->GetActiveWeapon()->Holster();
	}

	m_pController->m_Local.m_iHideHUD |= HIDEHUD_WEAPONS;
	m_vecControllerUsePos = m_pController->GetLocalOrigin();
	m_OnGotPlayerController.FireOutput( this, this );
	
	SetNextThink( gpGlobals->curtime + 0.1f );
	
	return TRUE;
}

void CFuncTank::StopControl()
{
	// TODO: bring back the controllers current weapon
	if ( !m_pController )
		return;

	if ( m_pController->GetActiveWeapon() )
		m_pController->GetActiveWeapon()->Deploy();

	m_pController->m_Local.m_iHideHUD &= ~HIDEHUD_WEAPONS;

	SetNextThink( TICK_NEVER_THINK );
	m_pController = NULL;
	m_OnLostPlayerController.FireOutput( this, this );

	if ( IsActive() || HasSpawnFlags(SF_TANK_NPC_CONTROLLABLE) )
	{
		SetNextThink( gpGlobals->curtime + 1.0f );
	}
}

// Called each frame by the player's ItemPostFrame
void CFuncTank::ControllerPostFrame( void )
{
	Assert(m_pController != NULL);

	if ( gpGlobals->curtime < m_flNextAttack )
		return;

	Vector forward;
	AngleVectors( GetAbsAngles(), &forward );
	if ( m_pController->m_nButtons & IN_ATTACK )
	{
		m_fireLast = gpGlobals->curtime - (1/m_fireRate) - 0.01;  // to make sure the gun doesn't fire too many bullets

		int bulletCount = (gpGlobals->curtime - m_fireLast) * m_fireRate;

		if( HasSpawnFlags( SF_TANK_AIM_ASSISTANCE ) )
		{
			// Trace out a hull and if it hits something, adjust the shot to hit that thing.
			trace_t tr;
			Vector start = WorldBarrelPosition();
			Vector dir = forward;

			UTIL_TraceHull( start, start + forward * 8192, -Vector(8,8,8), Vector(8,8,8), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );

			if ( tr.m_pEnt && tr.m_pEnt->m_takedamage != DAMAGE_NO )
			{
				forward = tr.m_pEnt->WorldSpaceCenter() - start;
				VectorNormalize( forward );
			}
		}

		Fire( bulletCount, WorldBarrelPosition(), forward, m_pController );
		
		// HACKHACK -- make some noise (that the AI can hear)
		CSoundEnt::InsertSound( SOUND_COMBAT, WorldSpaceCenter(), FUNCTANK_FIREVOLUME, 0.2 );

		if( m_iAmmoCount > -1 )
		{
			if( !(m_iAmmoCount % 10) )
			{
				Msg("Ammo Remaining: %d\n", m_iAmmoCount );
			}

			if( --m_iAmmoCount == 0 )
			{
				// Kick the player off the gun, and make myself not usable.
				m_spawnflags &= ~SF_TANK_CANCONTROL;
				StopControl();
				return;				
			}
		}

		m_flNextAttack = gpGlobals->curtime + (1/m_fireRate);
	}
}


void CFuncTank::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if ( m_spawnflags & SF_TANK_CANCONTROL )
	{  
		// player controlled turret
		CBasePlayer *pPlayer = ToBasePlayer( pActivator );
		if ( !pPlayer )
			return;

		if ( value == 2 && useType == USE_SET )
		{
			if ( m_pController == pPlayer )
				ControllerPostFrame();
		}
		else if ( !m_pController && useType != USE_OFF )
		{
			// The player must be within the func_tank controls
			if ( !m_hControlVolume )
			{
				// Find our control volume
				if ( m_iszControlVolume != NULL_STRING )
				{
					m_hControlVolume = dynamic_cast<CBaseTrigger*>( gEntList.FindEntityByName( NULL, m_iszControlVolume, NULL ) );
				}

				if (( !m_hControlVolume ) && (m_spawnflags & SF_TANK_CANCONTROL))
				{
					Msg( "ERROR: Couldn't find control volume for player-controllable func_tank %s.\n", STRING(GetEntityName()) );
					return;
				}
			}

			if ( !m_hControlVolume->IsTouching( pPlayer ) )
				return;

			if ( StartControl( pPlayer ) )
				pPlayer->SetUseEntity( this );
		}
		else
		{
			StopControl();
		}
	}
	else
	{
		if ( !ShouldToggle( useType, IsActive() ) )
			return;

		if ( IsActive() )
		{
			TankDeactivate();
		}
		else
		{
			TankActivate();
		}
	}
}


bool CFuncTank::InRange( float range )
{
	if ( range < m_minRange )
		return FALSE;
	if ( m_maxRange > 0 && range > m_maxRange )
		return FALSE;

	return TRUE;
}


void CFuncTank::InputStartFindingNPCs( inputdata_t &data )
{
	m_bStopFindingNPCs = false;
	m_flFindTime = gpGlobals->curtime;
	SetNextThink( gpGlobals->curtime );
}

void CFuncTank::InputFindNPCToManTank( inputdata_t &data )
{
	CBaseEntity *npc = gEntList.FindEntityByName( NULL, data.value.String(), data.pActivator );
	if ( npc && !m_pController && !m_hOperator )
	{
		FindOperator( npc );
		SetNextThink( gpGlobals->curtime );
	}
}

bool CFuncTank::CanAimAt( CBaseEntity *target )
{
	if ( !target || !target->IsAlive() || (target->GetFlags() & FL_NOTARGET) ) return false;
	Vector pos = target->WorldSpaceCenter();
	if ( !InRange( (pos - WorldBarrelPosition()).Length() ) ) return false;
	QAngle aim = AimBarrelAt( m_parentMatrix.WorldToLocal( pos ) );
	return fabs( UTIL_AngleDistance( aim.y, m_yawCenter ) ) <= m_yawRange + m_yawTolerance &&
		fabs( UTIL_AngleDistance( aim.x, m_pitchCenter ) ) <= m_pitchRange + m_pitchTolerance;
}

void CFuncTank::FindOperator( CBaseEntity *specified )
{
	m_flFindTime = gpGlobals->curtime + 2;
	if ( !m_hStand ) m_hStand = gEntList.FindEntityByName( NULL, m_iszManPoint, this );
	if ( !m_hStand ) return;
	const Vector stand = m_hStand->GetAbsOrigin();
	CAI_BaseNPC *best = NULL;
	float nearest = 1200 * 1200;
	CBaseEntity *ent = NULL;
	while ( (ent = gEntList.FindEntityInSphere( ent, stand, 1200 )) != NULL )
	{
		if ( specified && ent != specified ) continue;
		CAI_BaseNPC *npc = ent->MyNPCPointer();
		if ( !npc || !npc->IsAlive() || (npc->GetFlags() & FL_FLY) || npc->IsInAScript() || npc->GetState() == NPC_STATE_SCRIPT ||
			(!FClassnameIs( npc, "npc_combine_s" ) && !FClassnameIs( npc, "npc_citizen" ) &&
			 !FClassnameIs( npc, "npc_metropolice" )) ||
			npc->IsCurSchedule(SCHED_MOVE_TO_TANK) || npc->IsCurSchedule(SCHED_OPERATE_TANK) ) continue;
		float dist = (npc->GetAbsOrigin() - stand).LengthSqr();
		if ( dist >= nearest ) continue;
		CBaseEntity *enemy = npc->GetEnemy();
		if ( enemy && ( !CanAimAt(enemy) || (enemy->GetAbsOrigin() - stand).LengthSqr() < 180*180 ||
			(enemy->GetAbsOrigin() - npc->GetAbsOrigin()).LengthSqr() < 180*180 ) ) continue;
		if ( enemy && !npc->FVisible( stand + npc->GetViewOffset() ) ) continue;

		// Check the operator's hull at the mount, including other NPCs already there.
		trace_t tr;
		UTIL_TraceEntity( npc, stand, stand, MASK_NPCSOLID, this, npc->GetCollisionGroup(), &tr );
		if ( tr.startsolid || tr.fraction < 1.0f ) continue;

		// Respect hint-group restrictions and closed routes before interrupting
		// an autonomous candidate. Use the same tolerance as SCHED_MOVE_TO_TANK.
		if ( !specified && dist > 32*32 &&
			 !npc->GetPathfinder()->CanReachOnGround( stand, m_hStand, 16.0f ) )
			continue;

		best = npc;
		nearest = dist;
	}
	if ( !best ) return;
	DevMsg( 2, "Gun %s operator %s at %.0f\n", GetDebugName(), best->GetDebugName(), sqrt(nearest) );
	m_hOperator = best;
	m_flMountDeadline = gpGlobals->curtime + 10;
	if ( nearest > 32*32 )
	{
		best->SetTarget( m_hStand );
		best->SetSchedule( SCHED_MOVE_TO_TANK );
	}
}

void CFuncTank::ReleaseNPC()
{
	CAI_BaseNPC *npc = m_hOperator ? m_hOperator->MyNPCPointer() : NULL;
	if ( npc && npc->IsAlive() )
	{
		if ( m_hStand && npc->GetTarget() == m_hStand.Get() ) npc->SetTarget( NULL );
		if ( npc->IsCurSchedule(SCHED_OPERATE_TANK) || npc->IsCurSchedule(SCHED_MOVE_TO_TANK) )
			npc->ClearSchedule();
		if ( m_bManned && npc->GetActiveWeapon() ) npc->GetActiveWeapon()->SetWeaponVisible( true );
	}
	m_hOperator = NULL;
	m_hGunEnemy = NULL;
	m_fireLast = 0;
	m_flFindTime = gpGlobals->curtime + 2;
	bool wasManned = m_bManned;
	m_bManned = false;
	if ( wasManned && !IsMarkedForDeletion() ) m_OnLostController.FireOutput( this, this );
}

// A scripted enemy assignment can name the mounted gun instead of its operator.
CAI_BaseNPC *GetMountedTankOperator( CBaseEntity *pEntity )
{
	CFuncTank *pTank = dynamic_cast<CFuncTank *>( pEntity );
	if ( !pTank || !pTank->m_bManned || !pTank->m_hOperator )
		return NULL;

	return pTank->m_hOperator->MyNPCPointer();
}

void CFuncTank::UpdateOperator()
{
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( !m_hOperator && !m_bManned && !m_bStopFindingNPCs && !HasSpawnFlags(SF_TANK_NPC_SET_CONTROLLER)
		&& gpGlobals->curtime > 5 && gpGlobals->curtime >= m_flFindTime )
		FindOperator( NULL );
	if ( !m_hOperator && !m_bManned ) return;
	CAI_BaseNPC *npc = m_hOperator ? m_hOperator->MyNPCPointer() : NULL;
	if ( !npc || !npc->IsAlive() || !m_hStand || npc->GetState() == NPC_STATE_SCRIPT )
	{
		ReleaseNPC();
		return;
	}
	float dist = (npc->GetAbsOrigin() - m_hStand->GetAbsOrigin()).LengthSqr();
	if ( !m_bManned )
	{
		if ( dist > 32*32 )
		{
			if ( gpGlobals->curtime > m_flMountDeadline || !npc->IsCurSchedule(SCHED_MOVE_TO_TANK) ) ReleaseNPC();
			return;
		}
		npc->SetSchedule( SCHED_OPERATE_TANK );
		if ( npc->GetActiveWeapon() ) npc->GetActiveWeapon()->SetWeaponVisible( false );
		m_bManned = true;
		m_OnGotController.FireOutput( this, this );
	}
	if ( dist > 48*48 || !npc->IsCurSchedule(SCHED_OPERATE_TANK) )
	{
		ReleaseNPC();
		return;
	}
	CBaseEntity *enemy = npc->GetEnemy();
	if ( enemy && enemy->IsAlive() && (enemy->GetAbsOrigin() - npc->GetAbsOrigin()).LengthSqr() < 180*180 )
	{
		ReleaseNPC();
		return;
	}
	if ( !CanAimAt(enemy) ) enemy = NULL;
	if ( !enemy )
	{
		CBasePlayer *player = UTIL_PlayerByIndex(1);
		if ( player && npc->IRelationType(player) == D_HT && CanAimAt(player) && npc->FVisible(player) )
			enemy = player;
	}
	if ( m_hGunEnemy.Get() != enemy )
	{
		m_hGunEnemy = enemy;
		m_flNextAttack = gpGlobals->curtime + (enemy && enemy->IsPlayer() ? m_flLockTime : 0.1f);
		m_fireLast = 0;
	}
	// The shared schedule starts idle so models without a mounted pose can
	// still operate the gun. Resolve the private activity on the actual model.
	if ( npc->GetIdealActivity() == ACT_IDLE )
	{
		int mounted = npc->LookupActivity( "ACT_IDLE_MANNEDGUN" );
		if ( mounted > 0 )
		{
			npc->SetIdealActivity( (Activity)mounted );
			DevMsg( 2, "Gun %s: %s using ACT_IDLE_MANNEDGUN\n", GetDebugName(), npc->GetDebugName() );
		}
	}
	npc->GetMotor()->SetIdealYawAndUpdate( GetAbsAngles().y );
}

void CFuncTank::Think( void )
{
	// refresh the matrix
	UpdateMatrix();

	SetLocalAngularVelocity( vec3_angle );
	if ( !m_pController && HasSpawnFlags(SF_TANK_NPC_CONTROLLABLE) ) UpdateOperator();
	if ( m_pController || !HasSpawnFlags(SF_TANK_NPC_CONTROLLABLE) || (m_bManned && m_hGunEnemy) )
		TrackTarget();

	if ( fabs(GetLocalAngularVelocity().x) > 1 || fabs(GetLocalAngularVelocity().y) > 1 )
		StartRotSound();
	else
		StopRotSound();
}


//-----------------------------------------------------------------------------
// Purpose: Aim the offset barrel at a position in parent space
// Input  : parentTarget - the position of the target in parent space
// Output : Vector - angles in local space
//-----------------------------------------------------------------------------
QAngle CFuncTank::AimBarrelAt( const Vector &parentTarget )
{
	Vector target = parentTarget - GetLocalOrigin();
	float quadTarget = target.LengthSqr();
	float quadTargetXY = target.x*target.x + target.y*target.y;

	// Target is too close!  Can't aim at it
	if ( quadTarget <= m_barrelPos.LengthSqr() )
	{
		return GetLocalAngles();
	}
	else
	{
		// We're trying to aim the offset barrel at an arbitrary point.
		// To calculate this, I think of the target as being on a sphere with 
		// it's center at the origin of the gun.
		// The rotation we need is the opposite of the rotation that moves the target 
		// along the surface of that sphere to intersect with the gun's shooting direction
		// To calculate that rotation, we simply calculate the intersection of the ray 
		// coming out of the barrel with the target sphere (that's the new target position)
		// and use atan2() to get angles

		// angles from target pos to center
		float targetToCenterYaw = atan2( target.y, target.x );
		float centerToGunYaw = atan2( m_barrelPos.y, sqrt( quadTarget - (m_barrelPos.y*m_barrelPos.y) ) );

		float targetToCenterPitch = atan2( target.z, sqrt( quadTargetXY ) );
		float centerToGunPitch = atan2( -m_barrelPos.z, sqrt( quadTarget - (m_barrelPos.z*m_barrelPos.z) ) );
		return QAngle( -RAD2DEG(targetToCenterPitch+centerToGunPitch), RAD2DEG( targetToCenterYaw + centerToGunYaw ), 0 );
	}
}


void CFuncTank::TrackTarget( void )
{
	trace_t tr;
	bool updateTime = FALSE, lineOfSight;
	QAngle angles;
	Vector barrelEnd;
	CBaseEntity *pTarget = NULL;

	barrelEnd.Init();

	// Get a position to aim for
	if (m_pController)
	{
		angles = m_pController->EyeAngles();
		if ( m_bUsePose )
		{
			// Project the crosshair into the animated mount's local frame.
			Vector dir;
			AngleVectors( angles, &dir );
			Vector eye = m_pController->EyePosition();
			UTIL_TraceLine( eye + dir * 24, eye + dir * 8192, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			angles = AimBarrelAt( m_parentMatrix.WorldToLocal( tr.endpos ) );
		}
		SetNextThink( gpGlobals->curtime + 0.05f );
	}
	else
	{
		if ( m_bManned || IsActive() )
		{
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
		else
		{
			return;
		}

		// -----------------------------------
		//  Get world target position
		// -----------------------------------
		barrelEnd = WorldBarrelPosition();
		Vector worldTargetPosition;
		if ( !m_bManned && (m_spawnflags & SF_TANK_AIM_AT_POS) )
		{
			worldTargetPosition = m_vTargetPosition;
		}
		else
		{
			CBaseEntity *pEntity = m_bManned ? m_hGunEnemy.Get() : m_hTarget.Get();
			if ( !pEntity || ( pEntity->GetFlags() & FL_NOTARGET ) )
			{
				m_hTarget = FindTarget( m_targetEntityName, NULL );
				
#if 0
				// Uh... why wait 2 seconds? This makes the AI unresponsive! (sjb)
				if ( IsActive() )
				{
					SetNextThink( gpGlobals->curtime + 2 );	// Wait 2 secs
				}
#endif //0

				if (m_fireLast !=0)
				{
					m_OnLoseTarget.FireOutput(this, this);
					m_fireLast = 0;
				}
				return;
			}
			pTarget = pEntity;

			// Calculate angle needed to aim at target
			worldTargetPosition = pEntity->EyePosition();
		}

		float range = (worldTargetPosition - barrelEnd).Length();
		
		if ( !InRange( range ) )
			return;

		UTIL_TraceLine( barrelEnd, worldTargetPosition, MASK_OPAQUE, this, COLLISION_GROUP_NONE, &tr );

		if ( !m_bManned && (m_spawnflags & SF_TANK_AIM_AT_POS) )
		{
			updateTime		= TRUE;
			m_sightOrigin	= m_vTargetPosition;
		}
		else
		{
			lineOfSight = FALSE;
			// No line of sight, don't track
			if ( tr.fraction == 1.0 || tr.m_pEnt == pTarget )
			{
				lineOfSight = TRUE;

				CBaseEntity *pInstance = pTarget;
				if ( InRange( range ) && pInstance && pInstance->IsAlive() )
				{
					updateTime = TRUE;

					// Sight position is BodyTarget with no noise (so gun doesn't bob up and down)
					m_sightOrigin = pInstance->BodyTarget( GetAbsOrigin(), false );
				}
			}
		}

		// Convert targetPosition to parent
		angles = AimBarrelAt( m_parentMatrix.WorldToLocal( m_sightOrigin ) );
	}

	// Force the angles to be relative to the center position
	float offsetY = UTIL_AngleDistance( angles.y, m_yawCenter );
	float offsetX = UTIL_AngleDistance( angles.x, m_pitchCenter );
	angles.y = m_yawCenter + offsetY;
	angles.x = m_pitchCenter + offsetX;

	// Limit against range in y

	if ( ( fabs( offsetY ) > m_yawRange + m_yawTolerance ) ||
		( fabs( offsetX ) > m_pitchRange + m_pitchTolerance ) )
	{
		// Don't update if you saw the player, but out of range
		updateTime = false;

		if ( angles.y > m_yawCenter + m_yawRange )
		{
			angles.y = m_yawCenter + m_yawRange;
		}
		else if ( angles.y < (m_yawCenter - m_yawRange) )
		{
			angles.y = (m_yawCenter - m_yawRange);
		}
	}

	if ( updateTime )
	{
		if( gpGlobals->curtime - m_lastSightTime >= 1.0 && gpGlobals->curtime > m_flNextAttack )
		{
			// Enemy was hidden for a while, and I COULD fire right now. Instead, tack a delay on.
			m_flNextAttack = gpGlobals->curtime + 0.5;
		}

		m_lastSightTime = gpGlobals->curtime;
		m_persist2burst = 0;
	}

	// Move toward target at rate or less
	float distY = UTIL_AngleDistance( angles.y, GetLocalAngles().y );

	QAngle vecAngVel = GetLocalAngularVelocity();
	vecAngVel.y = distY * 10;
	vecAngVel.y = clamp( vecAngVel.y, -m_yawRate, m_yawRate );

	// Limit against range in x
	angles.x = clamp( angles.x, m_pitchCenter - m_pitchRange, m_pitchCenter + m_pitchRange );

	// Move toward target at rate or less
	float distX = UTIL_AngleDistance( angles.x, GetLocalAngles().x );
	vecAngVel.x = distX  * 10;
	vecAngVel.x = clamp( vecAngVel.x, -m_pitchRate, m_pitchRate );
	SetLocalAngularVelocity( vecAngVel );

	SetMoveDoneTime( 0.1 );
	if ( m_pController )
		return;

	if ( m_bManned && (!updateTime || gpGlobals->curtime < m_flNextAttack) )
	{
		m_fireLast = 0;
		return;
	}
	if ( CanFire() && ( (fabs(distX) <= m_pitchTolerance) && (fabs(distY) <= m_yawTolerance) || (m_spawnflags & SF_TANK_LINEOFSIGHT) ) )
	{
		bool fire = FALSE;
		Vector forward;
		AngleVectors( GetLocalAngles(), &forward );
		forward = m_parentMatrix.ApplyRotation( forward );


		if ( m_spawnflags & SF_TANK_LINEOFSIGHT )
		{
			// Check the shot path to the target, including non-solid scripted NPCs.
			const Vector aim = pTarget ? pTarget->WorldSpaceCenter() : m_sightOrigin;
			UTIL_TraceLine( barrelEnd, aim, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction == 1.0f || ( pTarget && tr.m_pEnt == pTarget ) )
				fire = TRUE;
		}
		else
			fire = TRUE;

		if ( fire )
		{
			if (m_fireLast == 0)
			{
				m_OnAquireTarget.FireOutput(this, this);
			}
			FiringSequence( barrelEnd, forward, m_bManned ? m_hOperator.Get() : this );
		}
		else 
		{
			if (m_fireLast !=0)
			{
				m_OnLoseTarget.FireOutput(this, this);
			}
			m_fireLast = 0;
		}
	}
	else 
	{
		if (m_fireLast !=0)
		{
			m_OnLoseTarget.FireOutput(this, this);
		}
		m_fireLast = 0;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Start of firing sequence.  By default, just fire now.
// Input  : &barrelEnd - 
//			&forward - 
//			*pAttacker - 
//-----------------------------------------------------------------------------
void CFuncTank::FiringSequence( const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	if ( m_fireLast != 0 )
	{
		int bulletCount = (gpGlobals->curtime - m_fireLast) * m_fireRate;
		
		if ( bulletCount > 0 )
		{
			Fire( bulletCount, barrelEnd, forward, pAttacker );
			m_fireLast = gpGlobals->curtime;
		}
	}
	else
	{
		m_fireLast = gpGlobals->curtime;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Fire targets and spawn sprites.
// Input  : bulletCount - 
//			barrelEnd - 
//			forward - 
//			pAttacker - 
//-----------------------------------------------------------------------------
void CFuncTank::MakeTracer( const Vector &start, const trace_t &tr, int type )
{
	if ( m_iEffectHandling != TANK_EFFECT_AR2 || !GetParent() || m_iMuzzle <= 0 )
	{
		BaseClass::MakeTracer( start, tr, type );
		return;
	}

	UTIL_Tracer( start, tr.endpos, GetParent()->entindex(), m_iMuzzle, 0, false, "AR2Tracer" );
}

void CFuncTank::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	if ( bulletCount > 0 && m_iEffectHandling == TANK_EFFECT_AR2 && GetParent() && m_iMuzzle > 0 )
	{
		CEffectData data;
		data.m_vOrigin = barrelEnd;
		data.m_nEntIndex = GetParent()->entindex();
		// This protocol has no dedicated attachment field.
		data.m_nHitBox = m_iMuzzle;
		DispatchEffect( "CombineMuzzleFlash", data );

		CPASAttenuationFilter filter( GetParent(), SNDLVL_GUNFIRE );
		EmitSound( filter, GetParent()->entindex(), CHAN_WEAPON, s_MountSound,
			0.7f, SNDLVL_GUNFIRE, 0, random->RandomInt( 95, 105 ), &barrelEnd );
	}

	if ( m_iszSpriteSmoke != NULL_STRING )
	{
		CSprite *pSprite = CSprite::SpriteCreate( STRING(m_iszSpriteSmoke), barrelEnd, TRUE );
		pSprite->AnimateAndDie( random->RandomFloat( 15.0, 20.0 ) );
		pSprite->SetTransparency( kRenderTransAlpha, m_clrRender->r, m_clrRender->g, m_clrRender->b, 255, kRenderFxNone );

		Vector vecVelocity( 0, 0, random->RandomFloat(40, 80) ); 
		pSprite->SetAbsVelocity( vecVelocity );
		pSprite->SetScale( m_spriteScale );
	}
	if ( m_iszSpriteFlash != NULL_STRING )
	{
		CSprite *pSprite = CSprite::SpriteCreate( STRING(m_iszSpriteFlash), barrelEnd, TRUE );
		pSprite->AnimateAndDie( 5 );
		pSprite->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNoDissipation );
		pSprite->SetScale( m_spriteScale );
	}

	m_OnFire.FireOutput(this, this);
}


void CFuncTank::TankTrace( const Vector &vecStart, const Vector &vecForward, const Vector &vecSpread, trace_t &tr )
{
	Vector forward, right, up;

	AngleVectors( GetAbsAngles(), &forward, &right, &up );
	// get circular gaussian spread
	float x, y, z;
	do {
		x = random->RandomFloat(-0.5,0.5) + random->RandomFloat(-0.5,0.5);
		y = random->RandomFloat(-0.5,0.5) + random->RandomFloat(-0.5,0.5);
		z = x*x+y*y;
	} while (z > 1);
	Vector vecDir = vecForward +
		x * vecSpread.x * right +
		y * vecSpread.y * up;
	Vector vecEnd;
	
	vecEnd = vecStart + vecDir * MAX_TRACE_LENGTH;
	UTIL_TraceLine( vecStart, vecEnd, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
}

	
void CFuncTank::StartRotSound( void )
{
	if ( m_spawnflags & SF_TANK_SOUNDON )
		return;
	m_spawnflags |= SF_TANK_SOUNDON;
	
	if ( m_soundLoopRotate != NULL_STRING )
	{
		CPASAttenuationFilter filter( this );
		filter.MakeReliable();
		EmitSound( filter, entindex(), CHAN_STATIC, (char*)STRING(m_soundLoopRotate), 0.85, ATTN_NORM );
	}
	
	if ( m_soundStartRotate != NULL_STRING )
	{
		CPASAttenuationFilter filter( this );
		EmitSound( filter, entindex(), CHAN_BODY, (char*)STRING(m_soundStartRotate), 1.0, ATTN_NORM);
	}
}


void CFuncTank::StopRotSound( void )
{
	if ( m_spawnflags & SF_TANK_SOUNDON )
	{
		if ( m_soundLoopRotate != NULL_STRING )
		{
			StopSound( entindex(), CHAN_STATIC, (char*)STRING(m_soundLoopRotate) );
		}
		if ( m_soundStopRotate != NULL_STRING )
		{
			CPASAttenuationFilter filter( this );
			EmitSound( filter, entindex(), CHAN_BODY, (char*)STRING(m_soundStopRotate), 1.0, ATTN_NORM);
		}
	}
	m_spawnflags &= ~SF_TANK_SOUNDON;
}

// #############################################################################
//   CFuncTankAirboatGun
// #############################################################################
class CFuncTankAirboatGun : public CFuncTank
{
public:
	DECLARE_CLASS( CFuncTankAirboatGun, CFuncTank );
	DECLARE_DATADESC();

	void Precache( void );
	virtual void Spawn();
	virtual void Activate();
	virtual void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
	virtual void ControllerPostFrame();
	virtual void StopControl();
	virtual void UpdateOnRemove();
	virtual void MakeTracer( const Vector &start, const trace_t &tr, int type );
	virtual Vector WorldBarrelPosition( void );
	virtual void DoCustomImpactEffect( const trace_t &tr );

private:
	void CreateSounds();
	void DestroySounds();
	void DoMuzzleFlash();
	void StartFiring();
	void StopFiring();

	CSoundPatch *m_pGunFiringSound;
	float		m_flNextHeavyShotTime;
	bool		m_bIsFiring;

	string_t	m_iszAirboatGunModel;
	CHandle<CBaseAnimating> m_hAirboatGunModel;
	int			m_nGunBarrelAttachment;
	float		m_flLastImpactEffectTime;
};

BEGIN_DATADESC( CFuncTankAirboatGun )

	DEFINE_SOUNDPATCH( CFuncTankAirboatGun, m_pGunFiringSound ),
	DEFINE_FIELD( CFuncTankAirboatGun, m_flNextHeavyShotTime,	FIELD_TIME ),
	DEFINE_FIELD( CFuncTankAirboatGun, m_bIsFiring,				FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( CFuncTankAirboatGun, m_iszAirboatGunModel,	FIELD_STRING, "airboat_gun_model" ),

	DEFINE_FIELD( CFuncTankAirboatGun, m_flLastImpactEffectTime,	FIELD_TIME ),

END_DATADESC()

LINK_ENTITY_TO_CLASS( func_tankairboatgun, CFuncTankAirboatGun );

void CFuncTankAirboatGun::Precache( void )
{
	BaseClass::Precache();
	PrecacheScriptSound( "Airboat.FireGunLoop" );
	PrecacheScriptSound( "Airboat.FireGunRevDown" );
}

void CFuncTankAirboatGun::Spawn( void )
{
	BaseClass::Spawn();
	m_flNextHeavyShotTime = 0.0f;
	m_bIsFiring = false;
	m_flLastImpactEffectTime = -1;
}

void CFuncTankAirboatGun::Activate()
{
	BaseClass::Activate();
	CreateSounds();

	if ( m_iszAirboatGunModel != NULL_STRING )
	{
		m_hAirboatGunModel = dynamic_cast<CBaseAnimating*>( gEntList.FindEntityByName( NULL, m_iszAirboatGunModel, NULL ) );
		if ( m_hAirboatGunModel )
		{
			m_nGunBarrelAttachment = m_hAirboatGunModel->LookupAttachment( "muzzle" );
		}
	}
}

void CFuncTankAirboatGun::CreateSounds()
{
	CSoundEnvelopeController &controller = CSoundEnvelopeController::GetController();

	CPASAttenuationFilter filter( this );
	if (!m_pGunFiringSound)
	{
		m_pGunFiringSound = controller.SoundCreate( filter, entindex(), "Airboat.FireGunLoop" );
		if ( m_pGunFiringSound )
			controller.Play( m_pGunFiringSound, 0, 100 );
	}
}

void CFuncTankAirboatGun::DestroySounds()
{
	CSoundEnvelopeController &controller = CSoundEnvelopeController::GetController();

	if ( m_pGunFiringSound )
		controller.SoundDestroy( m_pGunFiringSound );
	m_pGunFiringSound = NULL;
}

void CFuncTankAirboatGun::StartFiring()
{
	if ( !m_bIsFiring && m_pGunFiringSound )
	{
		CSoundEnvelopeController *pController = &CSoundEnvelopeController::GetController();
		float flVolume = pController->SoundGetVolume( m_pGunFiringSound );
		pController->SoundChangeVolume( m_pGunFiringSound, 1.0f, 0.1f * (1.0f - flVolume) );
		m_bIsFiring = true;
	}
}

void CFuncTankAirboatGun::StopFiring()
{
	if ( m_bIsFiring && m_pGunFiringSound )
	{
		CSoundEnvelopeController *pController = &CSoundEnvelopeController::GetController();
		float flVolume = pController->SoundGetVolume( m_pGunFiringSound );
		pController->SoundChangeVolume( m_pGunFiringSound, 0.0f, 0.1f * flVolume );
		EmitSound( "Airboat.FireGunRevDown" );
		m_bIsFiring = false;
	}
}

void CFuncTankAirboatGun::ControllerPostFrame()
{
	if ( m_pController && ( m_pController->m_nButtons & IN_ATTACK ) )
		StartFiring();
	else
		StopFiring();

	BaseClass::ControllerPostFrame();
}

void CFuncTankAirboatGun::StopControl()
{
	StopFiring();
	BaseClass::StopControl();
}

void CFuncTankAirboatGun::UpdateOnRemove()
{
	DestroySounds();
	BaseClass::UpdateOnRemove();
}

Vector CFuncTankAirboatGun::WorldBarrelPosition()
{
	Vector muzzle;
	if ( m_hAirboatGunModel && m_nGunBarrelAttachment > 0 &&
		m_hAirboatGunModel->GetAttachment( m_nGunBarrelAttachment, muzzle ) )
		return muzzle;
	return BaseClass::WorldBarrelPosition();
}

void CFuncTankAirboatGun::MakeTracer( const Vector &start, const trace_t &tr, int type )
{
	const bool heavy = gpGlobals->curtime >= m_flNextHeavyShotTime;
	UTIL_Tracer( start, tr.endpos, entindex(), TRACER_DONT_USE_ATTACHMENT, 0, false, heavy ? "AirboatGunHeavyTracer" : "AirboatGunTracer" );
}

void CFuncTankAirboatGun::DoCustomImpactEffect( const trace_t &tr )
{
	if ( m_flLastImpactEffectTime == gpGlobals->curtime )
		return;

	m_flLastImpactEffectTime = gpGlobals->curtime;
	trace_t impact = tr;
	UTIL_ImpactTrace( &impact, DMG_AIRBOAT, "AirboatGunImpact" );
}

void CFuncTankAirboatGun::DoMuzzleFlash()
{
	if ( !m_hAirboatGunModel || m_nGunBarrelAttachment <= 0 )
		return;

	CEffectData data;
	data.m_nEntIndex = m_hAirboatGunModel->entindex();
	data.m_nHitBox = m_nGunBarrelAttachment;
	data.m_flScale = 1.0f;
	DispatchEffect( "AirboatMuzzleFlash", data );
}

void CFuncTankAirboatGun::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	// Orange Box alternates one precise, high-impulse slug with pairs of
	// spread shots. Keep the heavy-shot clock unchanged until tracer dispatch.
	const bool heavy = gpGlobals->curtime >= m_flNextHeavyShotTime;
	const int ammo = GetAmmoDef()->Index( "AirboatGun" );
	FireBulletsWithPlayerDamage( 0, heavy ? 1 : 2, barrelEnd, forward,
		heavy ? vec3_origin : VECTOR_CONE_5DEGREES, 4096, ammo, 1, -1, -1,
		0, pAttacker, false, NULL, heavy ? 1000.0f : 1.0f );
	DoMuzzleFlash();
	if ( heavy )
		m_flNextHeavyShotTime = gpGlobals->curtime + 0.2f;
}

class CFuncTankGun : public CFuncTank
{
public:
	DECLARE_CLASS( CFuncTankGun, CFuncTank );

	void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
};
LINK_ENTITY_TO_CLASS( func_tank, CFuncTankGun );

void CFuncTankGun::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	int i;

	for ( i = 0; i < bulletCount; i++ )
	{
		switch( m_bulletType )
		{
		case TANK_BULLET_SMALL:
			FireBulletsWithPlayerDamage( m_bManned ? m_iPlayerDamage : 0, 1, barrelEnd, forward, gTankSpread[m_spread], MAX_TRACE_LENGTH, m_iSmallAmmoType, 1,  -1, -1, m_iBulletDamage, pAttacker );
			break;

		case TANK_BULLET_MEDIUM:
			FireBulletsWithPlayerDamage( m_bManned ? m_iPlayerDamage : 0, 1, barrelEnd, forward, gTankSpread[m_spread], MAX_TRACE_LENGTH, m_iMediumAmmoType, 1, -1, -1, m_iBulletDamage, pAttacker );
			break;

		case TANK_BULLET_LARGE:
			FireBulletsWithPlayerDamage( m_bManned ? m_iPlayerDamage : 0, 1, barrelEnd, forward, gTankSpread[m_spread], MAX_TRACE_LENGTH, m_iLargeAmmoType, 1,  -1, -1, m_iBulletDamage, pAttacker );
			break;
		default:
		case TANK_BULLET_NONE:
			break;
		}
	}
	CFuncTank::Fire( bulletCount, barrelEnd, forward, pAttacker );
}

// #############################################################################
//   CFuncTankPulseLaser
// #############################################################################
class CFuncTankPulseLaser : public CFuncTankGun
{
public:
	DECLARE_CLASS( CFuncTankPulseLaser, CFuncTankGun );
	DECLARE_DATADESC();

	void Precache();
	void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );

	float		m_flPulseSpeed;
	float		m_flPulseWidth;
	color32		m_flPulseColor;
	float		m_flPulseLife;
	float		m_flPulseLag;
	string_t	m_sPulseFireSound;
};
LINK_ENTITY_TO_CLASS( func_tankpulselaser, CFuncTankPulseLaser );

BEGIN_DATADESC( CFuncTankPulseLaser )

	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_flPulseSpeed,	 FIELD_FLOAT,		"PulseSpeed" ),
	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_flPulseWidth,	 FIELD_FLOAT,		"PulseWidth" ),
	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_flPulseColor,	 FIELD_COLOR32,		"PulseColor" ),
	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_flPulseLife,	 FIELD_FLOAT,		"PulseLife" ),
	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_flPulseLag,		 FIELD_FLOAT,		"PulseLag" ),
	DEFINE_KEYFIELD( CFuncTankPulseLaser, m_sPulseFireSound, FIELD_SOUNDNAME,	"PulseFireSound" ),

END_DATADESC()

//------------------------------------------------------------------------------
// Purpose :
// Input   :
// Output  :
//------------------------------------------------------------------------------
void CFuncTankPulseLaser::Precache(void)
{
	UTIL_PrecacheOther( "grenade_beam" );

	if ( m_sPulseFireSound != NULL_STRING )
	{
		enginesound->PrecacheSound( STRING(m_sPulseFireSound) );
	}
	BaseClass::Precache();
}
//------------------------------------------------------------------------------
// Purpose :
// Input   :
// Output  :
//------------------------------------------------------------------------------
void CFuncTankPulseLaser::Fire( int bulletCount, const Vector &barrelEnd, const Vector &vecForward, CBaseEntity *pAttacker )
{
	// --------------------------------------------------
	//  Get direction vectors for spread
	// --------------------------------------------------
	Vector vecUp = Vector(0,0,1);
	Vector vecRight;
	CrossProduct ( vecForward,  vecUp,		vecRight );	
	CrossProduct ( vecForward, -vecRight,   vecUp  );	

	for ( int i = 0; i < bulletCount; i++ )
	{
		// get circular gaussian spread
		float x, y, z;
		do {
			x = random->RandomFloat(-0.5,0.5) + random->RandomFloat(-0.5,0.5);
			y = random->RandomFloat(-0.5,0.5) + random->RandomFloat(-0.5,0.5);
			z = x*x+y*y;
		} while (z > 1);

		Vector vecDir = vecForward + x * gTankSpread[m_spread].x * vecRight + y * gTankSpread[m_spread].y * vecUp;

		CGrenadeBeam *pPulse =  CGrenadeBeam::Create( pAttacker, barrelEnd);
		pPulse->Format(m_flPulseColor, m_flPulseWidth);
		pPulse->Shoot(vecDir,m_flPulseSpeed,m_flPulseLife,m_flPulseLag,m_iBulletDamage);

		if ( m_sPulseFireSound != NULL_STRING )
		{
			CPASAttenuationFilter filter( this, 0.6f );
			EmitSound( filter, entindex(), CHAN_WEAPON, STRING(m_sPulseFireSound), 1.0, 0.6 );
		}

	}
	CFuncTank::Fire( bulletCount, barrelEnd, vecForward, pAttacker );
}

// #############################################################################
//   CFuncTankLaser
// #############################################################################
class CFuncTankLaser : public CFuncTank
{
	DECLARE_CLASS( CFuncTankLaser, CFuncTank );
public:
	void	Activate( void );
	void	Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
	void	Think( void );
	CEnvLaser *GetLaser( void );

	DECLARE_DATADESC();

private:
	CEnvLaser	*m_pLaser;
	float	m_laserTime;
	string_t m_iszLaserName;
};
LINK_ENTITY_TO_CLASS( func_tanklaser, CFuncTankLaser );

BEGIN_DATADESC( CFuncTankLaser )

	DEFINE_KEYFIELD( CFuncTankLaser, m_iszLaserName, FIELD_STRING, "laserentity" ),

	DEFINE_FIELD( CFuncTankLaser, m_pLaser, FIELD_CLASSPTR ),
	DEFINE_FIELD( CFuncTankLaser, m_laserTime, FIELD_TIME ),

END_DATADESC()


void CFuncTankLaser::Activate( void )
{
	BaseClass::Activate();

	if ( !GetLaser() )
	{
		UTIL_Remove(this);
		Warning( "Laser tank with no env_laser!\n" );
	}
	else
	{
		m_pLaser->TurnOff();
	}
}


CEnvLaser *CFuncTankLaser::GetLaser( void )
{
	if ( m_pLaser )
		return m_pLaser;

	CBaseEntity *pLaser = gEntList.FindEntityByName( NULL, m_iszLaserName, NULL );
	while ( pLaser )
	{
		// Found the landmark
		if ( FClassnameIs( pLaser, "env_laser" ) )
		{
			m_pLaser = (CEnvLaser *)pLaser;
			break;
		}
		else
		{
			pLaser = gEntList.FindEntityByName( pLaser, m_iszLaserName, NULL );
		}
	}

	return m_pLaser;
}


void CFuncTankLaser::Think( void )
{
	if ( m_pLaser && (gpGlobals->curtime > m_laserTime) )
		m_pLaser->TurnOff();

	CFuncTank::Think();
}


void CFuncTankLaser::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	int i;
	trace_t tr;

	if ( GetLaser() )
	{
		for ( i = 0; i < bulletCount; i++ )
		{
			m_pLaser->SetLocalOrigin( barrelEnd );
			TankTrace( barrelEnd, forward, gTankSpread[m_spread], tr );
			
			m_laserTime = gpGlobals->curtime;
			m_pLaser->TurnOn();
			m_pLaser->SetFireTime( gpGlobals->curtime - 1.0 );
			m_pLaser->FireAtPoint( tr );
			m_pLaser->SetNextThink( TICK_NEVER_THINK );
		}
		CFuncTank::Fire( bulletCount, barrelEnd, forward, this );
	}
}

class CFuncTankRocket : public CFuncTank
{
public:
	DECLARE_CLASS( CFuncTankRocket, CFuncTank );
	DECLARE_DATADESC();
	float m_flRocketSpeed;

	void OnRestore() override
	{
		BaseClass::OnRestore();
		if ( m_flRocketSpeed <= 0 )
			RestoreMountKeys( true );
	}

	void Precache( void );
	void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
};
BEGIN_DATADESC( CFuncTankRocket )
	DEFINE_KEYFIELD( CFuncTankRocket, m_flRocketSpeed, FIELD_FLOAT, "rocketspeed" ),
END_DATADESC()
LINK_ENTITY_TO_CLASS( func_tankrocket, CFuncTankRocket );

void CFuncTankRocket::Precache( void )
{
	UTIL_PrecacheOther( "rpg_missile" );
	CFuncTank::Precache();
}



void CFuncTankRocket::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	if ( bulletCount <= 0 )
		return;

	CMissile *rocket = static_cast<CMissile *>( CBaseEntity::Create( "rpg_missile", barrelEnd, GetAbsAngles(), this ) );
	if ( !rocket )
		return;

	rocket->DumbFire( m_pController ? m_iBulletDamage : m_iPlayerDamage );
	// Saves from before rocketspeed was a keyfield still need a launch speed.
	rocket->SetAbsVelocity( forward * ( m_flRocketSpeed > 0 ? m_flRocketSpeed : 500.0f ) );
	CFuncTank::Fire( bulletCount, barrelEnd, forward, this );
}


//=========================================================
//=========================================================
class CMortarShell : public CBaseEntity
{
public:
	DECLARE_CLASS( CMortarShell, CBaseEntity );

	static CMortarShell *Create( const Vector &vecStart, const Vector &vecTarget, float flImpactDelay, float flWarnDelay, string_t warnSound );

	void Spawn();
	void Precache();
	void ImpactThink();
	void DustThink();
	void WarnThink();

	float m_flImpactTime;
	float m_flWarnTime;
	string_t m_warnSound;
	int m_iSpriteTexture;

	DECLARE_DATADESC();
};
LINK_ENTITY_TO_CLASS( mortarshell, CMortarShell );

BEGIN_DATADESC( CMortarShell )
	DEFINE_FIELD( CMortarShell, m_flImpactTime, FIELD_TIME ),
	DEFINE_FIELD( CMortarShell, m_flWarnTime, FIELD_TIME ),
	DEFINE_FIELD( CMortarShell, m_warnSound, FIELD_STRING ),
	DEFINE_FIELD( CMortarShell, m_iSpriteTexture, FIELD_INTEGER ),
	
	DEFINE_FUNCTION( CMortarShell, ImpactThink ),
	DEFINE_FUNCTION( CMortarShell, WarnThink ),
	DEFINE_FUNCTION( CMortarShell, DustThink ),
END_DATADESC()

//---------------------------------------------------------
//---------------------------------------------------------
CMortarShell *CMortarShell::Create( const Vector &vecStart, const Vector &vecTarget, float flImpactDelay, float flWarnDelay, string_t warnSound )
{
	CMortarShell *pShell = (CMortarShell *)CreateEntityByName("mortarshell" );
	
	// Place the mortar shell at the target location so that it can make the sound and explode.
	UTIL_SetOrigin( pShell, vecTarget );

	pShell->m_flImpactTime = gpGlobals->curtime + flImpactDelay;
	pShell->m_flWarnTime = pShell->m_flImpactTime - flWarnDelay;
	pShell->m_warnSound = warnSound;
	pShell->Spawn();

	return pShell;
}

//---------------------------------------------------------
//---------------------------------------------------------
void CMortarShell::Precache()
{
	m_iSpriteTexture = engine->PrecacheModel( "sprites/physbeam.vmt" );
}

//---------------------------------------------------------
//---------------------------------------------------------
void CMortarShell::Spawn()
{
	Precache();

	m_fEffects |= EF_NODRAW;
	AddSolidFlags( FSOLID_NOT_SOLID );

	if( m_flImpactTime < m_flWarnTime )
	{
		// Hrm. Not enough time to warn!
		SetThink(&CMortarShell::ImpactThink );
		SetNextThink( m_flImpactTime );
	}
	else
	{
		SetThink( &CMortarShell::WarnThink );
		SetNextThink( m_flWarnTime );
	}
}

//---------------------------------------------------------
//---------------------------------------------------------
void CMortarShell::WarnThink()
{
#if 0
	ParticleSmokeGrenade *pSmoke = dynamic_cast<ParticleSmokeGrenade*>( CreateEntityByName(PARTICLESMOKEGRENADE_ENTITYNAME) );
	if ( pSmoke )
	{
		pSmoke->SetLocalOrigin( GetLocalOrigin() );
		pSmoke->SetFadeTime( 4, 6);	// 
		pSmoke->Activate();
		pSmoke->SetLifetime(2);
		pSmoke->FillVolume();
	}
#else
	float life = m_flImpactTime - m_flWarnTime;

	CBroadcastRecipientFilter filter;
	te->BeamRingPoint( filter, 0.0, 
		GetAbsOrigin(),						//origin
		300,								//start radius
		16,									//end radius
		m_iSpriteTexture,					//texture
		0,									//halo index
		0,									//start frame
		0,									//framerate
		life,								//life
		24,									//width
		8,									//spread
		0,									//amplitude
		255,								//r
		255,								//g
		255,								//b
		100,								//a
		0									//speed
		);
#endif

	if ( m_warnSound != NULL_STRING )
	{
		CPASAttenuationFilter filter( this );
		EmitSound( filter, entindex(), CHAN_WEAPON, STRING(m_warnSound), 1.0, ATTN_NONE );

		// Warn the AI.
		CSoundEnt::InsertSound ( SOUND_DANGER, GetAbsOrigin(), 300, 0.2 );
	}

	SetThink( &CMortarShell::ImpactThink );
	SetNextThink( m_flImpactTime );
}

//---------------------------------------------------------
//---------------------------------------------------------
void CMortarShell::DustThink()
{
}

//---------------------------------------------------------
//---------------------------------------------------------
void CMortarShell::ImpactThink()
{
	ExplosionCreate( GetAbsOrigin(), GetAbsAngles(), this, 50, 350, true );

	UTIL_ScreenShake( GetAbsOrigin(), 10, 60, 1.0, 550, SHAKE_START, false );

	trace_t tr;

	UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() - Vector( 0, 0, 128 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	
	UTIL_DecalTrace( &tr, "Scorch" );

	SetThink( NULL );
	UTIL_Remove( this );
}


//=========================================================
//=========================================================
class CFuncTankMortar : public CFuncTank
{
public:
	DECLARE_CLASS( CFuncTankMortar, CFuncTank );

	CFuncTankMortar() { m_fLastShotMissed = false; }

	void Precache( void );
	void FiringSequence( const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );
	void Fire( int bulletCount, const Vector &barrelEnd, const Vector &vecForward, CBaseEntity *pAttacker );
	void ShootGun(void);
	void Spawn();
	
	// Input handlers.
	void InputShootGun( inputdata_t &inputdata );
	void InputFireAtWill( inputdata_t &inputdata );

	DECLARE_DATADESC();

	int			m_Magnitude;
	float		m_fireDelay;
	string_t	m_fireStartSound;
	string_t	m_fireEndSound;

	string_t	m_incomingSound;
	float		m_flWarningTime;

	bool		m_fLastShotMissed;

	// store future firing event
	CBaseEntity *m_pAttacker;
};

LINK_ENTITY_TO_CLASS( func_tankmortar, CFuncTankMortar );

BEGIN_DATADESC( CFuncTankMortar )

	DEFINE_KEYFIELD( CFuncTankMortar, m_Magnitude, FIELD_INTEGER, "iMagnitude" ),
	DEFINE_KEYFIELD( CFuncTankMortar, m_fireDelay, FIELD_FLOAT, "firedelay" ),
	DEFINE_KEYFIELD( CFuncTankMortar, m_fireStartSound, FIELD_STRING, "firestartsound" ),
	DEFINE_KEYFIELD( CFuncTankMortar, m_fireEndSound, FIELD_STRING, "fireendsound" ),
	DEFINE_KEYFIELD( CFuncTankMortar, m_incomingSound, FIELD_STRING, "incomingsound" ),
	DEFINE_KEYFIELD( CFuncTankMortar, m_flWarningTime, FIELD_TIME, "warningtime" ),

	DEFINE_FIELD( CFuncTankMortar, m_fLastShotMissed, FIELD_BOOLEAN ),

	DEFINE_FIELD( CFuncTankMortar, m_pAttacker, FIELD_CLASSPTR ),

	// Inputs
	DEFINE_INPUTFUNC( CFuncTankMortar, FIELD_VOID, "ShootGun", InputShootGun ),
	DEFINE_INPUTFUNC( CFuncTankMortar, FIELD_VOID, "FireAtWill", InputFireAtWill ),
END_DATADESC()


void CFuncTankMortar::Spawn()
{
	BaseClass::Spawn();

	m_takedamage = DAMAGE_NO;
}

void CFuncTankMortar::Precache( void )
{
	if ( m_fireStartSound != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_fireStartSound) );
	if ( m_fireEndSound != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_fireEndSound) );
	if ( m_incomingSound != NULL_STRING )
		enginesound->PrecacheSound( STRING(m_incomingSound) );
	BaseClass::Precache();
}


//-----------------------------------------------------------------------------
// Purpose: Input handler to make the tank shoot.
//-----------------------------------------------------------------------------
void CFuncTankMortar::InputShootGun( inputdata_t &inputdata )
{
	ShootGun();
}

//-----------------------------------------------------------------------------
// This mortar can fire the next round as soon as it is ready. This is not a 
// 'sticky' state, it just allows us to get the next shot off as soon as the 
// tank is on target. great for scripted applications where you need a shot as
// soon as you can get it.
//-----------------------------------------------------------------------------
void CFuncTankMortar::InputFireAtWill( inputdata_t &inputdata )
{
	m_flNextAttack = gpGlobals->curtime;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CFuncTankMortar::ShootGun( void )
{
	Vector forward;
	AngleVectors( GetLocalAngles(), &forward );
	UpdateMatrix();
	forward = m_parentMatrix.ApplyRotation( forward );

	Fire( 1, WorldBarrelPosition(), forward, m_pAttacker );
}


void CFuncTankMortar::FiringSequence( const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	if ( gpGlobals->curtime > m_flNextAttack )
	{
		ShootGun();
		m_fireLast = gpGlobals->curtime;
		m_flNextAttack = gpGlobals->curtime + (1.0 / m_fireRate );
	}
	else
	{
		m_fireLast = gpGlobals->curtime;
	}
}	

void CFuncTankMortar::Fire( int bulletCount, const Vector &barrelEnd, const Vector &vecForward, CBaseEntity *pAttacker )
{
	Vector vecProjectedPosition = m_hTarget->WorldSpaceCenter();

	vecProjectedPosition += m_hTarget->GetSmoothedVelocity() * (m_fireDelay * 1.1);

	#define TARGET_SEARCH_DEPTH 100

	// find something interesting to shoot at near the projected position. 
	Vector delta;

#define PP vecProjectedPosition
	
/*
	if( m_hTarget->GetSmoothedVelocity().Length() < 200 )
	{
		// Search small box.
		delta.x = 150;
		delta.y = 150;
		delta.z = 200;

		if( mortar_visualize.GetBool() )
		{
			float DELTA = delta.x;
			NDebugOverlay::Line( PP + Vector( -DELTA, -DELTA, 0), PP + Vector( DELTA, -DELTA, 0), 255,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( DELTA, -DELTA, 0), PP + Vector( DELTA, DELTA, 0), 255,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( DELTA, DELTA, 0), PP + Vector( -DELTA, DELTA, 0), 255,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( -DELTA, DELTA, 0), PP + Vector( -DELTA, -DELTA, 0), 255,255,0, false, 5 );
		}
	}
	else
	{
		delta.x = 200;
		delta.y = 200;
		delta.z = 200;

		if( mortar_visualize.GetBool() )
		{
			float DELTA = delta.x;
			NDebugOverlay::Line( PP + Vector( -DELTA, -DELTA, 0), PP + Vector( DELTA, -DELTA, 0), 0,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( DELTA, -DELTA, 0), PP + Vector( DELTA, DELTA, 0), 0,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( DELTA, DELTA, 0), PP + Vector( -DELTA, DELTA, 0), 0,255,0, false, 5 );
			NDebugOverlay::Line( PP + Vector( -DELTA, DELTA, 0), PP + Vector( -DELTA, -DELTA, 0), 0,255,0, false, 5 );
		}
	}

	CBaseEntity *pProspect;
	pProspect = gEntList.FindEntityByClassname( NULL, "npc_bullseye" );
	float flClosest = 300.0 * 300.0;
	CBaseEntity *pClosest = NULL;
	while( pProspect )
	{
		Vector vecDiff;
		float flDist;

		vecDiff = pProspect->GetAbsOrigin() - vecProjectedPosition;
		vecDiff.z = 0.0;
		flDist = vecDiff.LengthSqr();

		if( flDist <= flClosest )
		{
			pClosest = pProspect;
			flClosest = flDist;
		}

		pProspect = gEntList.FindEntityByClassname( pProspect, "npc_bullseye" );
	}

	if( pClosest )
	{
		Msg("Elected a target!\n");
		vecProjectedPosition = pClosest->Center();
	}
*/

	// Make a really rough approximation of the last half of the mortar trajectory and trace it. 
	// Do this so that mortars fired into windows land on rooftops, and that targets projected 
	// inside buildings (or out of the world) clip to the world. (usually a building facade)
	
	// Find halfway between the mortar and the target.
	Vector vecSpot = ( vecProjectedPosition + GetAbsOrigin() ) * 0.5;
	vecSpot.z = GetAbsOrigin().z;
	
	// Trace up to find the fake 'apex' of the shell. The skybox or 1024 units, whichever comes first. 
	trace_t tr;
	UTIL_TraceLine( vecSpot, vecSpot + Vector(0, 0, 1024), MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
	vecSpot = tr.endpos;

#if 0
	if( tr.fraction != 1.0 )
	{
		// this shot is going to miss. Don't take the next shot if it will also miss.
		if( m_fLastShotMissed )
		{
			Msg("Refused shot- missed last time\n");
			m_flNextAttack += 0.5;
			return;
		}

		m_fLastShotMissed = true;
	}
	else
	{
		m_fLastShotMissed = false;
	}
#endif

	//NDebugOverlay::Line( tr.startpos, tr.endpos, 0,255,0, false, 5 );

	// Now trace from apex to target
	UTIL_TraceLine( vecSpot, vecProjectedPosition, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );

	if( mortar_visualize.GetBool() )
	{
		NDebugOverlay::Line( tr.startpos, tr.endpos, 255,0,0, false, 5 );
	}

	if ( m_fireStartSound != NULL_STRING )
	{
		CPASAttenuationFilter filter( this );
		EmitSound( filter, entindex(), CHAN_WEAPON, STRING(m_fireStartSound), 1.0, ATTN_NONE );
	}

	CMortarShell::Create( vec3_origin, tr.endpos, m_fireDelay, m_flWarningTime, m_incomingSound );
	BaseClass::Fire( bulletCount, barrelEnd, vecForward, this );
}

//-----------------------------------------------------------------------------
// Purpose: Func tank that fires physics cannisters placed on it
//-----------------------------------------------------------------------------
class CFuncTankPhysCannister : public CFuncTank
{
public:
	DECLARE_CLASS( CFuncTankPhysCannister, CFuncTank );
	DECLARE_DATADESC();

	void Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker );

protected:
	string_t				m_iszBarrelVolume;
	CHandle<CBaseTrigger>	m_hBarrelVolume;
};

LINK_ENTITY_TO_CLASS( func_tankphyscannister, CFuncTankPhysCannister );

BEGIN_DATADESC( CFuncTankPhysCannister )

	DEFINE_KEYFIELD( CFuncTankPhysCannister, m_iszBarrelVolume, FIELD_STRING, "barrel_volume" ),
	DEFINE_FIELD( CFuncTankPhysCannister, m_hBarrelVolume, FIELD_EHANDLE ),

END_DATADESC()

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CFuncTankPhysCannister::Fire( int bulletCount, const Vector &barrelEnd, const Vector &forward, CBaseEntity *pAttacker )
{
	// Find our barrel volume
	if ( !m_hBarrelVolume )
	{
		if ( m_iszBarrelVolume != NULL_STRING )
		{
			m_hBarrelVolume = dynamic_cast<CBaseTrigger*>( gEntList.FindEntityByName( NULL, m_iszBarrelVolume, NULL ) );
		}

		if ( !m_hBarrelVolume )
		{
			Msg("ERROR: Couldn't find barrel volume for func_tankphyscannister %s.\n", STRING(GetEntityName()) );
			return;
		}
	}

	// Do we have a cannister in our barrel volume?
	CPhysicsCannister *pCannister = (CPhysicsCannister *)m_hBarrelVolume->GetTouchedEntityOfType( "physics_cannister" );
	if ( !pCannister )
	{
		// Play a no-ammo sound
		return;
	}

	// Fire the cannister!
	pCannister->CannisterFire( pAttacker );
}

