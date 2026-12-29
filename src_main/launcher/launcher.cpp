// Windows client launcher.
#include <windows.h>
#include <stdio.h>
#include "vstdlib/icommandline.h"
#include "tier1/strtools.h"
#include "engine_launcher_api.h"
#include "tier0/vcrmode.h"
#include "appframework/AppFramework.h"
#include "filesystem_init.h"
#include "tier0/dbg.h"
#include "iregistry.h"
#include <vgui/VGUI.h>
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include "tier0/platform.h"
#include "tier0/memalloc.h"
#include "filesystem.h"
#include "materialsystem/imaterialsystem.h"

static char g_szBasedir[MAX_PATH];
static char g_szGamedir[MAX_PATH];
static IEngineAPI *g_pEngineAPI;

static void ReportLauncherError( const char *stage, const char *detail, DWORD code = 0 )
{
	char message[1024];
	if ( code )
		_snprintf_s( message, sizeof( message ), _TRUNCATE, "%s: %s (Windows error %lu)", stage, detail, code );
	else
		_snprintf_s( message, sizeof( message ), _TRUNCATE, "%s%s%s", stage, *detail ? ": " : "", detail );
	COM_TimestampedLog( "FAILED %s", message );
	HANDLE err = GetStdHandle( STD_ERROR_HANDLE );
	DWORD written;
	if ( err && err != INVALID_HANDLE_VALUE && WriteFile( err, message, (DWORD)strlen( message ), &written, NULL ) )
		WriteFile( err, "\r\n", 2, &written, NULL );
	else
		MessageBox( NULL, message, "Launcher Error", MB_OK | MB_ICONERROR );
}

SpewRetval_t LauncherDefaultSpewFunc( SpewType_t spewType, char const *pMsg )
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
		::MessageBox( NULL, pMsg, "Error!", MB_OK );
		return SPEW_DEBUGGER;
	}
}


//-----------------------------------------------------------------------------
// Implementation of VCRHelpers.
//-----------------------------------------------------------------------------
class CVCRHelpers : public IVCRHelpers
{
public:
	virtual void	ErrorMessage( const char *pMsg )
	{
		NOVCR(
			::MessageBox( NULL, pMsg, "VCR Error", MB_OK )
		);
	}

	virtual void*	GetMainWindow()
	{
		//return game->GetMainWindow();
		return NULL;
	}
};

static CVCRHelpers g_VCRHelpers;

//-----------------------------------------------------------------------------
// Purpose: Return the game directory
// Output : char
//-----------------------------------------------------------------------------
char *GetGameDirectory( void )
{
	return g_szGamedir;
}

void SetGameDirectory( const char *game )
{
	Q_strncpy( g_szGamedir, game, sizeof(g_szGamedir) );
}

//-----------------------------------------------------------------------------
// Gets the executable name
//-----------------------------------------------------------------------------
bool GetExecutableName( char *out, int outSize )
{
	DWORD length = ::GetModuleFileName( ( HINSTANCE )GetModuleHandle( NULL ), out, outSize );
	return length && length < (DWORD)outSize;
}

//-----------------------------------------------------------------------------
// Purpose: Return the base directory
// Output : char
//-----------------------------------------------------------------------------
char *GetBaseDirectory( void )
{
	return g_szBasedir;
}

//-----------------------------------------------------------------------------
// Purpose: Determine the directory where this .exe is running from
//-----------------------------------------------------------------------------
bool UTIL_ComputeBaseDir()
{
	g_szBasedir[0] = 0;
	if ( !GetExecutableName( g_szBasedir, sizeof( g_szBasedir ) ) )
	{
		ReportLauncherError( "Cannot determine executable path.", "" );
		return false;
	}

	char *pBuffer = strrchr( g_szBasedir, '\\' );
	if ( !pBuffer )
	{
		ReportLauncherError( "Missing executable directory.", g_szBasedir );
		return false;
	}

	// Beta also ships this executable as tf2.exe.
	V_FileBase( g_szBasedir, g_szGamedir, sizeof( g_szGamedir ) );
	*pBuffer = 0;

	char *pDir = strrchr( g_szBasedir, '\\' );
	if ( pDir && !Q_stricmp( pDir + 1, "bin" ) )
		*pDir = 0;
	if ( strlen( g_szBasedir ) == 2 && g_szBasedir[1] == ':' )
		strcat_s( g_szBasedir, "\\" );

	if ( CommandLine()->FindParm( "-basedir" ) )
	{
		char const *pOverrideDir = CommandLine()->ParmValue( "-basedir" );
		if ( !pOverrideDir || !*pOverrideDir )
		{
			ReportLauncherError( "-basedir requires a directory.", "" );
			return false;
		}
		DWORD j = GetFullPathName( pOverrideDir, sizeof( g_szBasedir ), g_szBasedir, NULL );
		if ( !j || j >= sizeof( g_szBasedir ) )
		{
			ReportLauncherError( "Invalid or excessively long base directory.", pOverrideDir );
			return false;
		}
		while ( j > 3 && g_szBasedir[j-1] == '\\' )
			g_szBasedir[--j] = 0;
	}

	V_FixSlashes( g_szBasedir );
	DWORD attributes = GetFileAttributes( g_szBasedir );
	if ( attributes == INVALID_FILE_ATTRIBUTES || !( attributes & FILE_ATTRIBUTE_DIRECTORY ) )
	{
		ReportLauncherError( "Base directory does not exist or is inaccessible", g_szBasedir );
		return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
// Source application system group (SE2007 launcher/launcher.cpp).
//-----------------------------------------------------------------------------
class CSourceAppSystemGroup : public CSteamAppSystemGroup
{
public:
	virtual bool Create();
	virtual bool PreInit();
	virtual int Main();
	virtual void PostShutdown();
	virtual void Destroy();

private:
	IEngineAPI001 *m_pLegacyEngine;
	vgui::ISurface *m_pSurface;
};

bool CSourceAppSystemGroup::Create()
{
	unsigned long st = Plat_MSTime();

	// The beta engine owns MaterialSystem and VGUI initialization.
	if ( LoadModule( "materialsystem.dll" ) == APP_MODULE_INVALID ||
		 LoadModule( "vguimatsurface.dll" ) == APP_MODULE_INVALID ||
		 LoadModule( "vgui2.dll" ) == APP_MODULE_INVALID )
		return false;

	AppSystemInfo_t appSystems[] =
	{
		{ "engine.dll", VENGINE_LAUNCHER_API_VERSION },
		{ "", "" }
	};

	if ( !AddSystems( appSystems ) )
	{
		// 001 has only Run and must never be registered as an IAppSystem.
		CreateInterfaceFn engineFactory = Sys_GetFactory( "engine.dll" );
		if ( !engineFactory )
			return false;
		m_pLegacyEngine = (IEngineAPI001 *)engineFactory( VENGINE_LAUNCHER_API_VERSION_001, NULL );
		if ( !m_pLegacyEngine )
		{
			ReportLauncherError( "Interface missing", "engine.dll [" VENGINE_LAUNCHER_API_VERSION "]" );
			return false;
		}
	}
	else
	{
		g_pEngineAPI = (IEngineAPI *)FindSystem( VENGINE_LAUNCHER_API_VERSION );
	}
	COM_TimestampedLog( "Ready engine.dll [%s]", g_pEngineAPI ? VENGINE_LAUNCHER_API_VERSION : VENGINE_LAUNCHER_API_VERSION_001 );

	if ( !FindSystem( MATERIAL_SYSTEM_INTERFACE_VERSION ) )
	{
		ReportLauncherError( "Interface missing", "materialsystem.dll [" MATERIAL_SYSTEM_INTERFACE_VERSION "]" );
		return false;
	}
	if ( !FindSystem( VGUI_IVGUI_INTERFACE_VERSION ) )
	{
		ReportLauncherError( "Interface missing", "vgui2.dll [" VGUI_IVGUI_INTERFACE_VERSION "]" );
		return false;
	}

	COM_TimestampedLog( "LoadAppSystems: Took %.4f secs to load libraries and get factories.", ( Plat_MSTime() - st ) * 0.001 );
	return true;
}

bool CSourceAppSystemGroup::PreInit()
{
	// Surface::Init requires the shader API, which this engine initializes itself.
	m_pSurface = (vgui::ISurface *)FindSystem( VGUI_SURFACE_INTERFACE_VERSION );
	if ( !m_pSurface || !m_pSurface->Connect( GetFactory() ) )
	{
		ReportLauncherError( "Connect", VGUI_SURFACE_INTERFACE_VERSION );
		return false;
	}
	COM_TimestampedLog( "Connect %s OK", VGUI_SURFACE_INTERFACE_VERSION );

	if ( g_pEngineAPI )
	{
		StartupInfo_t info;
		info.m_pInstance = GetAppInstance();
		info.m_pBaseDirectory = GetBaseDirectory();
		g_pEngineAPI->SetStartupInfo( info );
	}
	return true;
}

int CSourceAppSystemGroup::Main()
{
	COM_TimestampedLog( "Run %s", g_pEngineAPI ? VENGINE_LAUNCHER_API_VERSION : VENGINE_LAUNCHER_API_VERSION_001 );
	if ( !g_pEngineAPI )
		return m_pLegacyEngine->Run( GetAppInstance(), GetBaseDirectory(), GetFactory() ) ? RUN_RESTART : RUN_OK;

	int nRetval = g_pEngineAPI->Run();
	if ( nRetval < 0 )
		ReportLauncherError( "Run", VENGINE_LAUNCHER_API_VERSION );
	return nRetval;
}

void CSourceAppSystemGroup::PostShutdown()
{
	m_pSurface->Disconnect();
	COM_TimestampedLog( "Disconnect %s", VGUI_SURFACE_INTERFACE_VERSION );
}

void CSourceAppSystemGroup::Destroy()
{
	g_pEngineAPI = NULL;
	m_pLegacyEngine = NULL;
	m_pSurface = NULL;
}

// Remove all but the last -game parameter.
// This is for mods based off something other than Half-Life 2 (like HL2MP mods).
// The Steam UI does 'steam -applaunch 320 -game c:\steam\steamapps\sourcemods\modname', but applaunch inserts
// its own -game parameter, which would supercede the one we really want if we didn't intercede here.
bool RemoveSpuriousGameParameters()
{
	// Find the last -game parameter.
	int nGameArgs = 0;
	const char *pGame = NULL;
	for ( int i=1; i < CommandLine()->ParmCount(); i++ )
	{
		if ( Q_stricmp( CommandLine()->GetParm( i ), "-game" ) == 0 )
		{
			++nGameArgs;
			if ( i + 1 == CommandLine()->ParmCount() )
				break;
			const char *pArg = CommandLine()->GetParm( i+1 );
			if ( !*pArg || *pArg == '-' || *pArg == '+' )
				continue;
			pGame = pArg;
			++i;
		}
	}

	if ( nGameArgs && !pGame )
	{
		ReportLauncherError( "-game requires a game directory.", "" );
		return false;
	}

	const char *pDefaultGame = CommandLine()->ParmValue( "-defaultgamedir", GetGameDirectory() );
	size_t nBaseLen = strlen( GetBaseDirectory() ) + 1;
	if ( nBaseLen + strlen( pDefaultGame ) >= MAX_PATH || ( pGame && nBaseLen + strlen( pGame ) >= MAX_PATH ) )
	{
		ReportLauncherError( "Game directory is too long.", GetBaseDirectory() );
		return false;
	}

	// We only care if > 1 was specified.
	if ( nGameArgs > 1 )
	{
		char lastGameArg[MAX_PATH + 2];
		Q_snprintf( lastGameArg, sizeof( lastGameArg ), "\"%s\"", pGame );
		CommandLine()->RemoveParm( "-game" );
		CommandLine()->AppendParm( "-game", lastGameArg );
	}
	return true;
}

//-----------------------------------------------------------------------------
// Main launcher entry point.
//-----------------------------------------------------------------------------
extern "C" __declspec(dllexport) int LauncherMain( HINSTANCE hInstance, HINSTANCE, LPSTR, int )
{
	SetAppInstance( hInstance );
	if ( !Plat_VerifyHardwareKeyPrompt() )
		return 1;

	SpewOutputFunc_t previous = GetSpewOutputFunc();
	SpewOutputFunc( LauncherDefaultSpewFunc );
	ICommandLine *cmd = CommandLine();
	cmd->CreateCmdLine( g_pVCR->Hook_GetCommandLine() );
	const bool record = cmd->FindParm( "-vcrrecord" ) != 0;
	if ( record || cmd->FindParm( "-vcrplayback" ) )
	{
		const char *filename = cmd->ParmValue( record ? "-vcrrecord" : "-vcrplayback" );
		if ( !filename || !g_pVCR->Start( filename, record, &g_VCRHelpers ) )
		{
			g_pVCR->End();
			ReportLauncherError( "Cannot start VCR recording or playback.", "" );
			SpewOutputFunc( previous );
			return 1;
		}
		cmd->CreateCmdLine( g_pVCR->Hook_GetCommandLine() );
	}

	int nRetval = -1;
	char executablePath[MAX_PATH];
	if ( !UTIL_ComputeBaseDir() || !RemoveSpuriousGameParameters() )
		goto exit;

	if ( !CommandLine()->CheckParm( "-defaultgamedir" ) )
	{
		char quoted[MAX_PATH + 2];
		Q_snprintf( quoted, sizeof( quoted ), "\"%s\"", GetGameDirectory() );
		CommandLine()->AppendParm( "-defaultgamedir", quoted );
	}
	SetGameDirectory( cmd->ParmValue( "-game", cmd->ParmValue( "-defaultgamedir", "hl2" ) ) );
	if ( !FileSystem_GetExecutableDir( executablePath, sizeof( executablePath ) ) )
	{
		ReportLauncherError( "Cannot determine executable directory.", "" );
		goto exit;
	}
	COM_TimestampedLog( "Base=%s Bin=%s Game=%s", GetBaseDirectory(), executablePath, GetGameDirectory() );

	if ( !SetCurrentDirectoryA( GetBaseDirectory() ) )
	{
		ReportLauncherError( "SetCurrentDirectory", GetBaseDirectory(), GetLastError() );
		goto exit;
	}

	WSADATA wsaData;
	if ( int nError = WSAStartup( MAKEWORD( 2, 0 ), &wsaData ) )
	{
		ReportLauncherError( "WSAStartup", "Cannot start Winsock", nError );
		goto exit;
	}

	registry->Init();
	do
	{
		CSourceAppSystemGroup sourceSystems;
		CSteamApplication steamApplication( &sourceSystems );
		nRetval = steamApplication.Run();

		if ( nRetval < 0 )
			break;
		COM_TimestampedLog( "Engine returned %s", nRetval == RUN_RESTART ? "restart" : "exit" );
		if ( nRetval == RUN_RESTART )
		{
			CommandLine()->RemoveParm( "-sw" );
			CommandLine()->RemoveParm( "-startwindowed" );
			CommandLine()->RemoveParm( "-windowed" );
			CommandLine()->RemoveParm( "-window" );
			CommandLine()->RemoveParm( "-full" );
			CommandLine()->RemoveParm( "-fullscreen" );
		}
	} while ( nRetval == RUN_RESTART );

	registry->Shutdown();
	WSACleanup();
	if ( cmd->FindParm( "-leakcheck" ) )
		g_pMemAlloc->DumpStats();

exit:
	COM_TimestampedLog( "Exit %d", nRetval == RUN_OK ? 0 : 1 );
	g_pVCR->End();
	SpewOutputFunc( previous );
	return nRetval == RUN_OK ? 0 : 1;
}
