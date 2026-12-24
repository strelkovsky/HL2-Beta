//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Father Grigori, a benevolent monk who is the last remaining human
//			in Ravenholm. He keeps to the rooftops and uses a big ole elephant
//			gun to send his zombified former friends to a peaceful death.
//
//=============================================================================

#include "cbase.h"
#include "NPCEvent.h"
#include "ai_baseactor.h"
#include "ai_hull.h"
#include "npc_talker.h"
#include "soundent.h"
#include "ai_navigator.h"
#include "ai_behavior_lead.h"
#include "ai_behavior_follow.h"
#include "ai_behavior_assault.h"
#include "vstdlib/random.h"

static ConVar monk_headshot_freq( "monk_headshot_freq", "2" );

class CNPC_Monk : public CAI_PlayerAlly
{
	typedef CAI_PlayerAlly BaseClass;

public:

	CNPC_Monk() : m_bPerfectAccuracy( false ) {}
	bool CreateBehaviors();
	bool IsJumpLegal( const Vector &start, const Vector &apex, const Vector &end ) const
	{
		// Allow drops off ledges, but avoid jump links across level ground.
		// The fence jumps themselves are scripted by the map.
		return end.z < start.z - StepHeight() && BaseClass::IsJumpLegal( start, apex, end );
	}
	int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_DANGER; }
	Vector GetActualShootTrajectory( const Vector &shootOrigin );
	bool PassesDamageFilter( const CTakeDamageInfo &info )
	{
		CBaseEntity *pAttacker = info.GetAttacker();
		if ( pAttacker && ( pAttacker->ClassMatches( "npc_headcrab_black" ) || pAttacker->ClassMatches( "npc_headcrab_poison" ) ) )
			return false;
		return BaseClass::PassesDamageFilter( info );
	}
	void InputPerfectAccuracyOn( inputdata_t & ) { m_bPerfectAccuracy = true; }
	void InputPerfectAccuracyOff( inputdata_t & ) { m_bPerfectAccuracy = false; }
	void Spawn();
	void Precache();

	void BuildScheduleTestBits( void );
	Class_T	Classify( void );

	float MaxYawSpeed();
	int	TranslateSchedule( int scheduleType );
	int	SelectSchedule ();

	void HandleAnimEvent( animevent_t *pEvent );
	Activity NPC_TranslateActivity( Activity eNewActivity );

	void CheckAmmo();

	void StartTask( const Task_t *pTask );

	DECLARE_DATADESC();

private:

	DEFINE_CUSTOM_AI;
	
	bool m_bPerfectAccuracy;
	CAI_LeadBehavior m_LeadBehavior;
	CAI_AssaultBehavior m_AssaultBehavior;
	CAI_FollowBehavior m_FollowBehavior;
};

BEGIN_DATADESC( CNPC_Monk )
	DEFINE_FIELD( CNPC_Monk, m_bPerfectAccuracy, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CNPC_Monk, FIELD_VOID, "PerfectAccuracyOn", InputPerfectAccuracyOn ),
	DEFINE_INPUTFUNC( CNPC_Monk, FIELD_VOID, "PerfectAccuracyOff", InputPerfectAccuracyOff ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( npc_monk, CNPC_Monk );

bool CNPC_Monk::CreateBehaviors()
{
	AddBehavior( &m_LeadBehavior );
	AddBehavior( &m_AssaultBehavior );
	AddBehavior( &m_FollowBehavior );
	return BaseClass::CreateBehaviors();
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNPC_Monk::BuildScheduleTestBits( void )
{
	// FIXME: we need a way to make scenes non-interruptible
	if ( IsCurSchedule( SCHED_RANGE_ATTACK1 ) || IsCurSchedule( SCHED_SCENE_SEQUENCE ) || IsCurSchedule( SCHED_SCENE_WALK ) )
	{
		ClearCustomInterruptCondition( COND_LIGHT_DAMAGE );
		ClearCustomInterruptCondition( COND_HEAVY_DAMAGE );
		ClearCustomInterruptCondition( COND_NEW_ENEMY );
		ClearCustomInterruptCondition( COND_HEAR_DANGER );
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
Class_T	CNPC_Monk::Classify( void )
{
	return CLASS_PLAYER_ALLY_VITAL;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
Activity CNPC_Monk::NPC_TranslateActivity( Activity eNewActivity )
{
	eNewActivity = BaseClass::NPC_TranslateActivity( eNewActivity );
	if ( ( m_NPCState == NPC_STATE_COMBAT || m_NPCState == NPC_STATE_ALERT ) &&
		 ( gpGlobals->curtime - m_flLastAttackTime < 4 || ( GetEnemy() && !HasCondition( COND_TOO_FAR_TO_ATTACK ) ) ) )
	{
		if ( eNewActivity == ACT_IDLE )
			return ACT_IDLE_ANGRY;
		if ( eNewActivity == ACT_WALK )
			return ACT_WALK_AIM;
		if ( eNewActivity == ACT_RUN )
			return ACT_RUN_AIM;
	}
	return eNewActivity;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNPC_Monk::Precache()
{
	engine->PrecacheModel( "models/Monk.mdl" );
	
	BaseClass::Precache();
}
 

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNPC_Monk::Spawn()
{
	Precache();

	BaseClass::Spawn();

	SetModel( "models/Monk.mdl" );

	SetHullType(HULL_HUMAN);
	SetHullSizeNormal();

	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	SetBloodColor( BLOOD_COLOR_RED );
	m_fEffects			= 0;
	m_iHealth			= 100;
	m_flFieldOfView		= -0.707f;
	m_NPCState			= NPC_STATE_NONE;

	m_HackedGunPos = Vector ( 0, 0, 55 );

	CapabilitiesAdd( bits_CAP_TURN_HEAD | bits_CAP_DOORS_GROUP | bits_CAP_MOVE_GROUND | bits_CAP_MOVE_JUMP );
	CapabilitiesAdd( bits_CAP_USE_WEAPONS | bits_CAP_ANIMATEDFACE | bits_CAP_AIM_GUN | bits_CAP_MOVE_SHOOT );

	NPCInit();
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
Vector CNPC_Monk::GetActualShootTrajectory( const Vector &shootOrigin )
{
	if ( !GetEnemy() || GetEnemy()->Classify() != CLASS_ZOMBIE )
		return BaseClass::GetActualShootTrajectory( shootOrigin );

	const bool headshot = m_bPerfectAccuracy || random->RandomInt( 1, max( 1, monk_headshot_freq.GetInt() ) ) == 1;
	Vector aim = headshot ? GetEnemy()->EyePosition() : GetEnemy()->BodyTarget( shootOrigin );
	Vector direction = aim - shootOrigin;
	VectorNormalize( direction );
	return direction;
}

void CNPC_Monk::HandleAnimEvent( animevent_t *pEvent )
{
	switch ( pEvent->event )
	{
	case NPC_EVENT_LEFTFOOT:
		EmitSound( "NPC_Citizen.FootstepLeft" );
		break;
	case NPC_EVENT_RIGHTFOOT:
		EmitSound( "NPC_Citizen.FootstepRight" );
		break;
	default:
		// Annabelle handles its own firing event and ammunition.
		BaseClass::HandleAnimEvent( pEvent );
		break;
	}
}

float CNPC_Monk::MaxYawSpeed()
{
	if( IsMoving() )
	{
		return 20;
	}

	switch( GetActivity() )
	{
	case ACT_180_LEFT:
		return 30;
		break;

	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 30;
		break;
	default:
		return 15;
		break;
	}
}

//-------------------------------------

int CNPC_Monk::TranslateSchedule( int scheduleType ) 
{
	if ( scheduleType == SCHED_HIDE_AND_RELOAD )
		return SCHED_RELOAD;
	return BaseClass::TranslateSchedule( scheduleType );
}


//-------------------------------------

// NPCs reload their weapon after its clip is empty.  In this branch
// HasPrimaryAmmo also checks reserve ammo, so inspect the clip explicitly.
void CNPC_Monk::CheckAmmo()
{
	CBaseCombatWeapon *pWeapon = GetActiveWeapon();
	if ( !pWeapon || !pWeapon->UsesPrimaryAmmo() )
		return;
	ClearCondition( COND_NO_PRIMARY_AMMO );
	ClearCondition( COND_LOW_PRIMARY_AMMO );
	if ( pWeapon->UsesClipsForAmmo1() && pWeapon->Clip1() <= 0 )
		SetCondition( COND_NO_PRIMARY_AMMO );
	else if ( m_NPCState != NPC_STATE_COMBAT && pWeapon->UsesClipsForAmmo1() && pWeapon->Clip1() < 2 )
		SetCondition( COND_LOW_PRIMARY_AMMO );
}

int CNPC_Monk::SelectSchedule ()
{
	// Match SE2007: behaviours and scripted scenes retain priority.
	if ( !BehaviorSelectSchedule() && HasCondition( COND_NO_PRIMARY_AMMO ) )
		return SCHED_HIDE_AND_RELOAD;
	return BaseClass::SelectSchedule();
}

//-------------------------------------

void CNPC_Monk::StartTask( const Task_t *pTask )
{
	BaseClass::StartTask( pTask );

	// On the cemetery fence the last ground step stops just short of the
	// run mark. TASK_PLANT_ON_SCRIPT aligns the actor exactly before the jump.
	if ( pTask->iTask == TASK_SET_TOLERANCE_DISTANCE && IsCurSchedule( SCHED_SCRIPTED_RUN ) )
		GetNavigator()->SetGoalTolerance( max( GetHullWidth() * 0.5f, pTask->flTaskData ) );
}


//-----------------------------------------------------------------------------
//
// CNPC_Monk Schedules
//
//-----------------------------------------------------------------------------
AI_BEGIN_CUSTOM_NPC( npc_monk, CNPC_Monk )

	DECLARE_USES_SCHEDULE_PROVIDER( CAI_LeadBehavior )
	DECLARE_USES_SCHEDULE_PROVIDER( CAI_AssaultBehavior )
	DECLARE_USES_SCHEDULE_PROVIDER( CAI_FollowBehavior )

AI_END_CUSTOM_NPC()
