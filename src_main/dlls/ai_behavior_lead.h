//========= Copyright © 2003, Valve LLC, All rights reserved. ==========
//
// Purpose:
//
//=============================================================================

#ifndef AI_BEHAVIOR_LEAD_H
#define AI_BEHAVIOR_LEAD_H

#include "simtimer.h"
#include "ai_behavior.h"

#if defined( _WIN32 )
#pragma once
#endif

typedef const char *AIConcept_t;

#define CONCEPT_LEAD_START               "TLK_LEAD_START"
#define CONCEPT_LEAD_ARRIVAL			"TLK_LEAD_ARRIVAL"
#define CONCEPT_LEAD_SUCCESS			"TLK_LEAD_SUCCESS"
#define CONCEPT_LEAD_FAILURE			"lead_fail"
#define CONCEPT_LEAD_COMING_BACK		"TLK_LEAD_COMINGBACK"
#define CONCEPT_LEAD_CATCHUP			"TLK_LEAD_CATCHUP"

//-----------------------------------------------------------------------------
// class CAI_LeadBehavior
//
// Purpose:
//
//-----------------------------------------------------------------------------

enum LeadBehaviorEvents_t
{
	LBE_ARRIVAL,
	LBE_ARRIVAL_DONE,
	LBE_SUCCESS,
	LBE_FAILURE,
	LBE_DONE,
};

//-------------------------------------
//
// Handler class interface to listen to and modify actions of the lead behavior.
// Could be an NPC, or another entity (like a goal entity)
//

class CAI_LeadBehaviorHandler
{
public:
	virtual void OnEvent( int event ) {}
	virtual const char *GetConceptModifiers( const char *pszConcept )	{ return NULL; }
};

//-------------------------------------

enum AI_LeadFlags_t
{
	AILF_NO_DEF_SUCCESS	 = 0x01,
	AILF_NO_DEF_FAILURE	 = 0x02,
	AILF_USE_GOAL_FACING = 0x04,
};

struct AI_LeadArgs_t
{
	const char *pszGoal;
	unsigned 	flags;
	float		flLeadDistance;
	bool		bRun;
	string_t	weapon;
};


class CAI_LeadBehavior : public CAI_SimpleBehavior
{
protected:
	DECLARE_CLASS( CAI_LeadBehavior, CAI_SimpleBehavior );
public:
	CAI_LeadBehavior()
	 :	m_pSink(NULL),
		m_LostTimer( 3.0, 4.0 )
	{
		m_flags = 0;
		m_flLeadDistance = 64;
		m_bRun = false;
		m_bSpokeStart = false;
		ClearGoal();
	}
	
	virtual const char *GetName() {	return "Lead"; }

	void LeadPlayer( const AI_LeadArgs_t &leadArgs, CAI_LeadBehaviorHandler *pSink = NULL );
	void StopLeading( void );
	bool IsLeadingFor( CAI_LeadBehaviorHandler *pSink ) const { return m_pSink == pSink; }
	virtual void OnRestore();

	virtual bool CanSelectSchedule();
	void BeginScheduleSelection();
	
	bool SetGoal( const AI_LeadArgs_t &args );
	void ClearGoal()										{ m_goal = vec3_origin; m_pSink = NULL; m_hSinkImplementor = NULL;	}
	bool HasGoal() const 									{ return (m_goal != vec3_origin); }

	bool Connect( CAI_LeadBehaviorHandler *);
	bool Disconnect( CAI_LeadBehaviorHandler *);

	enum
	{
		// Schedules
		SCHED_LEAD_PLAYER = BaseClass::NEXT_SCHEDULE,
		SCHED_LEAD_PAUSE,
		SCHED_LEAD_RETRIEVE,
		SCHED_LEAD_RETRIEVE_WAIT,
		SCHED_LEAD_SUCCEED,
		SCHED_LEAD_AWAIT_SUCCESS,
		NEXT_SCHEDULE,
		
		// Tasks
		TASK_GET_PATH_TO_LEAD_GOAL = BaseClass::NEXT_TASK,
		TASK_STOP_LEADING,
		TASK_LEAD_FACE_GOAL,
		TASK_LEAD_ARRIVE,
		TASK_LEAD_SUCCEED,
		TASK_LEAD_MOVE,
		NEXT_TASK,
		
		// Conditions
		COND_LEAD_FOLLOWER_LOST = BaseClass::NEXT_CONDITION,
		COND_LEAD_FOLLOWER_LAGGING,
		COND_LEAD_FOLLOWER_NOT_LAGGING,
		COND_LEAD_FOLLOWER_VERY_CLOSE,
		COND_LEAD_SUCCESS,
		COND_LEAD_FOLLOWER_AHEAD,
		NEXT_CONDITION

	};
	
private:

	bool PlayerIsAhead( const Vector &playerPos );
	void GatherConditions();
	virtual int SelectSchedule();
	virtual void StartTask( const Task_t *pTask );
	virtual void RunTask( const Task_t *pTask );

	bool Speak( AIConcept_t concept );
	bool IsSpeaking();

	// --------------------------------
	//
	// Sink notifiers. Isolated to limit exposure to actual sink storage,
	// provide debugging pinch pount, and allow for class-local logic
	// in addition to sink logic
	//
	void NotifyEvent( int event )								{ if ( m_pSink ) m_pSink->OnEvent( event ) ; }
	const char * GetConceptModifiers( const char *pszConcept )	{ return ( m_pSink ) ? m_pSink->GetConceptModifiers( pszConcept ) : NULL; }
	

	// --------------------------------

	unsigned	m_flags;
	float		m_flLeadDistance;
	string_t	m_requiredWeapon;
	bool		m_bRun;
	bool		m_bSpokeStart;
	EHANDLE		m_hSinkImplementor;
	CAI_LeadBehaviorHandler *m_pSink;
	
	// --------------------------------
	
	Vector		m_goal;
	float		m_goalyaw;
	
	CRandStopwatch m_LostTimer;
	
	DEFINE_CUSTOM_SCHEDULE_PROVIDER;
	DECLARE_DATADESC();
};

//-----------------------------------------------------------------------------

#endif // AI_BEHAVIOR_LEAD_H
