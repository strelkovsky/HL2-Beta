// Act-busy behavior and queue, adapted from SE2007.
#ifndef AI_BEHAVIOR_ACTBUSY_H
#define AI_BEHAVIOR_ACTBUSY_H
#include "ai_behavior.h"
#include "ai_goalentity.h"
#include "ai_hint.h"

class CAI_ActBusyGoal;
class CAI_ActBusyBehavior : public CAI_SimpleBehavior
{
 DECLARE_CLASS( CAI_ActBusyBehavior, CAI_SimpleBehavior );
public:
 DECLARE_DATADESC();
 CAI_ActBusyBehavior();
 enum { SCHED_ACTBUSY_MOVE = BaseClass::NEXT_SCHEDULE, SCHED_ACTBUSY_TELEPORT, SCHED_ACTBUSY_WAIT, SCHED_ACTBUSY_EXIT, NEXT_SCHEDULE,
        TASK_ACTBUSY_PATH = BaseClass::NEXT_TASK, TASK_ACTBUSY_TELEPORT, TASK_ACTBUSY_WALK, TASK_ACTBUSY_ENTRY, TASK_ACTBUSY_START, TASK_ACTBUSY_WAIT, TASK_ACTBUSY_VERIFY_EXIT, TASK_ACTBUSY_EXIT, NEXT_TASK };
 virtual const char *GetName() { return "ActBusy"; }
 bool CanSelectSchedule();
 void EndScheduleSelection();
 void Enable( CAI_ActBusyGoal *goal, float range, bool visibleOnly );
 void Disable();
 bool ForceActBusy( CAI_ActBusyGoal *goal, CAI_Hint *hint );
 bool IsMovingToBusy() const { return m_bMoving; }
 bool IsHoldingPose() const { return m_bBusy && m_bAddedFly && !m_bExiting; }
 bool IsEnabledFor( CAI_ActBusyGoal *goal ) const;
 bool IsEnabled() const { return m_bEnabled; }
 bool HasHint() const { return m_hHint != NULL; }
 void ConfigureForcedAction( Activity movement, string_t moveSequence, float maxTime, bool teleport );
 void TrackForcedHint( CAI_Hint *hint );
 bool RetryForcedHint( CAI_ActBusyGoal *goal );
 void ReleaseHint();
protected:
 int SelectSchedule();
 void StartTask( const Task_t *task );
 void RunTask( const Task_t *task );
 int SelectFailSchedule( int failedSchedule, int failedTask, AI_TaskFailureCode_t code );
private:
 void ClearForcedMove();
 bool ValidatePosition();
 bool ExitSpaceClear();
 void BeginAnimationCollision();
 bool PlayAnimation( int part );
 bool HasAnimation( int part );
 void FinishExit();
 CHandle<CAI_ActBusyGoal> m_hGoal;
 CHandle<CAI_Hint> m_hHint, m_hPendingHint, m_hRetryHint;
 bool m_bEnabled, m_bMoving, m_bBusy, m_bEntering, m_bExiting, m_bAddedFly, m_bTeleportToBusy;
 float m_flRange, m_flNextExitCheck, m_flRetryAt, m_flForcedMaxTime, m_flEndBusyAt;
 Activity m_ForcedActivity;
 string_t m_iszForcedMoveSequence;
 bool m_bVisibleOnly;
 bool m_bTriedImmediateRepath;
 DEFINE_CUSTOM_SCHEDULE_PROVIDER;
};

class CAI_ActBusyGoal : public CAI_GoalEntity
{
 DECLARE_CLASS( CAI_ActBusyGoal, CAI_GoalEntity );
public:
 DECLARE_DATADESC();
 CAI_ActBusyGoal();
 void Spawn();
 void RetryForcedActors();
 virtual void InputDeactivate( inputdata_t &input );
 virtual void EnableGoal( CAI_BaseNPC *npc );
 virtual void DisableGoal( CAI_BaseNPC *npc );
 virtual void NPCMovingToBusy( CAI_BaseNPC *npc );
 virtual void NPCStartedBusy( CAI_BaseNPC *npc );
 virtual void NPCFinishedBusy( CAI_BaseNPC *npc );
 virtual void NPCAbortedMoveTo( CAI_BaseNPC *npc );
 void InputSetBusySearchRange( inputdata_t &input );
 void InputForceNPCToActBusy( inputdata_t &input );
protected:
 float m_flBusySearchRange;
 bool m_bVisibleOnly;
 COutputEHANDLE m_OnNPCStartedBusy, m_OnNPCFinishedBusy, m_OnNPCLeft;
 CUtlVector<EHANDLE> m_ForcedActors;
};

#define MAX_ACTBUSY_QUEUE_NODES 20
class CAI_ActBusyQueueGoal : public CAI_ActBusyGoal
{
 DECLARE_CLASS( CAI_ActBusyQueueGoal, CAI_ActBusyGoal );
public:
 DECLARE_DATADESC();
 CAI_ActBusyQueueGoal();
 void Spawn();
 void InputActivate( inputdata_t &input );
 void InputDeactivate( inputdata_t &input );
 void InputMoveQueueUp( inputdata_t &input );
 void InputPlayerStartedBlocking( inputdata_t &input );
 void InputPlayerStoppedBlocking( inputdata_t &input );
 void NPCMovingToBusy( CAI_BaseNPC *npc );
 void NPCStartedBusy( CAI_BaseNPC *npc );
 void NPCFinishedBusy( CAI_BaseNPC *npc );
 void NPCAbortedMoveTo( CAI_BaseNPC *npc );
private:
 void QueueThink();
 void ScheduleMoveQueueUp();
 void RecalculateQueue();
 void MoveQueueUp();
 bool PushNPCBackInQueue( int node );
 CAI_BaseNPC *GetNPCOnNode( int i );
 string_t m_iszNodes[MAX_ACTBUSY_QUEUE_NODES], m_iszExitNode;
 CHandle<CAI_Hint> m_hNodes[MAX_ACTBUSY_QUEUE_NODES];
 EHANDLE m_hExitNode, m_hExitingNPC;
 bool m_bPlayerBlockedNodes[MAX_ACTBUSY_QUEUE_NODES], m_bForceReachFront;
 int m_iCurrentQueueCount;
 COutputInt m_OnQueueMoved;
 COutputEHANDLE m_OnNPCLeftQueue, m_OnNPCStartedLeavingQueue;
};
#endif
