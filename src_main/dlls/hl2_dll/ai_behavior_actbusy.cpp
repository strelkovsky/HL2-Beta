// Act-busy behavior and queue, adapted from SE2007.
#include "cbase.h"
#include "ai_behavior_actbusy.h"
#include "ai_actbusy_data.h"
#include "ai_navigator.h"
#include "ai_motor.h"
#include "ai_schedule.h"
#include "activitylist.h"
#include <cmath>
#include "util_shared.h"
#include "saverestore_utlvector.h"
#include "tier0/memdbgon.h"

BEGIN_DATADESC( CAI_ActBusyBehavior )
 DEFINE_FIELD( CAI_ActBusyBehavior, m_hGoal, FIELD_EHANDLE ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_hHint, FIELD_EHANDLE ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_hPendingHint, FIELD_EHANDLE ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_hRetryHint, FIELD_EHANDLE ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_flRetryAt, FIELD_TIME ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_flForcedMaxTime, FIELD_FLOAT ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_flEndBusyAt, FIELD_TIME ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_ForcedActivity, FIELD_INTEGER ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_iszForcedMoveSequence, FIELD_STRING ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bEntering, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bExiting, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bAddedFly, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bTeleportToBusy, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_flNextExitCheck, FIELD_TIME ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bEnabled, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bMoving, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bBusy, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_flRange, FIELD_FLOAT ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bVisibleOnly, FIELD_BOOLEAN ),
 DEFINE_FIELD( CAI_ActBusyBehavior, m_bTriedImmediateRepath, FIELD_BOOLEAN ),
END_DATADESC()

CAI_ActBusyBehavior::CAI_ActBusyBehavior() : m_bEnabled(false), m_bMoving(false), m_bBusy(false), m_bEntering(false), m_bExiting(false), m_bAddedFly(false), m_bTeleportToBusy(false), m_flRange(0), m_flNextExitCheck(0), m_flRetryAt(0), m_flForcedMaxTime(-1), m_flEndBusyAt(0), m_ForcedActivity(ACT_INVALID), m_iszForcedMoveSequence(NULL_STRING), m_bVisibleOnly(false), m_bTriedImmediateRepath(false) {}

bool CAI_ActBusyBehavior::CanSelectSchedule() { return (m_bEnabled || m_bEntering || m_bExiting) && m_hGoal && m_hHint; }

void CAI_ActBusyBehavior::EndScheduleSelection()
{
 CAI_ActBusyGoal *goal=m_hGoal; bool wasBusy=m_bBusy, hadHint=m_hHint != NULL;
 if ( m_hPendingHint && m_hPendingHint->IsLockedBy(GetOuter()) ) m_hPendingHint->Unlock();
 m_hPendingHint=NULL; m_bEntering=false; m_bExiting=false;
 ReleaseHint();
 if ( !m_hRetryHint ) { ClearForcedMove(); m_bTeleportToBusy=false; m_flForcedMaxTime=-1; m_flEndBusyAt=0; }
 if ( goal && hadHint )
 {
  if ( wasBusy ) goal->NPCFinishedBusy(GetOuter());
  else goal->NPCAbortedMoveTo(GetOuter());
 }
 BaseClass::EndScheduleSelection();
}

void CAI_ActBusyBehavior::Enable( CAI_ActBusyGoal *goal, float range, bool visibleOnly )
{
 m_hGoal = goal; m_flRange = range; m_bVisibleOnly = visibleOnly; m_bEnabled = true;
 CAI_Hint *best = NULL; float bestDist = range > 0 ? range * range : FLT_MAX;
 for ( CAI_Hint *hint = CAI_Hint::m_pAllHints; hint; hint = hint->m_pNextHint )
 {
  if ( hint->HintType() != HINT_WORLD_WORK_POSITION || hint->IsLocked() || hint->HintActivityName() == NULL_STRING ) continue;
  if ( g_ActBusyAnimDataSystem.FindBusyAnim( ACT_INVALID, STRING(hint->HintActivityName()) ) < 0 ) continue;
  float dist = (hint->GetAbsOrigin() - GetOuter()->GetAbsOrigin()).LengthSqr();
  if ( dist >= bestDist || ( visibleOnly && !GetOuter()->FVisible( hint ) ) ) continue;
  best = hint; bestDist = dist;
 }
 if ( best ) ForceActBusy( goal, best );
}

void CAI_ActBusyBehavior::ReleaseHint()
{
 if ( m_bAddedFly ) { GetOuter()->RemoveFlag( FL_FLY ); m_bAddedFly=false; }
 CAI_Hint *hint = m_hHint;
 if ( hint )
 {
  if ( m_bBusy ) hint->NPCStoppedUsing( GetOuter() );
  if ( hint->IsLockedBy( GetOuter() ) ) hint->Unlock();
  if ( GetOuter()->GetHintNode() == hint ) GetOuter()->SetHintNode( NULL );
 }
 m_hHint = NULL; m_bMoving = false; m_bBusy = false;
}

void CAI_ActBusyBehavior::Disable()
{
 m_hRetryHint=NULL; m_flEndBusyAt=0; m_flForcedMaxTime=-1; m_bTeleportToBusy=false; ClearForcedMove();
 if ( m_hPendingHint && m_hPendingHint->IsLockedBy(GetOuter()) ) m_hPendingHint->Unlock();
 m_hPendingHint = NULL;
 if ( m_bEntering || m_bExiting ) { m_bEnabled = false; return; }
 if ( m_bBusy && HasAnimation( BA_EXIT ) )
 {
  m_bEnabled = false; m_bExiting = true;
  GetOuter()->ClearSchedule(); NotifyChangeBehaviorStatus(); return;
 }
 CAI_ActBusyGoal *goal = m_hGoal; bool hadHint = m_hHint != NULL;
 ReleaseHint(); m_bEnabled = false; m_hGoal = NULL;
 NotifyChangeBehaviorStatus();
 if ( goal && hadHint ) goal->NPCFinishedBusy( GetOuter() );
}

bool CAI_ActBusyBehavior::ForceActBusy( CAI_ActBusyGoal *goal, CAI_Hint *hint )
{
 if ( !goal || !hint || (hint->IsLocked() && !hint->IsLockedBy(GetOuter())) ) return false;
 if ( m_hRetryHint && m_hRetryHint != hint ) m_hRetryHint=NULL;
 if ( m_hHint && m_hHint != hint && (m_bEntering || m_bBusy) && (m_bEntering || HasAnimation( BA_EXIT )) )
 {
  if ( !hint->Lock( GetOuter() ) ) return false;
  if ( m_hPendingHint && m_hPendingHint != hint && m_hPendingHint->IsLockedBy(GetOuter()) ) m_hPendingHint->Unlock();
  m_hPendingHint = hint;
  if ( !m_bEntering ) { m_bExiting = true; GetOuter()->ClearSchedule(); NotifyChangeBehaviorStatus(); }
  return true;
 }
 if ( m_hHint != hint ) ReleaseHint();
 if ( !hint->Lock( GetOuter() ) ) return false;
 m_hGoal = goal; m_hHint = hint; m_bEnabled = true; m_bMoving = true; m_bBusy = false;
 GetOuter()->SetHintNode( hint );
 goal->NPCMovingToBusy( GetOuter() );
 GetOuter()->ClearSchedule();
 NotifyChangeBehaviorStatus();
 return true;
}

void CAI_ActBusyBehavior::ClearForcedMove()
{
 if ( m_iszForcedMoveSequence != NULL_STRING && GetOuter()->m_iszSceneCustomMoveSeq == m_iszForcedMoveSequence )
  GetOuter()->m_iszSceneCustomMoveSeq=NULL_STRING;
 m_iszForcedMoveSequence=NULL_STRING; m_ForcedActivity=ACT_INVALID;
}
void CAI_ActBusyBehavior::ConfigureForcedAction( Activity movement, string_t moveSequence, float maxTime, bool teleport )
{
 ClearForcedMove(); m_ForcedActivity=movement; m_iszForcedMoveSequence=moveSequence; m_flForcedMaxTime=maxTime; m_bTeleportToBusy=teleport;
 if ( moveSequence != NULL_STRING ) GetOuter()->m_iszSceneCustomMoveSeq=moveSequence;
}

void CAI_ActBusyBehavior::TrackForcedHint( CAI_Hint *hint )
{
 m_hRetryHint=hint; m_flRetryAt=gpGlobals->curtime+2.0f; m_bTriedImmediateRepath=false;
}
bool CAI_ActBusyBehavior::RetryForcedHint( CAI_ActBusyGoal *goal )
{
 if ( !m_bEnabled || !m_hRetryHint || m_hGoal != goal || !GetOuter()->IsAlive() ) return false;
 if ( !m_hHint && gpGlobals->curtime >= m_flRetryAt )
 {
  m_flRetryAt=gpGlobals->curtime+2.0f;
  ForceActBusy(goal,m_hRetryHint);
 }
 return m_hRetryHint != NULL;
}

int CAI_ActBusyBehavior::SelectSchedule()
{
 if ( !CanSelectSchedule() ) return SCHED_NONE;
 return m_bExiting ? SCHED_ACTBUSY_EXIT : (m_bBusy ? SCHED_ACTBUSY_WAIT : (m_bTeleportToBusy ? SCHED_ACTBUSY_TELEPORT : SCHED_ACTBUSY_MOVE));
}

// Match SE2007's act-busy checks while leaving stationary world geometry alone.
class CActBusyCharacterFilter : public CTraceFilterSimple
{
public:
 CActBusyCharacterFilter( const CBaseEntity *ignore ) : CTraceFilterSimple( ignore, COLLISION_GROUP_NONE ) {}
 TraceType_t GetTraceType() const { return TRACE_ENTITIES_ONLY; }
 bool ShouldHitEntity( IHandleEntity *handle, int mask )
 {
  if ( !CTraceFilterSimple::ShouldHitEntity(handle,mask) ) return false;
  CBaseEntity *entity = static_cast<CBaseEntity *>(static_cast<IServerEntity *>(handle));
  return entity && (entity->IsPlayer() || entity->MyNPCPointer());
 }
};
bool CAI_ActBusyBehavior::ValidatePosition()
{
 if ( !m_hHint || m_hHint->IsDisabled() || !m_hHint->IsLockedBy(GetOuter()) ) return false;
 return (m_hHint->GetAbsOrigin()-GetOuter()->GetAbsOrigin()).Length() <= 16.0f && GetOuter()->FacingIdeal();
}
bool CAI_ActBusyBehavior::ExitSpaceClear()
{
 CActBusyCharacterFilter filter(GetOuter()); trace_t trace;
 const Vector origin=GetOuter()->GetAbsOrigin();
 UTIL_TraceHull(origin,origin,GetOuter()->GetHullMins(),GetOuter()->GetHullMaxs(),MASK_NPCSOLID,&filter,&trace);
 return !trace.startsolid && !trace.allsolid;
}
void CAI_ActBusyBehavior::BeginAnimationCollision()
{
 if ( !m_hHint ) return;
 int index=g_ActBusyAnimDataSystem.FindBusyAnim(ACT_INVALID,STRING(m_hHint->HintActivityName()));
 const busyanim_t *item=g_ActBusyAnimDataSystem.GetBusyAnim(index);
 if ( item && !item->bUseAutomovement && !(GetOuter()->GetFlags() & FL_FLY) )
 {
  GetOuter()->AddFlag(FL_FLY); m_bAddedFly=true;
  GetOuter()->SetGroundEntity(NULL);
 }
}
bool CAI_ActBusyBehavior::HasAnimation( int part )
{
 if ( !m_hHint || part < 0 || part >= BA_MAX_ANIMS ) return false;
 int index = g_ActBusyAnimDataSystem.FindBusyAnim( ACT_INVALID, STRING(m_hHint->HintActivityName()) );
 const busyanim_t *item = g_ActBusyAnimDataSystem.GetBusyAnim( index );
 if ( !item ) return false;
 if ( item->iszSequences[part] != NULL_STRING ) return GetOuter()->LookupSequence( STRING(item->iszSequences[part]) ) >= 0;
 return item->iActivities[part] != ACT_INVALID && GetOuter()->HaveSequenceForActivity( item->iActivities[part] );
}
bool CAI_ActBusyBehavior::PlayAnimation( int part )
{
 if ( !HasAnimation(part) ) return false;
 int index = g_ActBusyAnimDataSystem.FindBusyAnim( ACT_INVALID, STRING(m_hHint->HintActivityName()) );
 const busyanim_t *item = g_ActBusyAnimDataSystem.GetBusyAnim( index );
 if ( item->iszSequences[part] != NULL_STRING )
 {
  GetOuter()->SetSequenceByName( const_cast<char *>(STRING(item->iszSequences[part])) );
  GetOuter()->SetIdealActivity( ACT_DO_NOT_DISTURB );
 }
 else GetOuter()->SetIdealActivity( item->iActivities[part] );
 if ( item->iszSounds[part] != NULL_STRING ) GetOuter()->EmitSound( STRING(item->iszSounds[part]) );
 return true;
}
void CAI_ActBusyBehavior::FinishExit()
{
 CAI_ActBusyGoal *goal=m_hGoal; CAI_Hint *next=m_hPendingHint;
 m_hPendingHint=NULL; m_bEntering=false; m_bExiting=false;
 bool hadHint=m_hHint != NULL; ReleaseHint();
 const bool continuing = next && goal && m_bEnabled;
 if ( !continuing )
 {
  if ( next && next->IsLockedBy(GetOuter()) ) next->Unlock();
  if ( !m_bEnabled ) m_hGoal=NULL;
  NotifyChangeBehaviorStatus();
 }
 if ( goal && hadHint ) goal->NPCFinishedBusy(GetOuter());
 if ( continuing && !ForceActBusy(goal,next) && next->IsLockedBy(GetOuter()) ) next->Unlock();
}

void CAI_ActBusyBehavior::StartTask( const Task_t *task )
{
 switch ( task->iTask )
 {
 case TASK_ACTBUSY_TELEPORT:
  if ( !m_hHint || m_hHint->IsDisabled() || !m_hHint->IsLockedBy(GetOuter()) ) { TaskFail(FAIL_NO_HINT_NODE); break; }
  {
   Vector position=m_hHint->GetAbsOrigin();
   QAngle angles=m_hHint->GetAbsAngles();
   // Preserve the map-authored position until the entry animation takes over.
   BeginAnimationCollision();
   GetOuter()->Teleport(&position,&angles,NULL);
   GetOuter()->GetMotor()->SetIdealYaw(angles.y);
   TaskComplete();
  }
  break;
 case TASK_ACTBUSY_PATH:
  if ( !m_hHint ) { TaskFail( FAIL_NO_HINT_NODE ); break; }
  { Vector position; m_hHint->GetPosition( GetOuter(), &position );
    AI_NavGoal_t navGoal( position, ACT_WALK, 4.0f );
    if ( GetNavigator()->SetGoal( navGoal ) )
    {
     GetNavigator()->SetArrivalDirection( m_hHint->GetAbsAngles() );
     TaskComplete();
    }
    else
     TaskFail( FAIL_NO_ROUTE );
  }
  break;
 case TASK_ACTBUSY_WALK:
  if ( m_ForcedActivity != ACT_INVALID && m_ForcedActivity != ACT_RESET )
  { GetNavigator()->SetMovementActivity(m_ForcedActivity); TaskComplete(); }
  else ChainStartTask(TASK_WALK_PATH);
  break;
 case TASK_ACTBUSY_ENTRY:
  if ( !ValidatePosition() ) { TaskFail( FAIL_NO_HINT_NODE ); break; }
  BeginAnimationCollision();
  m_bEntering = PlayAnimation( BA_ENTRY );
  if ( !m_bEntering ) TaskComplete();
  break;
 case TASK_ACTBUSY_VERIFY_EXIT:
  if ( !HasAnimation( BA_EXIT ) || ExitSpaceClear() ) TaskComplete();
  else m_flNextExitCheck=gpGlobals->curtime+1.0f;
  break;
 case TASK_ACTBUSY_EXIT:
  if ( !PlayAnimation( BA_EXIT ) ) { TaskComplete(); FinishExit(); }
  break;
 case TASK_ACTBUSY_START:
  if ( !m_hHint || !PlayAnimation( BA_BUSY ) ) { TaskFail( FAIL_NO_HINT_NODE ); break; }
  m_bMoving = false; m_bBusy = true; m_hRetryHint=NULL; m_bTeleportToBusy=false;
  {
   int index=g_ActBusyAnimDataSystem.FindBusyAnim(ACT_INVALID,STRING(m_hHint->HintActivityName()));
   const busyanim_t *item=g_ActBusyAnimDataSystem.GetBusyAnim(index);
   float minTime=item ? item->flMinTime : 0.0f, maxTime=item ? item->flMaxTime : 0.0f;
   if ( m_flForcedMaxTime >= 0 ) maxTime=m_flForcedMaxTime;
   m_flEndBusyAt=0;
   if ( maxTime > 0 && !dynamic_cast<CAI_ActBusyQueueGoal *>(m_hGoal.Get()) )
   {
    if ( minTime < 0 ) minTime=0;
    if ( minTime > maxTime ) minTime=maxTime;
    m_flEndBusyAt=gpGlobals->curtime+random->RandomFloat(minTime,maxTime);
   }
   m_flForcedMaxTime=-1; ClearForcedMove();
  }
  m_hHint->NPCStartedUsing( GetOuter() );
  if ( m_hGoal ) m_hGoal->NPCStartedBusy( GetOuter() );
  TaskComplete();
  break;
 case TASK_ACTBUSY_WAIT:
  break;
 default: BaseClass::StartTask( task ); break;
 }
}
void CAI_ActBusyBehavior::RunTask( const Task_t *task )
{
 if ( task->iTask == TASK_ACTBUSY_WAIT )
 {
  if ( m_flEndBusyAt > 0 && gpGlobals->curtime >= m_flEndBusyAt )
  { TaskComplete(); Disable(); }
  return;
 }
 if ( task->iTask == TASK_ACTBUSY_VERIFY_EXIT )
 {
  if ( gpGlobals->curtime >= m_flNextExitCheck )
  {
   if ( ExitSpaceClear() ) TaskComplete();
   else m_flNextExitCheck=gpGlobals->curtime+1.0f;
  }
  return;
 }
 if ( task->iTask == TASK_ACTBUSY_ENTRY || task->iTask == TASK_ACTBUSY_EXIT )
 {
  GetOuter()->AutoMovement();
  if ( GetOuter()->IsSequenceFinished() )
  {
   TaskComplete();
   if ( task->iTask == TASK_ACTBUSY_EXIT ) FinishExit();
   else
   {
    m_bEntering=false;
    if ( !m_bEnabled || m_hPendingHint ) { m_bExiting=true; GetOuter()->ClearSchedule(); NotifyChangeBehaviorStatus(); }
   }
  }
  return;
 }
 BaseClass::RunTask( task );
}
int CAI_ActBusyBehavior::SelectFailSchedule( int failedSchedule, int failedTask, AI_TaskFailureCode_t code )
{
 // A door can invalidate the first route just after opening. Retry once from
 // the NPC's new position before abandoning the forced act-busy goal. A real
 // obstruction still follows the normal delayed recovery path.
 if (code==FAIL_NO_ROUTE && m_hRetryHint && m_hHint && !m_bTriedImmediateRepath)
 {
  m_bTriedImmediateRepath=true;
  return SCHED_ACTBUSY_MOVE;
 }
 CAI_ActBusyGoal *goal = m_hGoal;
 if ( m_hRetryHint ) m_flRetryAt=gpGlobals->curtime+2.0f;
 if ( m_hPendingHint && m_hPendingHint->IsLockedBy(GetOuter()) ) m_hPendingHint->Unlock();
 m_hPendingHint=NULL; m_bEntering=false; m_bExiting=false;
 ReleaseHint();
 if ( goal ) goal->NPCAbortedMoveTo( GetOuter() );
 return BaseClass::SelectFailSchedule( failedSchedule, failedTask, code );
}

AI_BEGIN_CUSTOM_SCHEDULE_PROVIDER( CAI_ActBusyBehavior )
 DECLARE_TASK( TASK_ACTBUSY_PATH )
 DECLARE_TASK( TASK_ACTBUSY_TELEPORT )
 DECLARE_TASK( TASK_ACTBUSY_WALK )
 DECLARE_TASK( TASK_ACTBUSY_WAIT )
 DECLARE_TASK( TASK_ACTBUSY_ENTRY )
 DECLARE_TASK( TASK_ACTBUSY_VERIFY_EXIT )
 DECLARE_TASK( TASK_ACTBUSY_EXIT )
 DECLARE_TASK( TASK_ACTBUSY_START )
 DEFINE_SCHEDULE( SCHED_ACTBUSY_MOVE,
  " Tasks"
  "  TASK_STOP_MOVING 0"
  "  TASK_ACTBUSY_PATH 0"
  "  TASK_ACTBUSY_WALK 0"
  "  TASK_WAIT_FOR_MOVEMENT 0"
  "  TASK_STOP_MOVING 0"
  "  TASK_FACE_HINTNODE 0"
  "  TASK_ACTBUSY_ENTRY 0"
  "  TASK_ACTBUSY_START 0"
  "  TASK_SET_SCHEDULE SCHEDULE:SCHED_ACTBUSY_WAIT"
  " Interrupts"
  "  COND_NEW_ENEMY"
  "  COND_HEAVY_DAMAGE"
 )
 DEFINE_SCHEDULE( SCHED_ACTBUSY_TELEPORT,
  " Tasks"
  "  TASK_STOP_MOVING 0"
  "  TASK_ACTBUSY_TELEPORT 0"
  "  TASK_ACTBUSY_ENTRY 0"
  "  TASK_ACTBUSY_START 0"
  "  TASK_SET_SCHEDULE SCHEDULE:SCHED_ACTBUSY_WAIT"
  " Interrupts"
  "  COND_NEW_ENEMY"
  "  COND_HEAVY_DAMAGE"
 )
 DEFINE_SCHEDULE( SCHED_ACTBUSY_EXIT,
  " Tasks"
  "  TASK_ACTBUSY_VERIFY_EXIT 0"
  "  TASK_ACTBUSY_EXIT 0"
  " Interrupts"
 )
 DEFINE_SCHEDULE( SCHED_ACTBUSY_WAIT,
  " Tasks"
  "  TASK_ACTBUSY_WAIT 0"
  " Interrupts"
  "  COND_NEW_ENEMY"
  "  COND_HEAVY_DAMAGE"
 )
AI_END_CUSTOM_SCHEDULE_PROVIDER()

LINK_ENTITY_TO_CLASS( ai_goal_actbusy, CAI_ActBusyGoal );
BEGIN_DATADESC( CAI_ActBusyGoal )
 DEFINE_KEYFIELD( CAI_ActBusyGoal, m_flBusySearchRange, FIELD_FLOAT, "busysearchrange" ),
 DEFINE_KEYFIELD( CAI_ActBusyGoal, m_bVisibleOnly, FIELD_BOOLEAN, "visibleonly" ),
 DEFINE_INPUTFUNC( CAI_ActBusyGoal, FIELD_FLOAT, "SetBusySearchRange", InputSetBusySearchRange ),
 DEFINE_INPUTFUNC( CAI_ActBusyGoal, FIELD_STRING, "ForceNPCToActBusy", InputForceNPCToActBusy ),
 DEFINE_UTLVECTOR( CAI_ActBusyGoal, m_ForcedActors, FIELD_EHANDLE ),
 DEFINE_THINKFUNC( CAI_ActBusyGoal, RetryForcedActors ),
 DEFINE_OUTPUT( CAI_ActBusyGoal, m_OnNPCStartedBusy, "OnNPCStartedBusy" ),
 DEFINE_OUTPUT( CAI_ActBusyGoal, m_OnNPCFinishedBusy, "OnNPCFinishedBusy" ),
 DEFINE_OUTPUT( CAI_ActBusyGoal, m_OnNPCLeft, "OnNPCLeft" ),
END_DATADESC()
CAI_ActBusyGoal::CAI_ActBusyGoal() : m_flBusySearchRange(0), m_bVisibleOnly(false) {}
void CAI_ActBusyGoal::Spawn() { BaseClass::Spawn(); RegisterThinkContext("ActBusyForcedRetry"); }
void CAI_ActBusyGoal::RetryForcedActors()
{
 for ( int i=m_ForcedActors.Count()-1; i>=0; --i )
 {
  CBaseEntity *entity=m_ForcedActors[i]; CAI_BaseNPC *npc=entity ? entity->MyNPCPointer() : NULL;
  CAI_ActBusyBehavior *behavior=NULL;
  if ( !npc || !npc->GetBehavior(&behavior) || !behavior->RetryForcedHint(this) ) m_ForcedActors.FastRemove(i);
 }
 if ( m_ForcedActors.Count() ) SetContextThink(&CAI_ActBusyGoal::RetryForcedActors,gpGlobals->curtime+2.0f,"ActBusyForcedRetry");
}

void CAI_ActBusyGoal::EnableGoal( CAI_BaseNPC *npc ) { CAI_ActBusyBehavior *behavior = NULL; if ( npc && npc->GetBehavior(&behavior) && !behavior->IsEnabled() ) behavior->Enable(this,m_flBusySearchRange,m_bVisibleOnly); }
bool CAI_ActBusyBehavior::IsEnabledFor( CAI_ActBusyGoal *goal ) const
{
 return m_bEnabled && m_hGoal.Get() == goal;
}

void CAI_ActBusyGoal::DisableGoal( CAI_BaseNPC *npc )
{
 CAI_ActBusyBehavior *behavior = NULL;
 if ( npc && npc->GetBehavior(&behavior) && behavior->IsEnabledFor(this) )
  behavior->Disable();
}

void CAI_ActBusyGoal::InputDeactivate( inputdata_t &input )
{
 BaseClass::InputDeactivate(input);
 // ForceNPCToActBusy can assign a newly spawned actor without activating the goal.
 // Resolve those actors too, but leave any later assignment by a different goal alone.
 UpdateActors();
 const CUtlVector<AIHANDLE> &actors = AccessActors();
 for ( int i = 0; i < actors.Count(); ++i )
  DisableGoal( actors[i] );
}

void CAI_ActBusyGoal::NPCMovingToBusy( CAI_BaseNPC *npc ) {}
void CAI_ActBusyGoal::NPCStartedBusy( CAI_BaseNPC *npc ) { m_OnNPCStartedBusy.Set(npc,npc,this); }
void CAI_ActBusyGoal::NPCFinishedBusy( CAI_BaseNPC *npc ) { m_OnNPCFinishedBusy.Set(npc,npc,this); }
void CAI_ActBusyGoal::NPCAbortedMoveTo( CAI_BaseNPC *npc ) {}
void CAI_ActBusyGoal::InputSetBusySearchRange( inputdata_t &input ) { m_flBusySearchRange = input.value.Float(); }

void CAI_ActBusyGoal::InputForceNPCToActBusy( inputdata_t &input )
{
 // Release maps pass an actor, an optional hint name, and optional flags/time.
 char args[512]; Q_strncpy(args,input.value.String(),sizeof(args));
 char *actorName=strtok(args," \t");
 if ( !actorName || !*actorName ) { Warning("ai_goal_actbusy %s: missing actor in ForceNPCToActBusy\n",GetDebugName()); return; }
 CBaseEntity *entity=gEntList.FindEntityByName(NULL,actorName,input.pActivator);
 CAI_BaseNPC *npc=entity ? entity->MyNPCPointer() : NULL;
 CAI_ActBusyBehavior *behavior=NULL;
 if ( !npc || !npc->GetBehavior(&behavior) )
 { Warning("ai_goal_actbusy %s: actor %s does not support act-busy\n",GetDebugName(),actorName); return; }
 CAI_Hint *hint=NULL; bool teleport=false; bool hintSpecified=false;
 Activity movement=ACT_INVALID; string_t moveSequence=NULL_STRING; float maxTime=-1.0f;
 for ( char *token=strtok(NULL," \t"); token; token=strtok(NULL," \t") )
 {
  if ( !Q_stricmp(token,"teleport") ) { teleport=true; continue; }
  if ( !Q_stricmp(token,"nearest") ) continue;
  if ( token[0]=='$' )
  {
   const char *name=token+1;
   int activity=ActivityList_IndexForName(name);
   if ( activity != ACT_INVALID ) { movement=(Activity)activity; moveSequence=NULL_STRING; }
   else if ( *name && npc->LookupSequence(name) >= 0 )
   { movement=ACT_SCRIPT_CUSTOM_MOVE; moveSequence=AllocPooledString(name); }
   else { Warning("ai_goal_actbusy %s: unknown movement %s for %s\n",GetDebugName(),name,actorName); return; }
   continue;
  }
  if ( !Q_strnicmp(token,"see:",4) )
  { DevWarning(1,"ai_goal_actbusy %s: unsupported option %s\n",GetDebugName(),token); continue; }
  char *end=NULL; double duration=strtod(token,&end);
  if ( end && *end=='\0' && end!=token )
  {
   if ( !std::isfinite(duration) || duration < -1.0 || (duration < 0 && duration != -1.0) || duration > FLT_MAX )
   { Warning("ai_goal_actbusy %s: invalid duration %s\n",GetDebugName(),token); return; }
   maxTime=(float)duration;
   continue;
  }
  if ( hintSpecified ) { DevWarning(1,"ai_goal_actbusy %s: ignoring argument %s\n",GetDebugName(),token); continue; }
  hintSpecified=true;
  CBaseEntity *target=gEntList.FindEntityByName(NULL,token,input.pActivator);
  hint=dynamic_cast<CAI_Hint *>(target);
  if ( !hint ) { Warning("ai_goal_actbusy %s: hint %s not found\n",GetDebugName(),token); return; }
 }
 if ( !hint ) { behavior->Enable(this,m_flBusySearchRange,m_bVisibleOnly); behavior->ConfigureForcedAction(movement,moveSequence,maxTime,teleport); return; }
 if ( !behavior->ForceActBusy(this,hint) )
 { DevWarning(1,"ai_goal_actbusy %s: unable to assign hint to %s\n",GetDebugName(),actorName); return; }
 behavior->ConfigureForcedAction(movement,moveSequence,maxTime,teleport);
 behavior->TrackForcedHint(hint);
 EHANDLE actorHandle=npc;
 if ( m_ForcedActors.Find(actorHandle)==m_ForcedActors.InvalidIndex() ) m_ForcedActors.AddToTail(actorHandle);
 SetContextThink(&CAI_ActBusyGoal::RetryForcedActors,gpGlobals->curtime+2.0f,"ActBusyForcedRetry");
}


LINK_ENTITY_TO_CLASS( ai_goal_actbusy_queue, CAI_ActBusyQueueGoal );
BEGIN_DATADESC( CAI_ActBusyQueueGoal )
 DEFINE_FIELD( CAI_ActBusyQueueGoal, m_iCurrentQueueCount, FIELD_INTEGER ),
 DEFINE_ARRAY( CAI_ActBusyQueueGoal, m_hNodes, FIELD_EHANDLE, MAX_ACTBUSY_QUEUE_NODES ),
 DEFINE_ARRAY( CAI_ActBusyQueueGoal, m_bPlayerBlockedNodes, FIELD_BOOLEAN, MAX_ACTBUSY_QUEUE_NODES ),
 DEFINE_FIELD( CAI_ActBusyQueueGoal, m_hExitNode, FIELD_EHANDLE ),
 DEFINE_FIELD( CAI_ActBusyQueueGoal, m_hExitingNPC, FIELD_EHANDLE ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_bForceReachFront, FIELD_BOOLEAN, "mustreachfront" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[0], FIELD_STRING, "node01" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[1], FIELD_STRING, "node02" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[2], FIELD_STRING, "node03" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[3], FIELD_STRING, "node04" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[4], FIELD_STRING, "node05" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[5], FIELD_STRING, "node06" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[6], FIELD_STRING, "node07" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[7], FIELD_STRING, "node08" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[8], FIELD_STRING, "node09" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[9], FIELD_STRING, "node10" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[10], FIELD_STRING, "node11" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[11], FIELD_STRING, "node12" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[12], FIELD_STRING, "node13" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[13], FIELD_STRING, "node14" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[14], FIELD_STRING, "node15" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[15], FIELD_STRING, "node16" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[16], FIELD_STRING, "node17" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[17], FIELD_STRING, "node18" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[18], FIELD_STRING, "node19" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszNodes[19], FIELD_STRING, "node20" ),
 DEFINE_KEYFIELD( CAI_ActBusyQueueGoal, m_iszExitNode, FIELD_STRING, "node_exit" ),
 DEFINE_INPUTFUNC( CAI_ActBusyQueueGoal, FIELD_INTEGER, "PlayerStartedBlocking", InputPlayerStartedBlocking ),
 DEFINE_INPUTFUNC( CAI_ActBusyQueueGoal, FIELD_INTEGER, "PlayerStoppedBlocking", InputPlayerStoppedBlocking ),
 DEFINE_INPUTFUNC( CAI_ActBusyQueueGoal, FIELD_VOID, "MoveQueueUp", InputMoveQueueUp ),
 DEFINE_OUTPUT( CAI_ActBusyQueueGoal, m_OnQueueMoved, "OnQueueMoved" ),
 DEFINE_OUTPUT( CAI_ActBusyQueueGoal, m_OnNPCLeftQueue, "OnNPCLeftQueue" ),
 DEFINE_OUTPUT( CAI_ActBusyQueueGoal, m_OnNPCStartedLeavingQueue, "OnNPCStartedLeavingQueue" ),
 DEFINE_THINKFUNC( CAI_ActBusyQueueGoal, QueueThink ),
 DEFINE_THINKFUNC( CAI_ActBusyQueueGoal, MoveQueueUp ),
END_DATADESC()

CAI_ActBusyQueueGoal::CAI_ActBusyQueueGoal() : m_bForceReachFront(false), m_iCurrentQueueCount(0)
{
 for ( int i=0; i<MAX_ACTBUSY_QUEUE_NODES; ++i ) { m_iszNodes[i]=NULL_STRING; m_bPlayerBlockedNodes[i]=false; }
 m_iszExitNode = NULL_STRING;
}
void CAI_ActBusyQueueGoal::Spawn() { BaseClass::Spawn(); RegisterThinkContext("ActBusyQueue"); RegisterThinkContext("ActBusyMoveUp"); }
void CAI_ActBusyQueueGoal::InputActivate( inputdata_t &input )
{
 for ( int i=0; i<MAX_ACTBUSY_QUEUE_NODES; ++i )
 {
  if ( m_iszNodes[i] == NULL_STRING ) continue;
  m_hNodes[i] = dynamic_cast<CAI_Hint *>(gEntList.FindEntityByName(NULL,m_iszNodes[i],NULL));
  if ( !m_hNodes[i] ) { Warning("ai_goal_actbusy_queue: missing hint %s\n",STRING(m_iszNodes[i])); return; }
  m_hNodes[i]->SetDisabled( i != 0 );
 }
 m_hExitNode = gEntList.FindEntityByName(NULL,m_iszExitNode,NULL);
 if ( !m_hExitNode ) { Warning("ai_goal_actbusy_queue: missing exit %s\n",STRING(m_iszExitNode)); return; }
 BaseClass::InputActivate(input);
 SetContextThink(&CAI_ActBusyQueueGoal::QueueThink,gpGlobals->curtime + 1.0f,"ActBusyQueue");
}
void CAI_ActBusyQueueGoal::InputDeactivate( inputdata_t &input )
{
 SetContextThink(NULL,0,"ActBusyQueue"); SetContextThink(NULL,0,"ActBusyMoveUp"); BaseClass::InputDeactivate(input);
}
CAI_BaseNPC *CAI_ActBusyQueueGoal::GetNPCOnNode( int i )
{
 return ( i>=0 && i<MAX_ACTBUSY_QUEUE_NODES && m_hNodes[i] ) ? dynamic_cast<CAI_BaseNPC *>(m_hNodes[i]->User()) : NULL;
}
void CAI_ActBusyQueueGoal::RecalculateQueue()
{
 int count=0;
 for ( int i=0; i<MAX_ACTBUSY_QUEUE_NODES; ++i ) if ( GetNPCOnNode(i) || m_bPlayerBlockedNodes[i] ) count=i+1;
 for ( int i=0; i<MAX_ACTBUSY_QUEUE_NODES; ++i ) if ( m_hNodes[i] )
 {
  m_hNodes[i]->SetDisabled( i>count );
  if ( i<=count ) m_hNodes[i]->SetHintType( i==count ? HINT_WORLD_WORK_POSITION : HINT_NONE );
 }
 if ( m_iCurrentQueueCount != count ) { m_iCurrentQueueCount=count; m_OnQueueMoved.Set(count,this,this); }
}
void CAI_ActBusyQueueGoal::ScheduleMoveQueueUp()
{
 // Match SE2007: give the departing actor time to clear the front of the line.
 SetContextThink(&CAI_ActBusyQueueGoal::MoveQueueUp,gpGlobals->curtime+0.5f,"ActBusyMoveUp");
}
void CAI_ActBusyQueueGoal::MoveQueueUp()
{
 for ( int empty=0; empty<MAX_ACTBUSY_QUEUE_NODES-1; ++empty )
 {
  if ( !m_hNodes[empty] || GetNPCOnNode(empty) || m_bPlayerBlockedNodes[empty] ) continue;
  for ( int next=empty+1; next<MAX_ACTBUSY_QUEUE_NODES; ++next )
  {
   if ( m_bPlayerBlockedNodes[next] ) break;
   CAI_BaseNPC *npc = GetNPCOnNode(next);
   if ( !npc ) continue;
   CAI_ActBusyBehavior *behavior=NULL;
   if ( npc->GetBehavior(&behavior) ) { m_hNodes[empty]->SetDisabled(false); behavior->ForceActBusy(this,m_hNodes[empty]); }
   break;
  }
 }
 RecalculateQueue();
}
void CAI_ActBusyQueueGoal::InputMoveQueueUp( inputdata_t &input )
{
 for ( int i=0; i<MAX_ACTBUSY_QUEUE_NODES; ++i )
 {
  CAI_BaseNPC *npc=GetNPCOnNode(i);
  if ( npc )
  {
   CAI_ActBusyBehavior *behavior=NULL;
   if ( npc->GetBehavior(&behavior) && (!behavior->IsMovingToBusy() || !m_bForceReachFront) )
   {
    m_hExitingNPC=npc; m_OnNPCStartedLeavingQueue.Set(npc,npc,this); behavior->Disable();
   }
   break;
  }
  if ( m_bForceReachFront ) break;
 }
}
bool CAI_ActBusyQueueGoal::PushNPCBackInQueue( int node )
{
 CAI_BaseNPC *npc=GetNPCOnNode(node);
 if ( !npc ) return true;
 int next=node+1;
 while ( next<MAX_ACTBUSY_QUEUE_NODES && m_hNodes[next] && m_bPlayerBlockedNodes[next] ) ++next;
 if ( next>=MAX_ACTBUSY_QUEUE_NODES || !m_hNodes[next] ) return false;
 // A character playing an exit animation can temporarily hold both hints.
 if ( GetNPCOnNode(next)==npc ) return false;
 if ( !PushNPCBackInQueue(next) ) return false;
 CAI_ActBusyBehavior *behavior=NULL;
 if ( !npc->GetBehavior(&behavior) ) return false;
 m_hNodes[next]->SetDisabled(false);
 return behavior->ForceActBusy(this,m_hNodes[next]) && !GetNPCOnNode(node);
}
void CAI_ActBusyQueueGoal::InputPlayerStartedBlocking( inputdata_t &input )
{
 int node=input.value.Int()-1; if ( node<0 || node>=MAX_ACTBUSY_QUEUE_NODES ) return;
 m_bPlayerBlockedNodes[node]=true;
 PushNPCBackInQueue(node);
 RecalculateQueue();
}
void CAI_ActBusyQueueGoal::InputPlayerStoppedBlocking( inputdata_t &input )
{
 int node=input.value.Int()-1; if ( node<0 || node>=MAX_ACTBUSY_QUEUE_NODES ) return;
 m_bPlayerBlockedNodes[node]=false; RecalculateQueue(); ScheduleMoveQueueUp();
}
void CAI_ActBusyQueueGoal::NPCMovingToBusy( CAI_BaseNPC *npc ) { BaseClass::NPCMovingToBusy(npc); RecalculateQueue(); }
void CAI_ActBusyQueueGoal::NPCStartedBusy( CAI_BaseNPC *npc ) { BaseClass::NPCStartedBusy(npc); ScheduleMoveQueueUp(); }
void CAI_ActBusyQueueGoal::NPCAbortedMoveTo( CAI_BaseNPC *npc ) { BaseClass::NPCAbortedMoveTo(npc); RecalculateQueue(); ScheduleMoveQueueUp(); }
void CAI_ActBusyQueueGoal::NPCFinishedBusy( CAI_BaseNPC *npc )
{
 BaseClass::NPCFinishedBusy(npc);
 if ( m_hExitingNPC == npc )
 {
  if ( m_hExitNode )
  {
   npc->SetSchedule(SCHED_IDLE_WALK);
   AI_NavGoal_t exitGoal(m_hExitNode->GetAbsOrigin(),ACT_WALK,AIN_HULL_TOLERANCE,AIN_YAW_TO_DEST);
   npc->GetNavigator()->SetGoal(exitGoal);
  }
  m_OnNPCLeftQueue.Set(npc,npc,this); m_hExitingNPC=NULL;
 }
 RecalculateQueue(); ScheduleMoveQueueUp();
}
void CAI_ActBusyQueueGoal::QueueThink()
{
 // Retry when an occupant needed time to finish an exit animation.
 for ( int node=0; node<MAX_ACTBUSY_QUEUE_NODES; ++node )
  if ( m_bPlayerBlockedNodes[node] && GetNPCOnNode(node) ) PushNPCBackInQueue(node);
 RecalculateQueue();
 for ( int i=0; i<NumActors(); ++i )
 {
  CAI_BaseNPC *npc=GetActor(i); CAI_ActBusyBehavior *behavior=NULL;
  if ( npc && npc->GetBehavior(&behavior) && behavior->IsEnabled() && !behavior->HasHint() ) behavior->Enable(this,m_flBusySearchRange,m_bVisibleOnly);
 }
 SetContextThink(&CAI_ActBusyQueueGoal::QueueThink,gpGlobals->curtime+1.0f,"ActBusyQueue");
}
