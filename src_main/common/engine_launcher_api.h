//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ========//
//
// Purpose:
//
// $NoKeywords: $
//
//=============================================================================//
// engine/launcher interface
#ifndef ENGINE_LAUNCHER_APIH
#define ENGINE_LAUNCHER_APIH
#ifdef _WIN32
#pragma once
#endif

#include "appframework/IAppSystem.h"

class CAppSystemGroup;


struct StartupInfo_t
{
	void *m_pInstance;
	const char *m_pBaseDirectory;	// Executable directory ("c:/program files/half-life 2", for example)
	const char *m_pInitialMod;		// Mod name ("cstrike", for example)
	const char *m_pInitialGame;		// Root game name ("hl2", for example, in the case of cstrike)
	CAppSystemGroup *m_pParentAppSystemGroup;
	bool m_bTextMode;
};


//-----------------------------------------------------------------------------
// Return values from the initialization stage of the application framework
//-----------------------------------------------------------------------------
enum
{
	INIT_RESTART = INIT_LAST_VAL,
	RUN_FIRST_VAL,
};


//-----------------------------------------------------------------------------
// Return values from IEngineAPI::Run.
//-----------------------------------------------------------------------------
enum
{
	RUN_OK = RUN_FIRST_VAL,
	RUN_RESTART,
};


//-----------------------------------------------------------------------------
// Main engine interface to launcher + tools
//-----------------------------------------------------------------------------
#define VENGINE_LAUNCHER_API_VERSION "VENGINE_LAUNCHER_API_VERSION004"

class IEngineAPI : public IAppSystem
{
// Functions
public:
	// This function must be called before init
	virtual void SetStartupInfo( StartupInfo_t &info ) = 0;

	// Run the engine
	virtual int Run( ) = 0;

	// Sets the engine to run in a particular editor window
	virtual void SetEngineWindow( void *hWnd ) = 0;

	// Sets the engine to run in a particular editor window
	virtual void PostConsoleCommand( const char *pConsoleCommand ) = 0;

	// Are we running the simulation?
	virtual bool IsRunningSimulation( ) const = 0;

	// Start/stop running the simulation
	virtual void ActivateSimulation( bool bActive ) = 0;

	// Reset the map we're on
	virtual void SetMap( const char *pMapName ) = 0;
};

// The beta 002 contract uses a shorter startup record and different Run results.
#define VENGINE_LAUNCHER_API_VERSION_002 "VENGINE_LAUNCHER_API_VERSION002"

struct StartupInfo002_t
{
	void *m_pInstance;
	const char *m_pBaseDirectory;
};

enum
{
	RUN_OK_002 = 0,
	RUN_RESTART_002,
};

class IEngineAPI002 : public IAppSystem
{
public:
	virtual void SetStartupInfo( StartupInfo002_t &info ) = 0;
	virtual int Run() = 0;
};

// The original beta ABI has Run at slot zero. Old launchers still request it.
#define VENGINE_LAUNCHER_API_VERSION_001 "VENGINE_LAUNCHER_API_VERSION001"

class IEngineAPI001
{
public:
	virtual bool Run( void *instance, char *basedir, CreateInterfaceFn launcherFactory ) = 0;
};

#endif // ENGINE_LAUNCHER_APIH
