//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "AI_Default.h"
#include "AI_Schedule.h"
#include "AI_Hull.h"
#include "AI_Motor.h"
#include "AI_Navigator.h"
#include "soundent.h"
#include "game.h"
#include "NPCEvent.h"
#include "EntityList.h"
#include "globalstate.h"
#include "basecombatweapon.h"
#include "ai_rappel.h"
#include "npc_metropolice.h"
#include "AI_Task.h"
#include "activitylist.h"
#include "AI_Interactions.h"
#include "engine/IEngineSound.h"
#include "AI_SquadSlot.h"
#include "AI_Squad.h"
#include "AI_TacticalServices.h"
#include "soundenvelope.h"
#include "npc_manhack.h"
#include "hl2_player.h"
#include "collisionutils.h"
#include "vmatrix.h"

ConVar	sk_metropolice_health( "sk_metropolice_health","0");
ConVar	metropolice_move_and_melee( "metropolice_move_and_melee", "1" );
ConVar	sk_metropolice_simple_health( "sk_metropolice_simple_health", "26" );

#define METROPOLICE_AE_DRAW_PISTOL		50
#define METROPOLICE_BODYGROUP_MANHACK	1
#define METROPOLICE_AE_DEPLOY_MANHACK	51

// How many clips of pistol ammo a metropolice carries.
#define METROPOLICE_NUM_CLIPS			5

// -----------------------------------------------
//	> Squad slots
// -----------------------------------------------
enum SquadSlot_T
{
	SQUAD_SLOT_POLICE_CHASE_ENEMY = LAST_SHARED_SQUADSLOT,
	SQUAD_SLOT_POLICE_HARASS, // Yell at the player with a megaphone, etc.
	SQUAD_SLOT_POLICE_DEPLOY_MANHACK,
	SQUAD_SLOT_POLICE_POINT,
	SQUAD_SLOT_POLICE_ATTACK_PISTOL1,
	SQUAD_SLOT_POLICE_ATTACK_PISTOL2,
	SQUAD_SLOT_POLICE_OVERWATCH1,
	SQUAD_SLOT_POLICE_OVERWATCH2,
	SQUAD_SLOT_POLICE_OVERWATCH3,
	SQUAD_SLOT_POLICE_ATTACK_WAND1,
	SQUAD_SLOT_POLICE_ATTACK_WAND2,
	SQUAD_SLOT_POLICE_ADVANCE,
	SQUAD_SLOT_POLICE_COVERING_FIRE1,
	SQUAD_SLOT_POLICE_COVERING_FIRE2,
};

//=========================================================
// Metro Police  Activities
//=========================================================
int ACT_METROPOLICE_WALK_TORCH;
int ACT_METROPOLICE_IDLE_TORCH;
int ACT_METROPOLICE_SURPRISED;
int ACT_METROPOLICE_RELOAD_PISTOL;
int ACT_METROPOLICE_DRAW_PISTOL;
int ACT_METROPOLICE_OVERWATCH;
int ACT_METROPOLICE_POINT;
int ACT_METROPOLICE_DEPLOY_MANHACK;
static int ACT_IDLE_ANGRY_MELEE;
static int ACT_ACTIVATE_BATON;
static int ACT_MELEE_ATTACK_SWING_GESTURE;
static int ACT_RUN_PISTOL;
static int ACT_WALK_PISTOL;
static int ACT_RUN_AIM_PISTOL;
static int ACT_WALK_AIM_PISTOL;
static int ACT_GESTURE_FLINCH_HEAD;
static int ACT_GESTURE_FLINCH_STOMACH;
static int ACT_GESTURE_FLINCH_LEFTARM;
static int ACT_GESTURE_FLINCH_RIGHTARM;


//=========================================================
// Metro Police schedules
//=========================================================
enum
{
	SCHED_METROPOLICE_WALK = LAST_SHARED_SCHEDULE,
	SCHED_METROPOLICE_WAKE_ANGRY,
	SCHED_METROPOLICE_SHAKE,
	SCHED_METROPOLICE_RELOAD_WEAPON,
	SCHED_METROPOLICE_OVERWATCH,
	SCHED_METROPOLICE_OVERWATCH_LOS,
	SCHED_METROPOLICE_HARASS,
	SCHED_METROPOLICE_POINT,
	SCHED_METROPOLICE_CHASE_ENEMY,
	SCHED_METROPOLICE_DRAW_PISTOL,
	SCHED_METROPOLICE_DEPLOY_MANHACK,
	SCHED_METROPOLICE_WAIT_DEPLOY_MANHACK,
	SCHED_METROPOLICE_RANGE_ATTACK_PISTOL,
	SCHED_METROPOLICE_RAPPEL_WAIT,
	SCHED_METROPOLICE_RAPPEL,
	SCHED_METROPOLICE_ADVANCE,
	SCHED_METROPOLICE_BURNING_RUN,
	SCHED_METROPOLICE_BURNING_STAND,
	SCHED_METROPOLICE_ACTIVATE_BATON,
	SCHED_METROPOLICE_FACE_ENEMY,
	SCHED_METROPOLICE_CLEAR_RAPPEL_POINT,
	SCHED_METROPOLICE_AIM_STITCH_TIGHTLY,
	SCHED_METROPOLICE_AIM_STITCH_AT_AIRBOAT,
	SCHED_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT,
};

//-----------------------------------------------------------------------------
// Manhack tasks.
//-----------------------------------------------------------------------------
enum 
{
	TASK_METROPOLICE_RELOAD_WEAPON = LAST_SHARED_TASK,
	TASK_METROPOLICE_HARASS,
	TASK_METROPOLICE_THREATEN_DEPLOY,
	TASK_METROPOLICE_SPEAK_LOCATE,
	TASK_METROPOLICE_RAPPEL,
	TASK_METROPOLICE_DIE_INSTANTLY,
	TASK_METROPOLICE_AIM_STITCH_TIGHTLY,
	TASK_METROPOLICE_AIM_STITCH_AT_AIRBOAT,
	TASK_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT,
	TASK_METROPOLICE_RELOAD_FOR_BURST,
	TASK_METROPOLICE_BURST_ATTACK,
};

//-----------------------------------------------------------------------------
// Custom Conditions
//-----------------------------------------------------------------------------
enum MPolice_Conds
{
	COND_METROPOLICE_ZAPPED	= LAST_SHARED_CONDITION,
	COND_METROPOLICE_ON_FIRE,
	COND_METROPOLICE_FACE_ENEMY,
};

LINK_ENTITY_TO_CLASS( npc_metropolice, CNPC_MetroPolice );

BEGIN_DATADESC( CNPC_MetroPolice )
	DEFINE_FIELD( CNPC_MetroPolice, m_vecBurstTargetPos, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( CNPC_MetroPolice, m_vecBurstDelta, FIELD_VECTOR ),
	DEFINE_FIELD( CNPC_MetroPolice, m_nBurstHits, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_MetroPolice, m_nMaxBurstHits, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_MetroPolice, m_nBurstReloadCount, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_MetroPolice, m_vecBurstLineOfDeathDelta, FIELD_VECTOR ),
	DEFINE_FIELD( CNPC_MetroPolice, m_vecBurstLineOfDeathOrigin, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( CNPC_MetroPolice, m_nBurstMode, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_MetroPolice, m_flBurstSteerDistance, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_MetroPolice, m_flValidStitchTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_MetroPolice, m_nBurstShots, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_MetroPolice, m_flNextBurst, FIELD_TIME ),

	DEFINE_FIELD( CNPC_MetroPolice, m_iPistolClips, FIELD_INTEGER ),
	DEFINE_KEYFIELD( CNPC_MetroPolice, m_fWeaponDrawn, FIELD_BOOLEAN, "weapondrawn" ),
	DEFINE_FIELD( CNPC_MetroPolice, m_fCanPoint, FIELD_BOOLEAN ),
	DEFINE_FIELD( CNPC_MetroPolice, m_LastShootSlot, FIELD_INTEGER ),
	DEFINE_EMBEDDED( CNPC_MetroPolice, m_TimeYieldShootSlot ),
	DEFINE_FIELD( CNPC_MetroPolice, m_flNextBatonSwing, FIELD_TIME ),
	DEFINE_FIELD( CNPC_MetroPolice, m_flNextFlinchTime, FIELD_TIME ),

	DEFINE_KEYFIELD( CNPC_MetroPolice, m_bWaitingToRappel, FIELD_BOOLEAN, "waitingtorappel" ),
	DEFINE_FIELD( CNPC_MetroPolice, m_bRappelling, FIELD_BOOLEAN ),
	DEFINE_FIELD( CNPC_MetroPolice, m_hRappelLine, FIELD_EHANDLE ),
	DEFINE_FIELD( CNPC_MetroPolice, m_hManhack, FIELD_EHANDLE ),
	//								m_StandoffBehavior (auto saved by AI)

	DEFINE_KEYFIELD( CNPC_MetroPolice, m_iManhacks, FIELD_INTEGER, "manhacks" ),
	DEFINE_INPUTFUNC( CNPC_MetroPolice, FIELD_VOID, "EnableManhackToss", InputEnableManhackToss ),
	DEFINE_INPUTFUNC( CNPC_MetroPolice, FIELD_VOID, "BeginRappel", InputBeginRappel ),
	DEFINE_INPUTFUNC( CNPC_MetroPolice, FIELD_STRING, "SetPoliceGoal", InputSetPoliceGoal ),
	DEFINE_OUTPUT( CNPC_MetroPolice, m_OnRappelTouchdown, "OnRappelTouchdown" ),
	DEFINE_OUTPUT( CNPC_MetroPolice, m_OnStunnedPlayer, "OnStunnedPlayer" ),

END_DATADESC()

//---------------------------------------------------------
//---------------------------------------------------------
void CNPC_MetroPolice::NotifyDeadFriend ( CBaseEntity* pFriend )
{
	if( pFriend == m_hManhack )
	{
		Msg("My manhack died!\n");
		m_hManhack = NULL;
	}

	BaseClass::NotifyDeadFriend(pFriend);
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
#include "metropolice_airboat.inl"

CNPC_MetroPolice::CNPC_MetroPolice()
{
	m_bYieldToShooter = false;
	m_nBurstMode = BURST_NOT_ACTIVE;
	m_nBurstReloadCount = 20;
	m_LastShootSlot = SQUAD_SLOT_NONE;
}


void CNPC_MetroPolice::StunnedTarget( CBaseEntity *target )
{
	SetLastAttackTime( gpGlobals->curtime );
	if ( target && target->IsPlayer() )
		m_OnStunnedPlayer.FireOutput( this, this );
}

void CNPC_MetroPolice::PrescheduleThink( void )
{
	BaseClass::PrescheduleThink();

	ClearCondition( COND_METROPOLICE_FACE_ENEMY );
	if ( m_NPCState == NPC_STATE_COMBAT && GetEnemy() && GetEnemy()->IsAlive() &&
		 GetActiveWeapon() && FClassnameIs( GetActiveWeapon(), "weapon_stunstick" ) )
	{
		// An entity arrival target faces from the last waypoint to the player.
		// When the player advances past that waypoint this reverses the turn.
		Vector direction = GetEnemy()->GetAbsOrigin() - GetAbsOrigin();
		float distance = VectorNormalize( direction );
		bool chasing = IsCurSchedule( SCHED_CHASE_ENEMY ) && GetNavigator()->IsGoalActive();
		if ( distance > 0 && chasing )
			GetNavigator()->SetArrivalDirection( direction );

		// The shared legacy melee condition starts the animation at 64 units.
		// Police keep closing to the 48-unit distance used in Orange Box.
		if ( distance > 48.0f )
			ClearCondition( COND_CAN_MELEE_ATTACK1 );
		else if ( FVisible( GetEnemy() ) )
		{
			UpdateEnemyMemory( GetEnemy(), GetEnemy()->GetAbsOrigin() );
			// Start the Orange Box upper-body swing on the last running step.
			// Share the timer with standing swings so the transition cannot
			// dispatch a second attack when the chase stops.
			if ( metropolice_move_and_melee.GetBool() && chasing && BatonActive() &&
				 HasCondition( COND_CAN_MELEE_ATTACK1 ) && gpGlobals->curtime >= m_flNextBatonSwing &&
				 AddGesture( (Activity)ACT_MELEE_ATTACK_SWING_GESTURE ) >= 0 )
			{
				m_flNextBatonSwing = gpGlobals->curtime + random->RandomFloat( 1.0f, 1.75f );
				ClearCondition( COND_CAN_MELEE_ATTACK1 );
			}
			else
			{
				SetCondition( COND_METROPOLICE_FACE_ENEMY );
			}
		}
	}

	if( IsOnFire() )
	{
		SetCondition( COND_METROPOLICE_ON_FIRE );
	}
	else
	{
		ClearCondition( COND_METROPOLICE_ON_FIRE );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::Precache( void )
{
	engine->PrecacheModel("models/Police.mdl");

	UTIL_PrecacheOther( "npc_manhack" );
	if ( m_bWaitingToRappel || m_bRappelling || (m_spawnflags & METROPOLICE_SF_RAPPEL) )
		PrecacheModel( "cable/cable.vmt" );

	BaseClass::Precache();
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::Spawn( void )
{
	Precache();

	SetModel( "models/Police.mdl" );

	SetHullType(HULL_HUMAN);
	SetHullSizeNormal();

	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	SetBloodColor( BLOOD_COLOR_RED );
	m_iHealth = ( m_spawnflags & METROPOLICE_SF_SIMPLE ) ? sk_metropolice_simple_health.GetInt() : sk_metropolice_health.GetInt();
	m_flFieldOfView = -0.2f; // indicates the width of this NPC's forward view cone ( as a dotproduct result )
	m_NPCState			= NPC_STATE_NONE;
	CapabilitiesAdd( bits_CAP_TURN_HEAD | bits_CAP_ANIMATEDFACE | bits_CAP_MOVE_GROUND | bits_CAP_MOVE_CLIMB);
	CapabilitiesAdd( bits_CAP_USE_WEAPONS | bits_CAP_AIM_GUN );
	CapabilitiesAdd( bits_CAP_SQUAD | bits_CAP_NO_HIT_SQUADMATES );
	CapabilitiesAdd( bits_CAP_DUCK | bits_CAP_DOORS_GROUP );

	m_HackedGunPos = Vector ( 0, 0, 55 );

	m_iPistolClips = METROPOLICE_NUM_CLIPS;

	// Accept the legacy spawn flag as well as Orange Box's waitingtorappel.
	if ( m_spawnflags & METROPOLICE_SF_RAPPEL )
		m_bWaitingToRappel = true;
	if ( m_bWaitingToRappel )
	{
		AddSpawnFlags( SF_NPC_FALL_TO_GROUND );
		AddFlag( FL_FLY );
	}

	NPCInit();
	ApplyMidRangeAttack();

	m_hManhack = NULL;
	if ( m_iManhacks > 0 )
		SetBodygroup( METROPOLICE_BODYGROUP_MANHACK, 1 );

	// Keep the mapper's initial pistol state through the scripted scene.
	if ( GetActiveWeapon() && !FClassnameIs( GetActiveWeapon(), "weapon_pistol" ) )
		m_fWeaponDrawn = true;

	m_TimeYieldShootSlot.Set( 2, 6 );

	GetEnemies()->SetFreeKnowledgeDuration( 6.0 );

	m_fCanPoint = true;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// NPCInit resets the sight and attack distances. Reapply the map setting
// on restore as well, since earlier saves contain the default ranges.
void CNPC_MetroPolice::ApplyMidRangeAttack()
{
	if ( !( m_spawnflags & METROPOLICE_SF_MID_RANGE_ATTACK ) )
		return;

	const float range = 3500.0f;
	m_flDistTooFar = range;
	SetDistLook( range );
	if ( CBaseCombatWeapon *weapon = GetActiveWeapon() )
	{
		weapon->m_fMaxRange1 = range;
		weapon->m_fMaxRange2 = range;
	}
}

void CNPC_MetroPolice::Weapon_Equip( CBaseCombatWeapon *pWeapon )
{
	BaseClass::Weapon_Equip( pWeapon );
	ApplyMidRangeAttack();
}

void CNPC_MetroPolice::OnRestore()
{
	BaseClass::OnRestore();
	CapabilitiesAdd( bits_CAP_NO_HIT_SQUADMATES | bits_CAP_DOORS_GROUP );
	ApplyMidRangeAttack();
}

bool CNPC_MetroPolice::CreateBehaviors()
{
	AddBehavior( &m_ActBusyBehavior );
	AddBehavior( &m_PolicingBehavior );
	AddBehavior( &m_AssaultBehavior );
	AddBehavior( &m_StandoffBehavior );
	
	return BaseClass::CreateBehaviors();
}

//-----------------------------------------------------------------------------
// Purpose: 
//
//-----------------------------------------------------------------------------
extern bool SetPoliceStunstickState( CBaseCombatWeapon *weapon, bool state );
extern bool PoliceStunstickActive( CBaseCombatWeapon *weapon );

void CNPC_MetroPolice::SetBatonState( bool state )
{
	SetPoliceStunstickState( GetActiveWeapon(), state );
}

bool CNPC_MetroPolice::BatonActive()
{
	return PoliceStunstickActive( GetActiveWeapon() );
}

void CNPC_MetroPolice::InputSetPoliceGoal( inputdata_t &inputdata )
{
	CBaseEntity *entity = gEntList.FindEntityByName( NULL, inputdata.value.String(), inputdata.pActivator );
	CAI_PoliceGoal *goal = dynamic_cast<CAI_PoliceGoal *>( entity );
	if ( !goal )
	{
		Warning( "SetPoliceGoal: invalid ai_goal_police %s\n", inputdata.value.String() );
		return;
	}
	m_PolicingBehavior.Enable( goal );
}

void CNPC_MetroPolice::InputBeginRappel( inputdata_t &inputdata )
{
	if ( !IsAlive() || !( m_bWaitingToRappel || (m_spawnflags & METROPOLICE_SF_RAPPEL) ) )
		return;

	m_spawnflags &= ~METROPOLICE_SF_RAPPEL;
	m_bWaitingToRappel = false;
	m_bRappelling = true;
	ClearSchedule();
	Rappel::WarnBelow( this );
}

//-----------------------------------------------------------------------------
// Purpose: 
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::SurpriseSound( void )
{
	EmitSound( "NPC_MetroPolice.Surprise" );
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::AlertSound( void )
{
	EmitSound( "NPC_MetroPolice.Alert" );
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::DeathSound( void )
{
	if( !IsOnFire() )
	{
		EmitSound( "NPC_MetroPolice.Die" );
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::PainSound( void )
{
	// Don't make pain sounds if I'm on fire. The looping sound will take care of that for us.
	if( !( m_spawnflags & METROPOLICE_SF_NOCHATTER ) )
	{
		if( !IsOnFire() )
		{
			EmitSound( "NPC_MetroPolice.Pain" );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
int CNPC_MetroPolice::GetSoundInterests( void )
{
	switch( m_NPCState )
	{
	case NPC_STATE_IDLE:
		// Metropolice Don't hear the sound of the player moving when in their Idle state.
		return SOUND_COMBAT | SOUND_BULLET_IMPACT | SOUND_DANGER;
		break;

	default:
		return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_BULLET_IMPACT | SOUND_DANGER;
		break;
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
float CNPC_MetroPolice::MaxYawSpeed( void )
{
	switch( GetActivity() )
	{
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 120;
		break;
	case ACT_RUN:
	case ACT_RUN_HURT:
		return 15;
		break;
	case ACT_WALK:
	case ACT_WALK_CROUCH:
	case ACT_RUN_CROUCH:
		return 25;
		break;
	default:
		return 45;
		break;
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
Class_T	CNPC_MetroPolice::Classify ( void )
{
	return CLASS_METROPOLICE;
}


//-----------------------------------------------------------------------------
// Purpose: Overridden because if the player is a criminal, we hate them.
// Input  : pTarget - Entity with which to determine relationship.
// Output : Returns relationship value.
//-----------------------------------------------------------------------------
Disposition_t CNPC_MetroPolice::IRelationType(CBaseEntity *pTarget)
{
	//
	// If it's the player and they are a criminal, we hate them.
	//
	if (pTarget->Classify() == CLASS_PLAYER)
	{
		// SE2007 treats a policing target as temporarily hostile even before
		// Gordon becomes a criminal. Otherwise AI immediately loses the enemy
		// selected by the policing behavior and cannot attack.
		if ( m_PolicingBehavior.IsEnabled() && m_PolicingBehavior.TargetIsHostile() &&
			 m_PolicingBehavior.GetGoalTarget() == pTarget )
			return D_HT;
		if (GlobalEntity_GetState("gordon_precriminal") == GLOBAL_ON)
		{
			return(D_NU);
		}
	}

	return(BaseClass::IRelationType(pTarget));
}


//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::OnStateChange( NPC_STATE OldState, NPC_STATE NewState )
{
	if( OldState == NPC_STATE_COMBAT )
	{
		// leaving combat. Now we can point again next time.
		m_fCanPoint = true;
	}

	BaseClass::OnStateChange( OldState, NewState );
}


//-----------------------------------------------------------------------------
// Purpose: 
//
// Input  : *pEvent - 
//
//-----------------------------------------------------------------------------
bool CNPC_MetroPolice::HandleNamedModelEvent( const char *name, animevent_t *pEvent )
{
	if ( !Q_stricmp(name, "AE_METROPOLICE_BATON_ON") )
	{
		SetBatonState( true );
		return true;
	}
	if ( !Q_stricmp(name, "AE_METROPOLICE_BATON_OFF") )
	{
		SetBatonState( false );
		return true;
	}
	if ( !Q_stricmp( name, "AE_METROPOLICE_START_DEPLOY" ) )
	{
		if ( m_iManhacks == 1 )
			SetBodygroup( METROPOLICE_BODYGROUP_MANHACK, 0 );
		return true;
	}
	int eventId = 0;
	if ( !Q_stricmp( name, "AE_METROPOLICE_DRAW_PISTOL" ) )
		eventId = METROPOLICE_AE_DRAW_PISTOL;
	else if ( !Q_stricmp( name, "AE_METROPOLICE_DEPLOY_MANHACK" ) )
		eventId = METROPOLICE_AE_DEPLOY_MANHACK;
	if ( eventId )
	{
		animevent_t event = *pEvent;
		event.event = eventId;
		HandleAnimEvent( &event );
		return true;
	}
	return BaseClass::HandleNamedModelEvent( name, pEvent );
}

void CNPC_MetroPolice::HandleAnimEvent( animevent_t *pEvent )
{
	switch( pEvent->event )
	{
	case METROPOLICE_AE_DRAW_PISTOL:
		m_fWeaponDrawn = true;
		break;

	case METROPOLICE_AE_DEPLOY_MANHACK:
		{
			Vector forward;

			GetVectors( &forward, NULL, NULL );

			if ( !CanDeployManhack() )
				break;

			CNPC_Manhack *pManhack = (CNPC_Manhack *)CreateEntityByName( "npc_manhack" );
			if ( !pManhack )
				break;

			if ( --m_iManhacks == 0 )
				SetBodygroup( METROPOLICE_BODYGROUP_MANHACK, 0 );
			
			pManhack->SetLocalOrigin( EyePosition() + forward * 64 );
			pManhack->SetLocalAngles( GetLocalAngles() );
			pManhack->AddSpawnFlags( SF_MANHACK_PACKED_UP );
			pManhack->Spawn();

			if( m_pSquad )
			{
				m_pSquad->AddToSquad( pManhack );
			}

			if( GetEnemy() )
			{
				pManhack->SetEnemy( GetEnemy() );
				pManhack->SetCondition( COND_NEW_ENEMY );
				pManhack->SetState( NPC_STATE_COMBAT );

				pManhack->UpdateEnemyMemory( GetEnemy(), GetEnemy()->GetAbsOrigin() );
			}

			pManhack->SetAbsVelocity( forward * 200 + Vector( 0, 0, 300 ) );

			m_hManhack = pManhack;
		}
		break;

	case 0:
	default:
		BaseClass::HandleAnimEvent( pEvent );
		break;
	}
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
Activity CNPC_MetroPolice::NPC_TranslateActivity( Activity newActivity )
{
	if ( IsOnFire() && newActivity == ACT_RUN )
		return ACT_RUN_ON_FIRE;

	newActivity = BaseClass::NPC_TranslateActivity( newActivity );
	CBaseCombatWeapon *weapon = GetActiveWeapon();
	if ( !weapon )
		return newActivity;

	// These activities are local to the imported Police animation group.
	if ( FClassnameIs( weapon, "weapon_stunstick" ) )
	{
		if ( newActivity == ACT_IDLE_ANGRY ||
			 ( newActivity == ACT_IDLE && ( GetState() == NPC_STATE_COMBAT || BatonActive() ) ) )
			return (Activity)ACT_IDLE_ANGRY_MELEE;
	}
	else if ( m_fWeaponDrawn && FClassnameIs( weapon, "weapon_pistol" ) )
	{
		switch ( newActivity )
		{
		case ACT_IDLE: return GetState() == NPC_STATE_COMBAT ? ACT_IDLE_ANGRY_PISTOL : ACT_IDLE_PISTOL;
		case ACT_IDLE_ANGRY: return ACT_IDLE_ANGRY_PISTOL;
		case ACT_RELOAD: return ACT_RELOAD_PISTOL;
		case ACT_RUN: return (Activity)ACT_RUN_PISTOL;
		case ACT_WALK: return (Activity)ACT_WALK_PISTOL;
		case ACT_RUN_AIM: return (Activity)ACT_RUN_AIM_PISTOL;
		case ACT_WALK_AIM: return (Activity)ACT_WALK_AIM_PISTOL;
		}
	}

	return newActivity;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
int CNPC_MetroPolice::SelectSchedule( void )
{
	if ( IsAlive() )
	{
		if ( m_bWaitingToRappel || (m_spawnflags & METROPOLICE_SF_RAPPEL) )
			return SCHED_METROPOLICE_RAPPEL_WAIT;
		if ( m_bRappelling )
			return SCHED_METROPOLICE_RAPPEL;
	}

	if ( HasCondition(COND_METROPOLICE_ON_FIRE) )
	{
		EmitSound( "NPC_MetroPolice.OnFireScream" );

		return SCHED_METROPOLICE_BURNING_STAND;
	}

	// Always shake when zapped
	if (HasCondition(COND_METROPOLICE_ZAPPED))
	{
		PainSound();
		return SCHED_METROPOLICE_SHAKE;
	}

	if( HasCondition( COND_NO_PRIMARY_AMMO ) )
	{
		if ( (float)GetHealth() / (float)GetMaxHealth() > .75 )
			return SCHED_RELOAD;
		else
			return SCHED_HIDE_AND_RELOAD;
	}

	// Always run for cover from danger sounds
	if ( HasCondition(COND_HEAR_DANGER))
	{
		CSound *pSound;
		pSound = GetBestSound();

		Assert( pSound != NULL );
		if ( pSound)
		{
			if (pSound->m_iType & SOUND_DANGER)
			{
				return SCHED_TAKE_COVER_FROM_BEST_SOUND;
			}
			if (!HasCondition( COND_SEE_ENEMY ) && ( pSound->m_iType & (SOUND_PLAYER | SOUND_COMBAT) ))
			{
				GetMotor()->SetIdealYawToTarget( pSound->GetSoundReactOrigin() );
			}
		}
	}

	if ( !BehaviorSelectSchedule() )
	{
		switch( m_NPCState )
		{
		case NPC_STATE_ALERT:
			break;

		case NPC_STATE_COMBAT:
			{
				// A scene may remove the enemy before the AI state is updated.
				if ( !GetEnemy() )
				{
					SetState( NPC_STATE_ALERT );
					return BaseClass::SelectSchedule();
				}
				if ( GetEnemy()->IsAlive() && GetActiveWeapon() &&
					 FClassnameIs( GetActiveWeapon(), "weapon_stunstick" ) )
				{
					if ( !BatonActive() && !IsCurSchedule( SCHED_METROPOLICE_ACTIVATE_BATON ) )
					{
						SetBatonState( true );
						return SCHED_METROPOLICE_ACTIVATE_BATON;
					}

					if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
					{
						if ( gpGlobals->curtime < m_flNextBatonSwing )
							return SCHED_METROPOLICE_FACE_ENEMY;

						m_flNextBatonSwing = gpGlobals->curtime + random->RandomFloat( 1.0f, 1.75f );
						return SCHED_MELEE_ATTACK1;
					}
					if ( HasCondition( COND_METROPOLICE_FACE_ENEMY ) )
						return SCHED_METROPOLICE_FACE_ENEMY;
					return HasCondition( COND_ENEMY_UNREACHABLE ) ? SCHED_STANDOFF : SCHED_CHASE_ENEMY;
				}

				if( HasCondition( COND_NEW_ENEMY ) )
				{
					if( m_pSquad ) 
					{
						if( !( m_spawnflags & METROPOLICE_SF_SIMPLE ) && m_fCanPoint && OccupyStrategySlot( SQUAD_SLOT_POLICE_POINT ) )
						{
							// Flip this to false so that this NPC won't point anymore until
							// he leaves combat state and re-enters.
							m_fCanPoint = false;
							return SCHED_METROPOLICE_POINT;
							break;
						}

						if( CanDeployManhack() && OccupyStrategySlot( SQUAD_SLOT_POLICE_DEPLOY_MANHACK ) )
						{
							return SCHED_METROPOLICE_DEPLOY_MANHACK;
						}
					}
					else
					{
						// Not in a squad.
						if( CanDeployManhack() )
						{
							return SCHED_METROPOLICE_DEPLOY_MANHACK;
							break;
						}
					}
				}

				if( !m_fWeaponDrawn )
				{
					return SCHED_METROPOLICE_DRAW_PISTOL;
				}

				if( HasCondition( COND_CAN_RANGE_ATTACK1 ) )
				{
					if ( CanStitchAirboat() )
					{
						m_LastShootSlot = SQUAD_SLOT_NONE;
						return SelectStitchSchedule();
					}

					// Airboat attackers share the two attack slots with SMGs.
					bool boat = IsEnemyInAnAirboat();
					int first = boat ? SQUAD_SLOT_ATTACK1 : SQUAD_SLOT_POLICE_ATTACK_PISTOL1;
					int second = boat ? SQUAD_SLOT_ATTACK2 : SQUAD_SLOT_POLICE_ATTACK_PISTOL2;
					if ( TryToEnterPistolSlot( first ) || TryToEnterPistolSlot( second ) )
						return SCHED_RANGE_ATTACK1;
					else if( CanDeployManhack() && OccupyStrategySlot( SQUAD_SLOT_POLICE_DEPLOY_MANHACK ) )
					{
						m_LastShootSlot = SQUAD_SLOT_NONE;
						return SCHED_METROPOLICE_DEPLOY_MANHACK;
					}
					else
					{
						m_LastShootSlot = SQUAD_SLOT_NONE;
						return SCHED_METROPOLICE_ADVANCE;
					}
				}
				// If you can't attack, but you can deploy a manhack, do it!
				else if( CanDeployManhack() && OccupyStrategySlot( SQUAD_SLOT_POLICE_DEPLOY_MANHACK ) )
				{
					return SCHED_METROPOLICE_DEPLOY_MANHACK;
				}
				// Don't charge through a squadmate already engaging from a
				// narrow firing lane. Standoff ends as soon as the shot clears.
				if ( HasCondition( COND_WEAPON_BLOCKED_BY_FRIEND ) &&
					 HasCondition( COND_SEE_ENEMY ) && !IsEnemyInAnAirboat() )
					return SCHED_STANDOFF;

				// A covered enemy is a firing-position problem, not a reason to run
				// to the player's current (and potentially inaccessible) origin.
				if ( CanStitchAirboat() && HasCondition( COND_SEE_ENEMY ) )
					return SCHED_ESTABLISH_LINE_OF_FIRE;

				if ( ( HasCondition( COND_ENEMY_OCCLUDED ) || !HasCondition( COND_SEE_ENEMY ) ) &&
					!( GetEnemy()->GetFlags() & FL_NOTARGET ) )
					return SCHED_ESTABLISH_LINE_OF_FIRE;

				if ( IsUnreachable( GetEnemy() ) )
					return SCHED_STANDOFF;

				return SCHED_METROPOLICE_CHASE_ENEMY;
			}
			break;
		}
	}

	return BaseClass::SelectSchedule();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
int CNPC_MetroPolice::SelectFailSchedule( int failedSchedule, int failedTask, AI_TaskFailureCode_t taskFailCode )
{
	if ( failedSchedule == SCHED_METROPOLICE_CHASE_ENEMY )
		return SCHED_ESTABLISH_LINE_OF_FIRE;

	return BaseClass::SelectFailSchedule( failedSchedule, failedTask, taskFailCode );
}

//-----------------------------------------------------------------------------
int CNPC_MetroPolice::TranslateSchedule( int scheduleType )
{
	switch( scheduleType )
	{
	case SCHED_ESTABLISH_LINE_OF_FIRE:
		return SCHED_METROPOLICE_OVERWATCH_LOS;

	case SCHED_FAIL_ESTABLISH_LINE_OF_FIRE:
		return SCHED_STANDOFF;

	case SCHED_CHASE_ENEMY:
		if ( !IsRunningBehavior() && !( GetActiveWeapon() && FClassnameIs( GetActiveWeapon(), "weapon_stunstick" ) ) )
			return SCHED_METROPOLICE_CHASE_ENEMY;
		break;

	case SCHED_WAKE_ANGRY:
		return SCHED_METROPOLICE_WAKE_ANGRY;
		break;

	case SCHED_FAIL_TAKE_COVER:
		return SCHED_RUN_RANDOM;
		break;

	case SCHED_METROPOLICE_OVERWATCH:
		// If asked to go into overwatch, but ammo is very low, reload! (sjb)
		if( Weapon_OwnsThisType( "weapon_pistol" ) )
		{
			if( GetActiveWeapon()->m_iClip1 <= 3 )
			{
				return SCHED_METROPOLICE_RELOAD_WEAPON;
			}
		}

		if( m_pSquad )
		{
			if( m_pSquad->IsLeader( this ) )
			{
				// I'm the leader.
				if( m_pSquad->NumMembers() == 1 )
				{
					// All alone! Hafta do my own pursuing.
					return SCHED_METROPOLICE_ADVANCE;
				}
				else
				{
					// Just shout at the player. Let a cronie advance.
					return SCHED_METROPOLICE_HARASS;
				}
			}
			else
			{
				// Just a cronie. See if I can advance
				if( OccupyStrategySlot( SQUAD_SLOT_POLICE_ADVANCE ) )
				{
					return SCHED_METROPOLICE_ADVANCE;
				}
				else
				{
					// Overwatch.
					return SCHED_METROPOLICE_OVERWATCH;
				}
			}
		}
		else
		{
			// I'm solo, harass.
			return SCHED_METROPOLICE_HARASS;
		}

		break;

	case SCHED_RELOAD:
		return SCHED_METROPOLICE_RELOAD_WEAPON;
		break;

	case SCHED_RANGE_ATTACK1:
		// Give the active behavior a chance to defer this task before
		// replacing the shared schedule with the metropolice animation.
		scheduleType = BaseClass::TranslateSchedule( scheduleType );
		if ( scheduleType == SCHED_RANGE_ATTACK1 && CanStitchAirboat() )
			return SelectStitchSchedule();
		if ( scheduleType == SCHED_RANGE_ATTACK1 && Weapon_OwnsThisType( "weapon_pistol" ) )
			return SCHED_METROPOLICE_RANGE_ATTACK_PISTOL;
		return scheduleType;
	}
	return BaseClass::TranslateSchedule( scheduleType );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pTask - 
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::StartTask( const Task_t *pTask )
{
	switch (pTask->iTask)
	{	
	case TASK_METROPOLICE_RELOAD_FOR_BURST:
		{
			if ( !CanStitchAirboat() )
			{
				TaskFail( FAIL_NO_TARGET );
				break;
			}

			int extra = CountShotsInTime( pTask->flTaskData ) - GetActiveWeapon()->Clip1();
			if ( extra > m_nBurstReloadCount )
			{
				m_nBurstReloadCount = 20;
				Task_t reload = { TASK_RELOAD, 0 };
				BaseClass::StartTask( &reload );
				break;
			}
			if ( extra > 0 )
			{
				GetActiveWeapon()->m_iClip1 += extra;
				m_nBurstReloadCount -= extra;
			}
			TaskComplete();
			break;
		}

	case TASK_METROPOLICE_AIM_STITCH_AT_AIRBOAT:
	case TASK_METROPOLICE_AIM_STITCH_TIGHTLY:
	case TASK_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT:
		if ( !CanStitchAirboat() || GetActiveWeapon()->Clip1() < 2 )
		{
			TaskFail( FAIL_NO_TARGET );
			break;
		}
		if ( pTask->iTask == TASK_METROPOLICE_AIM_STITCH_TIGHTLY )
			AimBurstTightGrouping( pTask->flTaskData );
		else if ( pTask->iTask == TASK_METROPOLICE_AIM_STITCH_AT_AIRBOAT )
			AimBurstAtEnemy( pTask->flTaskData );
		else
			AimBurstAlongSideOfEnemy( pTask->flTaskData );
		TaskComplete();
		break;

	case TASK_METROPOLICE_BURST_ATTACK:
		SetLastAttackTime( gpGlobals->curtime );
		ResetIdealActivity( ACT_RANGE_ATTACK1 );
		break;

	case TASK_METROPOLICE_DIE_INSTANTLY:
		{
			CTakeDamageInfo info;

			info.SetAttacker( this );
			info.SetInflictor( this );
			info.SetDamage( m_iHealth );
			info.SetDamageType( pTask->flTaskData );
			info.SetDamageForce( Vector( 0.1, 0.1, 0.1 ) );

			TakeDamage( info );

			TaskComplete();
		}
		break;

	case TASK_METROPOLICE_RAPPEL:
		if ( !m_hRappelLine )
			m_hRappelLine = Rappel::CreateLine( this );
		Rappel::UpdateSpeed( this );
		break;

	case TASK_METROPOLICE_SPEAK_LOCATE:
		{
			if( !( m_spawnflags & METROPOLICE_SF_NOCHATTER ) )
			{
				EmitSound( "NPC_MetroPolice.LocateSpeech" );
			}
			TaskComplete();
		}
		break;

	case TASK_METROPOLICE_THREATEN_DEPLOY:
		{
			if( !( m_spawnflags & METROPOLICE_SF_NOCHATTER ) )
			{
				EmitSound( "NPC_MetroPolice.DeploySpeech" );
			}
			TaskComplete();
		}
		break;

	case TASK_METROPOLICE_HARASS:
		{
			if( !( m_spawnflags & METROPOLICE_SF_NOCHATTER ) )
			{
				
				if( GetEnemy() && GetEnemy()->GetWaterLevel() > 0 )
				{
					EmitSound( "NPC_MetroPolice.WaterSpeech" );
				}
				else
				{
					EmitSound( "NPC_MetroPolice.HidingSpeech" );
				}
			}

			TaskComplete();
		}
		break;

	case TASK_METROPOLICE_RELOAD_WEAPON:
		m_nBurstReloadCount = 20;
		{
			if (GetActiveWeapon())
			{
				GetActiveWeapon()->WeaponSound( RELOAD_NPC );
				GetActiveWeapon()->m_iClip1 = GetActiveWeapon()->GetMaxClip1(); 
			}

			TaskComplete();
		}
		break;

	case TASK_GET_PATH_TO_ENEMY:
		if ( !IsCurSchedule( SCHED_METROPOLICE_CHASE_ENEMY, false ) || !GetEnemy() )
		{
			BaseClass::StartTask( pTask );
			break;
		}

		// A target across a canal may be in sight but on another island.
		// Try the pursuit once, then look for a firing position on our side.
		if ( IsUnreachable( GetEnemy() ) )
		{
			SetSchedule( SCHED_STANDOFF );
			break;
		}
		{
			// Orange Box TASK_GET_CHASE_PATH_TO_ENEMY follows the last known
			// position once the enemy strays too far from the remembered point.
			const bool chaseLastKnown = pTask->flTaskData > 0 &&
				( GetEnemy()->GetAbsOrigin() - GetEnemyLKP() ).LengthSqr() >= pTask->flTaskData * pTask->flTaskData;
			AI_NavGoal_t goal = chaseLastKnown ? AI_NavGoal_t( GetEnemyLKP() ) : AI_NavGoal_t( GOALTYPE_ENEMY );
			unsigned flags = AIN_NO_PATH_TASK_FAIL | AIN_DISCARD_IF_FAIL;
			if ( chaseLastKnown )
			{
				TranslateEnemyChasePosition( GetEnemy(), goal.dest, goal.tolerance );
				flags |= AIN_CLEAR_TARGET;
			}
			if ( GetNavigator()->SetGoal( goal, flags ) )
			{
				TaskComplete();
			}
			else
			{
				RememberUnreachable( GetEnemy() );
				SetSchedule( SCHED_ESTABLISH_LINE_OF_FIRE );
			}
		}
		break;

	case TASK_GET_PATH_TO_ENEMY_LOS:
	case TASK_GET_PATH_TO_ENEMY_LKP_LOS:
		{
			if ( !GetEnemy() )
			{
				TaskFail( FAIL_NO_ENEMY );
				return;
			}

			float maxRange = 2000.0f;
			float minRange = 0.0f;
			if ( GetActiveWeapon() )
			{
				maxRange = max( GetActiveWeapon()->m_fMaxRange1, GetActiveWeapon()->m_fMaxRange2 );
				minRange = min( GetActiveWeapon()->m_fMinRange1, GetActiveWeapon()->m_fMinRange2 );
			}
			maxRange = min( maxRange, m_flDistTooFar );

			// Check a local sidestep first, even on a ledge without navigation nodes.
			// Use the last known position when the enemy has disappeared behind cover.
			Vector target = pTask->iTask == TASK_GET_PATH_TO_ENEMY_LKP_LOS ? GetEnemyLKP() : GetEnemy()->GetAbsOrigin();
			Vector eye = target + GetEnemy()->GetViewOffset();
			Vector posLos;
			bool found = GetTacticalServices()->FindLateralLos( eye, &posLos );
			if ( found )
			{
				float distance = ( posLos - eye ).Length();
				found = distance > minRange && distance < maxRange;
			}

			if ( !found && GetNavigator()->GetNearestNode() != AIN_NO_NODE )
				found = GetTacticalServices()->FindLos( target, eye, minRange, maxRange, 1.0f, &posLos );

			if ( !found )
			{
				// Hold this position until the enemy is exposed or the situation changes.
				SetSchedule( SCHED_STANDOFF );
				return;
			}

			AI_NavGoal_t goal( posLos, ACT_RUN, AIN_HULL_TOLERANCE );
			if ( GetNavigator()->SetGoal( goal, AIN_CLEAR_TARGET | AIN_NO_PATH_TASK_FAIL | AIN_DISCARD_IF_FAIL ) )
			{
				GetNavigator()->SetArrivalDirection( target - goal.dest );
				TaskComplete();
			}
			else
			{
				SetSchedule( SCHED_STANDOFF );
			}
			break;
		}

	default:
		BaseClass::StartTask( pTask );
		break;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pTask - 
//-----------------------------------------------------------------------------
// Let local steering try first. A squadmate shooting through a narrow
// opening needs space, not another cop trying to occupy the same spot.
bool CNPC_MetroPolice::OnFailedLocalNavigation( AILocalMoveGoal_t *goal, float distClear, AIMoveResult_t *result )
{
	if ( goal->directTrace.fStatus == AIMR_BLOCKED_NPC && goal->directTrace.pObstruction &&
		 GetSquad() && GetEnemy() && !IsEnemyInAnAirboat() &&
		 ( IsCurSchedule( SCHED_METROPOLICE_OVERWATCH_LOS, false ) ||
		   IsCurSchedule( SCHED_METROPOLICE_CHASE_ENEMY, false ) ) )
	{
		CAI_BaseNPC *peer = goal->directTrace.pObstruction->MyNPCPointer();
		if ( peer && peer->IsAlive() && peer->GetSquad() == GetSquad() &&
			 peer->GetEnemy() == GetEnemy() && peer->HasCondition( COND_SEE_ENEMY ) )
		{
			// Change schedules in RunTask, after the navigator leaves its move loop.
			m_bYieldToShooter = true;
			goal->maxDist = distClear;
			goal->flags |= AILMG_CONSUME_INTERVAL;
			*result = AIMR_OK;
			return true;
		}
	}
	return BaseClass::OnFailedLocalNavigation( goal, distClear, result );
}

void CNPC_MetroPolice::RunTask( const Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_WAIT_FOR_MOVEMENT:
		if ( m_bYieldToShooter )
		{
			SetSchedule( SCHED_STANDOFF );
			break;
		}
		BaseClass::RunTask( pTask );
		break;

	case TASK_METROPOLICE_RELOAD_FOR_BURST:
		{
			Task_t reload = { TASK_RELOAD, 0 };
			BaseClass::RunTask( &reload );
			break;
		}

	case TASK_METROPOLICE_BURST_ATTACK:
		if ( !HasBurstTarget() )
		{
			TaskFail( FAIL_NO_TARGET );
			break;
		}
		AutoMovement();
		GetMotor()->SetIdealYawToTargetAndUpdate( m_vecBurstTargetPos );
		if ( IsActivityFinished() )
		{
			if ( m_nBurstShots <= 0 || !GetActiveWeapon()->Clip1() )
			{
				m_nBurstMode = BURST_NOT_ACTIVE;
				TaskComplete();
			}
			else
			{
				SetLastAttackTime( gpGlobals->curtime );
				ResetIdealActivity( ACT_RANGE_ATTACK1 );
			}
		}
		break;

	case TASK_METROPOLICE_RAPPEL:
		if ( m_hRappelLine )
			m_hRappelLine->RelinkBeam();
		if ( GetEnemy() )
			GetMotor()->SetIdealYawToTargetAndUpdate( GetEnemyLKP() );
		if ( !Rappel::HasLanded( this ) )
			return;

		CutRappelLine();
		TaskComplete();
		m_OnRappelTouchdown.FireOutput( this, this );
		break;

	default:
		BaseClass::RunTask( pTask );
		break;
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pevInflictor - 
//			pAttacker - 
//			flDamage - 
//			bitsDamageType - 
// Output : int
//-----------------------------------------------------------------------------
int CNPC_MetroPolice::OnTakeDamage_Alive( const CTakeDamageInfo &inputInfo )
{
	int result = BaseClass::OnTakeDamage_Alive( inputInfo );
	if ( !result || !IsAlive() || m_NPCState == NPC_STATE_SCRIPT || m_hCine ||
		 gpGlobals->curtime < m_flNextFlinchTime )
		return result;

	// Use a gesture so the response blends over the current movement.
	Activity flinch = ACT_GESTURE_SMALL_FLINCH;
	switch ( LastHitGroup() )
	{
	case HITGROUP_HEAD: flinch = (Activity)ACT_GESTURE_FLINCH_HEAD; break;
	case HITGROUP_STOMACH: flinch = (Activity)ACT_GESTURE_FLINCH_STOMACH; break;
	case HITGROUP_LEFTARM: flinch = (Activity)ACT_GESTURE_FLINCH_LEFTARM; break;
	case HITGROUP_RIGHTARM: flinch = (Activity)ACT_GESTURE_FLINCH_RIGHTARM; break;
	}

	int sequence = SelectWeightedSequence( flinch );
	if ( sequence <= 0 && flinch != ACT_GESTURE_SMALL_FLINCH )
		sequence = SelectWeightedSequence( ACT_GESTURE_SMALL_FLINCH );
	if ( sequence > 0 && AddGestureSequence( sequence ) >= 0 )
		m_flNextFlinchTime = gpGlobals->curtime + SequenceDuration( sequence ) + random->RandomFloat( 0.5f, 1.0f );

	return result;
}

//-----------------------------------------------------------------------------
void CNPC_MetroPolice::CutRappelLine()
{
	if ( m_bWaitingToRappel || m_bRappelling )
		RemoveFlag( FL_FLY );
	m_bWaitingToRappel = m_bRappelling = false;
	if ( m_hRappelLine )
	{
		UTIL_Remove( m_hRappelLine );
		m_hRappelLine = NULL;
	}
}

void CNPC_MetroPolice::Event_Killed( const CTakeDamageInfo &info )
{
	CutRappelLine();
	BaseClass::Event_Killed( info );
}

void CNPC_MetroPolice::UpdateOnRemove()
{
	CutRappelLine();
	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool CNPC_MetroPolice::FInAimCone( const Vector &vecSpot )
{
	Vector los = ( vecSpot - GetAbsOrigin() );

	// do this in 2D
	los.z = 0;
	VectorNormalize( los );

	Vector facingDir = BodyDirection2D();

	float flDot = DotProduct( los, facingDir );

	if ( flDot > 0.866 ) //30 degrees
		return true;

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: I want to deploy a manhack. Can I?
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::InputEnableManhackToss( inputdata_t &inputdata )
{
	RemoveSpawnFlags( METROPOLICE_SF_NO_MANHACK_DEPLOY );
}

bool CNPC_MetroPolice::CanDeployManhack( void )
{
	if ( HasSpawnFlags( METROPOLICE_SF_NO_MANHACK_DEPLOY ) )
		return false;

	if( m_hManhack != NULL )
	{
		// Nope, already have one out.
		return false;
	}

	if( m_iManhacks < 1 )
	{
		// Nope, don't have any!
		return false;
	}

	return true;
}
 
//-----------------------------------------------------------------------------
// Purpose: Allows for modification of the interrupt mask for the current schedule.
//			In the most cases the base implementation should be called first.
//-----------------------------------------------------------------------------
void CNPC_MetroPolice::BuildScheduleTestBits( void )
{
	BaseClass::BuildScheduleTestBits();
	if ( IsCurSchedule( SCHED_CHASE_ENEMY ) )
		SetCustomInterruptCondition( COND_METROPOLICE_FACE_ENEMY );
	if ( IsCurSchedule( SCHED_METROPOLICE_FACE_ENEMY ) && gpGlobals->curtime >= m_flNextBatonSwing )
		SetCustomInterruptCondition( COND_CAN_MELEE_ATTACK1 );

	//Always squirm if we're being squashed
	if ( !IsCurSchedule( SCHED_METROPOLICE_BURNING_RUN ) && !IsCurSchedule( SCHED_METROPOLICE_BURNING_STAND ) )
	{
		SetCustomInterruptCondition( COND_METROPOLICE_ON_FIRE );
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
int CNPC_MetroPolice::CalcWeaponProficiency( CBaseCombatWeapon *pWeapon )
{
	if( FClassnameIs( pWeapon, "weapon_pistol" ) )
	{
		return WEAPON_PROFICIENCY_HIGH;
	}

	if( FClassnameIs( pWeapon, "weapon_smg1" ) )
	{
		return WEAPON_PROFICIENCY_VERY_LOW;
	}

	return BaseClass::CalcWeaponProficiency( pWeapon );
}

//-----------------------------------------------------------------------------
//
// Schedules
//
//-----------------------------------------------------------------------------
AI_BEGIN_CUSTOM_NPC( npc_metropolice, CNPC_MetroPolice )

	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_COVERING_FIRE1 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_COVERING_FIRE2 );
	DECLARE_TASK( TASK_METROPOLICE_AIM_STITCH_TIGHTLY );
	DECLARE_TASK( TASK_METROPOLICE_AIM_STITCH_AT_AIRBOAT );
	DECLARE_TASK( TASK_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT );
	DECLARE_TASK( TASK_METROPOLICE_RELOAD_FOR_BURST );
	DECLARE_TASK( TASK_METROPOLICE_BURST_ATTACK );

	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_CHASE_ENEMY );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_HARASS );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_DEPLOY_MANHACK );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_ATTACK_PISTOL1 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_ATTACK_PISTOL2 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_OVERWATCH1 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_OVERWATCH2 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_OVERWATCH3 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_ATTACK_WAND1 );
	DECLARE_SQUADSLOT( SQUAD_SLOT_POLICE_ATTACK_WAND2 );

	DECLARE_ACTIVITY( ACT_METROPOLICE_WALK_TORCH );
	DECLARE_ACTIVITY( ACT_METROPOLICE_IDLE_TORCH );
	DECLARE_ACTIVITY( ACT_METROPOLICE_SURPRISED );
	DECLARE_ACTIVITY( ACT_METROPOLICE_RELOAD_PISTOL );
	DECLARE_ACTIVITY( ACT_METROPOLICE_DRAW_PISTOL );
	DECLARE_ACTIVITY( ACT_METROPOLICE_OVERWATCH );
	DECLARE_ACTIVITY( ACT_METROPOLICE_POINT );
	DECLARE_ACTIVITY( ACT_METROPOLICE_DEPLOY_MANHACK );
	DECLARE_ACTIVITY( ACT_IDLE_ANGRY_MELEE );
	DECLARE_ACTIVITY( ACT_ACTIVATE_BATON );
	DECLARE_ACTIVITY( ACT_MELEE_ATTACK_SWING_GESTURE );
	DECLARE_ACTIVITY( ACT_RUN_PISTOL );
	DECLARE_ACTIVITY( ACT_WALK_PISTOL );
	DECLARE_ACTIVITY( ACT_RUN_AIM_PISTOL );
	DECLARE_ACTIVITY( ACT_WALK_AIM_PISTOL );
	DECLARE_ACTIVITY( ACT_GESTURE_FLINCH_HEAD );
	DECLARE_ACTIVITY( ACT_GESTURE_FLINCH_STOMACH );
	DECLARE_ACTIVITY( ACT_GESTURE_FLINCH_LEFTARM );
	DECLARE_ACTIVITY( ACT_GESTURE_FLINCH_RIGHTARM );

	DECLARE_TASK( TASK_METROPOLICE_RELOAD_WEAPON );
	DECLARE_TASK( TASK_METROPOLICE_HARASS );
	DECLARE_TASK( TASK_METROPOLICE_THREATEN_DEPLOY );
	DECLARE_TASK( TASK_METROPOLICE_SPEAK_LOCATE );
	DECLARE_TASK( TASK_METROPOLICE_RAPPEL );
	DECLARE_TASK( TASK_METROPOLICE_DIE_INSTANTLY );

	DECLARE_CONDITION( COND_METROPOLICE_ZAPPED );
	DECLARE_CONDITION( COND_METROPOLICE_ON_FIRE );
	DECLARE_CONDITION( COND_METROPOLICE_FACE_ENEMY );


//=========================================================
// > SCHED_METROPOLICE_WALK
//=========================================================
DEFINE_SCHEDULE
( 
	SCHED_METROPOLICE_WALK,

	"	Tasks"
	"		TASK_STOP_MOVING					0"
	"		TASK_PLAY_SEQUENCE_FACE_ENEMY		ACTIVITY:ACT_IDLE"
	"	"
	"	Interrupts"
	"		COND_ENEMY_DEAD"
	"		COND_NEW_ENEMY"
	"		COND_CAN_MELEE_ATTACK1"
);


//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_WAKE_ANGRY,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
	"		TASK_FACE_ENEMY					0"
	"	"
	"	Interrupts"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE 
(
	SCHED_METROPOLICE_RELOAD_WEAPON,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_RELOAD"
	"		TASK_METROPOLICE_RELOAD_WEAPON	0"
	"	"
	"	Interrupts"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE 
(
	SCHED_METROPOLICE_OVERWATCH_LOS,

	"	Tasks"
	"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_FAIL_ESTABLISH_LINE_OF_FIRE"
	"		TASK_FACE_ENEMY					0"
	"		TASK_SET_TOLERANCE_DISTANCE		48"
	"		TASK_GET_PATH_TO_ENEMY_LKP_LOS	0"
	"		TASK_RUN_PATH					0"
	"		TASK_WAIT_FOR_MOVEMENT			0"
	"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_COMBAT_FACE"
	"	Interrupts"
	"		COND_CAN_RANGE_ATTACK1"
	"		COND_CAN_MELEE_ATTACK1"
	"		COND_NEW_ENEMY"
	"		COND_ENEMY_DEAD"
	"		COND_LOST_ENEMY"
	"		COND_HEAR_DANGER"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE 
(
	SCHED_METROPOLICE_OVERWATCH,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE_ANGRY_PISTOL"
	"		TASK_FACE_ENEMY					0"
	"		TASK_WAIT_FACE_ENEMY			0.5"
	"		TASK_WAIT_PVS					0"
	"	"
	"	Interrupts"
	"		COND_NEW_ENEMY"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_HARASS,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_FACE_ENEMY					0"
	"		TASK_WAIT_FACE_ENEMY			6"
	"		TASK_METROPOLICE_HARASS			0"
	"		TASK_WAIT_PVS					0"
	"	"
	"	Interrupts"
	"	"
	"		COND_CAN_RANGE_ATTACK1"
	"		COND_NEW_ENEMY"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_ACTIVATE_BATON,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_FACE_ENEMY					0"
	"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_ACTIVATE_BATON"
	"	Interrupts"
	"		COND_ENEMY_DEAD"
);

// Unlike the old SCHED_COMBAT_FACE, give the idle pose time to advance.
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_FACE_ENEMY,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE_ANGRY_MELEE"
	"		TASK_WAIT_FACE_ENEMY			0.2"
	"	Interrupts"
	"		COND_ENEMY_DEAD"
	"		COND_NEW_ENEMY"
	"		COND_HEAVY_DAMAGE"
);

DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_POINT,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_METROPOLICE_SPEAK_LOCATE	0"
	"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_METROPOLICE_POINT"
	"	"
	"	Interrupts"
	"	"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_DRAW_PISTOL,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_METROPOLICE_DRAW_PISTOL"
	"		TASK_WAIT_FACE_ENEMY			0.1"
	"	"
	"	Interrupts"
	"	"
);

//=========================================================
// > ChaseEnemy
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_CHASE_ENEMY,

	"	Tasks"
	"		TASK_STOP_MOVING				0"
	"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_ESTABLISH_LINE_OF_FIRE"
	"		TASK_SET_TOLERANCE_DISTANCE		24"
	"		TASK_GET_PATH_TO_ENEMY			300"
	"		TASK_RUN_PATH					0"
	"		TASK_WAIT_FOR_MOVEMENT			0"
	"		TASK_FACE_ENEMY					0"
	"	"
	"	Interrupts"
	"		COND_NEW_ENEMY"
	"		COND_ENEMY_DEAD"
	"		COND_ENEMY_UNREACHABLE"
	"		COND_CAN_RANGE_ATTACK1"
	"		COND_CAN_MELEE_ATTACK1"
	"		COND_CAN_RANGE_ATTACK2"
	"		COND_CAN_MELEE_ATTACK2"
	"		COND_TOO_CLOSE_TO_ATTACK"
	"		COND_TASK_FAILED"
	"		COND_LOST_ENEMY"
	"		COND_BETTER_WEAPON_AVAILABLE"
	"		COND_HEAR_DANGER"
);

//=========================================================
// The uninterruptible portion of this behavior, whereupon 
// the police actually releases the manhack.
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_DEPLOY_MANHACK,

	"	Tasks"
	"		TASK_METROPOLICE_THREATEN_DEPLOY	0"
	"		TASK_PLAY_SEQUENCE					ACTIVITY:ACT_METROPOLICE_DEPLOY_MANHACK"
	"	"
	"	Interrupts"
	"	"
);

//=========================================================
// The first portion of manhack release behavior. The leader
// is waiting to see if the player shows himself. if not,
// a manhack will be released. This schedule is interruptible
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_WAIT_DEPLOY_MANHACK,

	"	Tasks"
	"		TASK_STOP_MOVING					0"
	"		TASK_WAIT				3"
//	"		TASK_WAIT_FACE_ENEMY				3"
	"		TASK_METROPOLICE_THREATEN_DEPLOY	0"
	"		TASK_WAIT				1"
//	"		TASK_WAIT_FACE_ENEMY				1"
	"		TASK_SET_SCHEDULE					SCHEDULE:SCHED_METROPOLICE_DEPLOY_MANHACK"
	"	"
	"	Interrupts"
	"		COND_SEE_ENEMY"
	"		COND_ENEMY_DEAD"
	"		COND_CAN_RANGE_ATTACK1"
);

//===============================================
//	> RangeAttack1
//===============================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_RANGE_ATTACK_PISTOL,

	"	Tasks"
	"		TASK_STOP_MOVING		0"
	"		TASK_ANNOUNCE_ATTACK	1"	// 1 = primary attack
	"		TASK_FACE_ENEMY			0"
	"		TASK_RANGE_ATTACK1		0"
	"		TASK_WAIT				.1"
	"		TASK_WAIT_RANDOM		.4"
	"		TASK_SET_ACTIVITY		ACTIVITY:ACT_RESET"
	""
	"	Interrupts"
	"		COND_NEW_ENEMY"
	"		COND_ENEMY_DEAD"
	"		COND_LIGHT_DAMAGE"
	"		COND_HEAVY_DAMAGE"
	"		COND_ENEMY_OCCLUDED"
	"		COND_NO_PRIMARY_AMMO"
	"		COND_HEAR_DANGER"
);

//===============================================
//===============================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_RAPPEL_WAIT,

	"	Tasks"
	"		TASK_SET_ACTIVITY				ACTIVITY:ACT_RAPPEL_LOOP"
	"		TASK_WAIT_INDEFINITE			0"
	""
	"	Interrupts"
);

//===============================================
//===============================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_RAPPEL,

	"	Tasks"
	"		TASK_SET_ACTIVITY					ACTIVITY:ACT_RAPPEL_LOOP"
	"		TASK_METROPOLICE_RAPPEL				0"
	"		TASK_SET_SCHEDULE SCHEDULE:SCHED_METROPOLICE_CLEAR_RAPPEL_POINT"
	"	Interrupts"
);

DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_CLEAR_RAPPEL_POINT,
	"	Tasks"
	"		TASK_MOVE_AWAY_PATH 128"
	"		TASK_RUN_PATH 0"
	"		TASK_WAIT_FOR_MOVEMENT 0"
	""
	"	Interrupts"
	""
);

//===============================================
//===============================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_ADVANCE,

	"	Tasks"
	"		TASK_STOP_MOVING					0"
	"		TASK_SET_ACTIVITY					ACTIVITY:ACT_IDLE_ANGRY"
	"		TASK_FACE_ENEMY						0"
	"		TASK_WAIT_FACE_ENEMY				1" // give the guy some time to come out on his own
	"		TASK_WAIT_FACE_ENEMY_RANDOM			3" 
	"		TASK_GET_PATH_TO_ENEMY_LOS			0"
	"		TASK_RUN_PATH						0"
	"		TASK_WAIT_FOR_MOVEMENT				0"
	"		TASK_SET_ACTIVITY					ACTIVITY:ACT_IDLE_ANGRY"
	"		TASK_FACE_ENEMY						0"
	""
	"	Interrupts"
	"		COND_CAN_RANGE_ATTACK1"
	"		COND_ENEMY_DEAD"
	""
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_BURNING_RUN,

	"	Tasks"
	"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_METROPOLICE_BURNING_STAND"
	"		TASK_SET_TOLERANCE_DISTANCE		24"
	"		TASK_GET_PATH_TO_ENEMY			0"
	"		TASK_RUN_PATH_TIMED				10"	
	"		TASK_METROPOLICE_DIE_INSTANTLY	0"
	"	"
	"	Interrupts"
);

//=========================================================
//=========================================================
DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_BURNING_STAND,

	"	Tasks"
	"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE_ON_FIRE"
	"		TASK_WAIT						1.5"
	"		TASK_METROPOLICE_DIE_INSTANTLY	DMG_BURN"
	"		TASK_WAIT						1.0"
	"	"
	"	Interrupts"
);


DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_AIM_STITCH_TIGHTLY,

	"	Tasks"
	"		TASK_STOP_MOVING		0"
	"		TASK_FACE_ENEMY			0"
	"		TASK_ANNOUNCE_ATTACK	1"	// 1 = primary attack
	"		TASK_METROPOLICE_RELOAD_FOR_BURST	1.0"
	"		TASK_METROPOLICE_AIM_STITCH_TIGHTLY	1.0"
	"		TASK_METROPOLICE_BURST_ATTACK		0"
	"		TASK_FACE_ENEMY			0"
	""
	"	Interrupts"
	"		COND_ENEMY_DEAD"
	"		COND_NEW_ENEMY"
	"		COND_LIGHT_DAMAGE"
	"		COND_HEAVY_DAMAGE"
	"		COND_NO_PRIMARY_AMMO"
	"		COND_HEAR_DANGER"
	"		COND_WEAPON_BLOCKED_BY_FRIEND"

);

DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_AIM_STITCH_AT_AIRBOAT,

	"	Tasks"
	"		TASK_STOP_MOVING		0"
	"		TASK_FACE_ENEMY			0"
	"		TASK_ANNOUNCE_ATTACK	1"	// 1 = primary attack
	"		TASK_METROPOLICE_RELOAD_FOR_BURST		2.5"
	"		TASK_METROPOLICE_AIM_STITCH_AT_AIRBOAT	2.5"
	"		TASK_METROPOLICE_BURST_ATTACK		0"
	"		TASK_FACE_ENEMY			0"
	""
	"	Interrupts"
	"		COND_ENEMY_DEAD"
	"		COND_NEW_ENEMY"
	"		COND_LIGHT_DAMAGE"
	"		COND_HEAVY_DAMAGE"
	"		COND_NO_PRIMARY_AMMO"
	"		COND_HEAR_DANGER"
	"		COND_WEAPON_BLOCKED_BY_FRIEND"

);

DEFINE_SCHEDULE
(
	SCHED_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT,

	"	Tasks"
	"		TASK_STOP_MOVING		0"
	"		TASK_FACE_ENEMY			0"
	"		TASK_ANNOUNCE_ATTACK	1"	// 1 = primary attack
	"		TASK_METROPOLICE_RELOAD_FOR_BURST		2.5"
	"		TASK_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT	2.5"
	"		TASK_METROPOLICE_BURST_ATTACK		0"
	"		TASK_FACE_ENEMY			0"
	""
	"	Interrupts"
	"		COND_ENEMY_DEAD"
	"		COND_NEW_ENEMY"
	"		COND_LIGHT_DAMAGE"
	"		COND_HEAVY_DAMAGE"
	"		COND_NO_PRIMARY_AMMO"
	"		COND_HEAR_DANGER"
	"		COND_WEAPON_BLOCKED_BY_FRIEND"

);

AI_END_CUSTOM_NPC()

