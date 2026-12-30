//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
// EventLog.cpp: implementation of the CEventLog class.
//
//////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "EventLog.h"
#include <keyvalues.h>


CEventLog::CEventLog()
{

}

CEventLog::~CEventLog()
{

}


void CEventLog::FireGameEvent( IGameEvent *event )
{
	PrintEvent ( event );
}


bool CEventLog::PrintEvent( IGameEvent *event )
{
	const char * name = event->GetName();

	if ( Q_strcmp(name, "server_") == 0 )
	{
		return true; // we don't care about server events (engine does)
	}
	else if ( Q_strcmp(name, "player_") == 0 )
	{
		return PrintPlayerEvent( event );
	}
	else if ( Q_strcmp(name, "team_") == 0 )
	{
		return PrintTeamEvent( event );
	}
	else if ( Q_strcmp(name, "game_") == 0 )
	{
		return PrintGameEvent( event );
	}

	return false; // didn't know how to log these event
}

bool CEventLog::PrintGameEvent( IGameEvent *event )
{
//	const char * name = event->GetName() + Q_strlen("game_"); // remove prefix

	return false;
}

bool CEventLog::PrintPlayerEvent( IGameEvent *event )
{
//	const char * name = event->GetName() + Q_strlen("player_"); // remove prefix

	return false;
}

bool CEventLog::PrintTeamEvent( IGameEvent *event )
{
//	const char * name = event->GetName() + Q_strlen("team_"); // remove prefix

	return false;
}


bool CEventLog::Init()
{
	gameeventmanager->AddListener( this, "player_changename", true );
	gameeventmanager->AddListener( this, "player_activate", true );
	gameeventmanager->AddListener( this, "player_death", true );
	gameeventmanager->AddListener( this, "player_team", true );
	gameeventmanager->AddListener( this, "player_disconnect", true );
	gameeventmanager->AddListener( this, "player_connect", true );

	return true;
}

void CEventLog::Shutdown()
{
	gameeventmanager->RemoveListener( this );
}

