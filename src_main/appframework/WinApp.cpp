//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======//
//
// Purpose: An application framework
//
//=============================================================================//

#include <windows.h>
#include <stdio.h>
#include "appframework/appframework.h"
#include "tier0/dbg.h"
#include "vstdlib/icommandline.h"
#include "vstdlib/cvar.h"
#include "interface.h"
#include "filesystem.h"
#include "appframework/iappsystemgroup.h"
#include "filesystem_init.h"


//-----------------------------------------------------------------------------
// Globals...
//-----------------------------------------------------------------------------
HINSTANCE s_HInstance;


//-----------------------------------------------------------------------------
// default spec function
//-----------------------------------------------------------------------------
SpewRetval_t WinAppDefaultSpewFunc( SpewType_t spewType, char const *pMsg )
{
	OutputDebugString( pMsg );
	switch( spewType )
	{
	case SPEW_MESSAGE:
	case SPEW_WARNING:
	case SPEW_LOG:
		return SPEW_CONTINUE;

	case SPEW_ASSERT:
	case SPEW_ERROR:
	default:
		return SPEW_DEBUGGER;
	}
}

SpewRetval_t ConsoleAppDefaultSpewFunc( SpewType_t spewType, char const *pMsg )
{
	printf( "%s", pMsg );
	OutputDebugString( pMsg );
	switch( spewType )
	{
	case SPEW_MESSAGE:
	case SPEW_WARNING:
	case SPEW_LOG:
		return SPEW_CONTINUE;

	case SPEW_ASSERT:
	case SPEW_ERROR:
	default:
		return SPEW_DEBUGGER;
	}
}

SpewOutputFunc_t g_DefaultSpewFunc = WinAppDefaultSpewFunc;


//-----------------------------------------------------------------------------
// HACK: Since I don't want to refit vgui yet...
//-----------------------------------------------------------------------------
void *GetAppInstance()
{
	return s_HInstance;
}


//-----------------------------------------------------------------------------
// Sets the application instance, should only be used if you're not calling AppMain.
//-----------------------------------------------------------------------------
void SetAppInstance( void* hInstance )
{
	s_HInstance = (HINSTANCE)hInstance;
}

//-----------------------------------------------------------------------------
// Version of AppMain used by windows applications
//-----------------------------------------------------------------------------
int AppMain( void* hInstance, void* hPrevInstance, const char* lpCmdLine, int nCmdShow, CAppSystemGroup *pAppSystemGroup )
{
	Assert( pAppSystemGroup );

	g_DefaultSpewFunc = WinAppDefaultSpewFunc;
	s_HInstance = (HINSTANCE)hInstance;
	CommandLine()->CreateCmdLine( ::GetCommandLine() );

	return pAppSystemGroup->Run();
}

//-----------------------------------------------------------------------------
// Version of AppMain used by console applications
//-----------------------------------------------------------------------------
int AppMain( int argc, char **argv, CAppSystemGroup *pAppSystemGroup )
{
	Assert( pAppSystemGroup );

	g_DefaultSpewFunc = ConsoleAppDefaultSpewFunc;
	s_HInstance = NULL;
	CommandLine()->CreateCmdLine( argc, argv );

	return pAppSystemGroup->Run();
}

//-----------------------------------------------------------------------------
// Used to startup/shutdown the application
//-----------------------------------------------------------------------------
int AppStartup( void* hInstance, void* hPrevInstance, const char* lpCmdLine, int nCmdShow, CAppSystemGroup *pAppSystemGroup )
{
	Assert( pAppSystemGroup );

	g_DefaultSpewFunc = WinAppDefaultSpewFunc;
	s_HInstance = (HINSTANCE)hInstance;
	CommandLine()->CreateCmdLine( ::GetCommandLine() );

	return pAppSystemGroup->Startup();
}

int AppStartup( int argc, char **argv, CAppSystemGroup *pAppSystemGroup )
{
	Assert( pAppSystemGroup );

	g_DefaultSpewFunc = ConsoleAppDefaultSpewFunc;
	s_HInstance = NULL;
	CommandLine()->CreateCmdLine( argc, argv );

	return pAppSystemGroup->Startup();
}

void AppShutdown( CAppSystemGroup *pAppSystemGroup )
{
	Assert( pAppSystemGroup );
	pAppSystemGroup->Shutdown();
}


//-----------------------------------------------------------------------------
//
// Default implementation of an application meant to be run using Steam
//
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CSteamApplication::CSteamApplication( CSteamAppSystemGroup *pAppSystemGroup )
{
	m_pChildAppSystemGroup = pAppSystemGroup;
	m_pFileSystem = NULL;
	m_bSteam = false;
}

//-----------------------------------------------------------------------------
// Create necessary interfaces
//-----------------------------------------------------------------------------
bool CSteamApplication::Create()
{
	FileSystem_SetErrorMode( FS_ERRORMODE_AUTO );

	char pFileSystemDLL[MAX_PATH];
	if ( FileSystem_GetFileSystemDLLName( pFileSystemDLL, MAX_PATH, m_bSteam ) != FS_OK )
		return false;

	AppModule_t cvarModule = LoadModule( VStdLib_GetICVarFactory() );
	if ( !AddSystem( cvarModule, CVAR_INTERFACE_VERSION ) )
		return false;

	AppModule_t fileSystemModule = LoadModule( pFileSystemDLL );
	if ( fileSystemModule == APP_MODULE_INVALID )
		return false;

	// IAppSystem is the second base of VFileSystem009. Adjust the pointer
	// when registering it and return the original one from FindSystem.
	m_pFileSystem = (IFileSystem *)m_Modules[fileSystemModule].m_Factory( FILESYSTEM_INTERFACE_VERSION, NULL );
	if ( !m_pFileSystem )
	{
		COM_TimestampedLog( "FAILED Interface missing: %s [%s]", pFileSystemDLL, FILESYSTEM_INTERFACE_VERSION );
		return false;
	}
	AddSystem( m_pFileSystem, FILESYSTEM_INTERFACE_VERSION );
	COM_TimestampedLog( "Ready %s [%s]", pFileSystemDLL, FILESYSTEM_INTERFACE_VERSION );
	return true;
}

void *CSteamApplication::FindSystem( const char *pName )
{
	if ( !strcmp( pName, FILESYSTEM_INTERFACE_VERSION ) )
		return m_pFileSystem;

	void *pInterface = Sys_GetFactoryThis()( pName, NULL );
	return pInterface ? pInterface : BaseClass::FindSystem( pName );
}

//-----------------------------------------------------------------------------
// The file system pointer is invalid at this point
//-----------------------------------------------------------------------------
void CSteamApplication::Destroy()
{
	m_pFileSystem = NULL;
}

//-----------------------------------------------------------------------------
// Pre-init, shutdown
//-----------------------------------------------------------------------------
bool CSteamApplication::PreInit()
{
	return true;
}

void CSteamApplication::PostShutdown()
{
	if ( GetErrorStage() == NONE )
		COM_TimestampedLog( "Shutdown %s", FILESYSTEM_INTERFACE_VERSION );
}

//-----------------------------------------------------------------------------
// Run steam main loop
//-----------------------------------------------------------------------------
int CSteamApplication::Main()
{
	// Now that Steam is loaded, we can load up main libraries through steam
	COM_TimestampedLog( "Init %s OK", FILESYSTEM_INTERFACE_VERSION );
	if ( FileSystem_SetBasePaths( m_pFileSystem ) != FS_OK )
		return -1;

	m_pChildAppSystemGroup->Setup( m_pFileSystem, this );
	return m_pChildAppSystemGroup->Run();
}

//-----------------------------------------------------------------------------
// Use this version in cases where you can't control the main loop and
// expect to be ticked
//-----------------------------------------------------------------------------
int CSteamApplication::Startup()
{
	int nRetVal = BaseClass::Startup();
	if ( GetErrorStage() != NONE )
		return nRetVal;

	if ( FileSystem_SetBasePaths( m_pFileSystem ) != FS_OK )
	{
		m_nErrorStage = INITIALIZATION;
		return -1;
	}

	// Now that Steam is loaded, we can load up main libraries through steam
	m_pChildAppSystemGroup->Setup( m_pFileSystem, this );
	return m_pChildAppSystemGroup->Startup();
}

void CSteamApplication::Shutdown()
{
	if ( GetErrorStage() == NONE )
		m_pChildAppSystemGroup->Shutdown();
	BaseClass::Shutdown();
}
