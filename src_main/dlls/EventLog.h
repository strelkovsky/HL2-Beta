//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// EventLog.h: interface for the CEventLog class.
//			
//			
//
//			
//
//=============================================================================

#if !defined EVENTLOG_H
#define EVENTLOG_H

#ifdef _WIN32
#pragma once
#endif

#include <igameevents.h>
#include <igamesystem.h>

class CEventLog : public CBaseGameSystem, public IGameEventListener2
{
	
public:
	CEventLog();
	virtual ~CEventLog();

public: // IGameEventListener2 Interface
	
	virtual void FireGameEvent( IGameEvent *event );


public: // CBaseGameSystem overwrites

	virtual bool Init();
	virtual void Shutdown();

protected:

	virtual bool PrintEvent( IGameEvent *event );
	virtual bool PrintGameEvent( IGameEvent *event );
	virtual bool PrintPlayerEvent( IGameEvent *event );
	virtual bool PrintTeamEvent( IGameEvent *event );
};

IGameSystem* GameLogSystem();

#endif // EVENTLOG_H
