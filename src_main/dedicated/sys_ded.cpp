//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//===========================================================================//

#include <windows.h>
#include <stdio.h>
#include <direct.h>
#include "isys.h"
#include "dedicated.h"
#include "idedicatedexports.h"
#include "engine_hlds_api.h"
#include "mathlib.h"
#include "tier0/vcrmode.h"
#include "tier0/dbg.h"
#include "vstdlib/icommandline.h"
#include "tier1/tier1.h"
#include "tier2/tier2.h"
#include "tier3/tier3.h"
#include "filesystem_init.h"

bool NET_Init( void );
void NET_Shutdown( void );
const char *UTIL_GetBaseDir( void );
bool InitInstance( );
void ProcessConsoleInput( void );

//-----------------------------------------------------------------------------
// Implementation of IVCRHelpers.
//-----------------------------------------------------------------------------

class CVCRHelpers : public IVCRHelpers
{
public:
	virtual void	ErrorMessage( const char *pMsg )
	{
		printf( "ERROR: %s\n", pMsg );
	}

	virtual void*	GetMainWindow()
	{
		return 0;
	}
};
static CVCRHelpers g_VCRHelpers;

SpewRetval_t DedicatedSpewOutputFunc( SpewType_t spewType, char const *pMsg )
{
	printf( "%s", pMsg );
	if( spewType == SPEW_ASSERT )
	{
		return SPEW_DEBUGGER;
	}
	else if( spewType == SPEW_ERROR )
	{
		MessageBox( NULL, pMsg, "dedicated", MB_OK );
		return SPEW_ABORT;
	}
	else
	{
		return SPEW_CONTINUE;
	}
}

void RunServer( void )
{
	int bDone = 0;

	if ( !engine->RunFrame() )
		return;

	if ( !engine->RunFrame() )
		return;

	while ( 1 )
	{
		if ( bDone )
			break;

		// Running really fast, yield some time to other apps
		if ( g_pVCR->GetMode() != VCR_Playback )
		{
			sys->Sleep( 1 );
		}

		MSG msg;

		while( g_pVCR->Hook_PeekMessage( &msg, NULL, 0, 0, PM_REMOVE ) )
		{
			//if (!GetMessage( &msg, NULL, 0, 0))
			if ( msg.message == WM_QUIT )
			{
				bDone = true;
				break;
			}

			TranslateMessage( &msg );
			DispatchMessage( &msg );
		}

		SetupFPUControlWord();

		if ( bDone )
			break;

		ProcessConsoleInput();

		if ( !engine->RunFrame() )
		{
			bDone = true;
		}

		sys->UpdateStatus( 0  /* don't force */ );
	}

}

bool CDedicatedAppSystemGroup::Create( )
{
	// Hook the debug output stuff (override the spew func in the appframework)
	SpewOutputFunc( DedicatedSpewOutputFunc );

	// Added the dedicated exports module for the engine to grab
	AppModule_t dedicatedModule = LoadModule( Sys_GetFactoryThis() );
	IAppSystem *pSystem = AddSystem( dedicatedModule, VENGINE_DEDICATEDEXPORTS_API_VERSION );
	if ( !pSystem )
		return false;

	return sys->LoadModules( this );
}

bool CDedicatedAppSystemGroup::PreInit( )
{
	CreateInterfaceFn factory = GetFactory();
	ConnectTier1Libraries( &factory, 1 );
	ConVar_Register( );
	ConnectTier2Libraries( &factory, 1 );
	ConnectTier3Libraries( &factory, 1 );

	if ( !g_pFullFileSystem || !g_pMaterialSystem )
		return false;

	FileSystem_SetErrorMode( FS_ERRORMODE_NONE );
	CFSSteamSetupInfo steamInfo;
	steamInfo.m_bToolsMode = false;
	steamInfo.m_bOnlyUseDirectoryName = true;
	steamInfo.m_bNoGameInfo = true; // Older beta mods can run without gameinfo.txt.
	steamInfo.m_pDirectoryName = CommandLine()->ParmValue( "-game", CommandLine()->ParmValue( "-defaultgamedir", "hl2" ) );
	if ( FileSystem_SetupSteamEnvironment( steamInfo ) != FS_OK )
	{
		Warning( "%s\n", FileSystem_GetLastErrorString() );
		return false;
	}

	CFSMountContentInfo fsInfo;
	fsInfo.m_pFileSystem = g_pFullFileSystem;
	fsInfo.m_bToolsMode = false;
	fsInfo.m_pDirectoryName = steamInfo.m_GameInfoPath;
	if ( FileSystem_MountContent( fsInfo ) != FS_OK )
	{
		Warning( "%s\n", FileSystem_GetLastErrorString() );
		return false;
	}

	if ( !InitInstance() || !NET_Init() )
		return false;

	if ( !sys->CreateConsoleWindow() )
	{
		NET_Shutdown();
		return false;
	}
	return true;
}

int CDedicatedAppSystemGroup::Main( )
{
	// Set up mod information
	ModInfo_t info;
	info.m_pInstance = GetAppInstance();
	info.m_pBaseDirectory = UTIL_GetBaseDir();
	info.m_pInitialGame = CommandLine()->ParmValue( "-defaultgamedir", "hl2" );
	info.m_pInitialMod = CommandLine()->ParmValue( "-game", info.m_pInitialGame );
	info.m_pParentAppSystemGroup = this;
	info.m_bTextMode = CommandLine()->CheckParm( "-textmode" ) != NULL;

	bool bSuccess = engine->ModInit( info );
	engine->ModShutdown();
	return bSuccess ? 0 : -1;
}

void CDedicatedAppSystemGroup::PostShutdown()
{
	sys->DestroyConsoleWindow();
	NET_Shutdown();
	DisconnectTier3Libraries();
	DisconnectTier2Libraries();
	ConVar_Unregister( );
	DisconnectTier1Libraries();
}

void CDedicatedAppSystemGroup::Destroy()
{
	// AppSystemGroup skips PostShutdown if PreInit failed.
	if ( GetErrorStage() == PREINITIALIZATION )
	{
		DisconnectTier3Libraries();
		DisconnectTier2Libraries();
		ConVar_Unregister( );
		DisconnectTier1Libraries();
	}

	engine = NULL;
}

//-----------------------------------------------------------------------------
//
// Main entry point for dedicated server, shared between win32 and linux
//
//-----------------------------------------------------------------------------

int main(int argc, char **argv)
{
	SetupFPUControlWord();
	MathLib_Init( 2.2f, 2.2f, 0.0f, 1.0f );

	// Hook the debug output stuff.
	SpewOutputFunc( DedicatedSpewOutputFunc );

	// Store off command line for argument searching
	CommandLine()->CreateCmdLine( g_pVCR->Hook_GetCommandLine() );

	// Start VCR mode?
	const char *filename;
	if( CommandLine()->CheckParm( "-vcrrecord", &filename ) )
	{
		if ( !g_pVCR->Start( filename, true, &g_VCRHelpers ) )
		{
			Error( "-vcrrecord: can't open '%s' for writing.\n", filename );
			return -1;
		}
	}
	else if( CommandLine()->CheckParm( "-vcrplayback", &filename ) )
	{
		if ( !g_pVCR->Start( filename, false, &g_VCRHelpers ) )
		{
			Error( "-vcrplayback: can't open '%s' for reading.\n", filename );
			return -1;
		}
	}

	// Rehook the command line through VCR mode.
	CommandLine()->CreateCmdLine( g_pVCR->Hook_GetCommandLine() );

	// Resolve a relative -basedir before changing the DLL search directory.
	const char *pBaseDir = UTIL_GetBaseDir();
	if ( !pBaseDir || _chdir( pBaseDir ) != 0 )
	{
		fprintf( stderr, "Invalid -basedir or executable directory.\n" );
		return 1;
	}

	const char *pGameDir = CommandLine()->ParmValue( "-game" );
	const char *pDefaultGame = CommandLine()->ParmValue( "-defaultgamedir", "hl2" );
	size_t nBaseLen = strlen( pBaseDir ) + 1;
	if ( ( CommandLine()->FindParm( "-game" ) && ( !pGameDir || !*pGameDir ) ) ||
		 nBaseLen + strlen( pDefaultGame ) >= MAX_PATH || ( pGameDir && nBaseLen + strlen( pGameDir ) >= MAX_PATH ) )
	{
		fprintf( stderr, "Invalid or excessively long game directory.\n" );
		return 1;
	}

	if ( !CommandLine()->CheckParm( "-defaultgamedir" ) )
	{
		CommandLine()->AppendParm( "-defaultgamedir", "hl2" );
	}

	CDedicatedAppSystemGroup dedicatedSystems;
	CSteamApplication steamApplication( &dedicatedSystems );
	return steamApplication.Run( );
}
