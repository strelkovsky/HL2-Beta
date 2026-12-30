// Windows client launcher.
#include <windows.h>
#include <objbase.h>
#include <stdio.h>
#include <io.h>
#include "vstdlib/icommandline.h"
#include "tier1/strtools.h"
#include "tier1/tier1.h"
#include "tier2/tier2.h"
#include "tier3/tier3.h"
#include "inputsystem/iinputsystem.h"
#include "engine_launcher_api.h"
#include "shaderapi_selection.h"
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
#include "reslistgenerator.h"
#include "utlrbtree.h"
#include "tier1/utlstring.h"
#include "fmtstr.h"
#include "materialsystem/imaterialsystem.h"
#include "datacache/idatacache.h"
#include "datacache/imdlcache.h"
#include "istudiorender.h"
#include "vphysics_interface.h"
#include "avi/iavi.h"
#include "avi/ibik.h"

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
	else if ( !( CommandLine()->FindParm( "-nomessagebox" ) || CommandLine()->FindParm( "-makereslists" ) ) )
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
		if ( CommandLine()->FindParm( "-nomessagebox" ) || CommandLine()->FindParm( "-makereslists" ) )
		{
			if ( spewType == SPEW_ERROR )
			{
				ReportLauncherError( "Error", pMsg );
				exit( 1 );
			}
			return SPEW_CONTINUE;
		}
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
		if ( CommandLine()->FindParm( "-nomessagebox" ) || CommandLine()->FindParm( "-makereslists" ) )
			return;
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

bool g_bTextMode = false;

BOOL WINAPI MyHandlerRoutine( DWORD dwCtrlType )
{
	TerminateProcess( GetCurrentProcess(), 2 );
	return TRUE;
}

void InitTextMode()
{
	AllocConsole();

	SetConsoleCtrlHandler( MyHandlerRoutine, TRUE );

	freopen( "CONIN$", "rb", stdin );		// reopen stdin handle as console window input
	freopen( "CONOUT$", "wb", stdout );		// reopen stdout handle as console window output
	if ( _fileno( stderr ) < 0 || _isatty( _fileno( stderr ) ) )
		freopen( "CONOUT$", "wb", stderr );
}

void SortResList( char const *pchFileName, char const *pchSearchPath );

#define ALL_RESLIST_FILE	"all.lst"
#define ENGINE_RESLIST_FILE  "engine.lst"

// create file to dump out to
class CLogAllFiles
{
public:
	CLogAllFiles();
	void Init();
	void Shutdown();
	void LogFile( const char *fullPathFileName, const char *options );

private:
	static void LogAllFilesFunc( const char *fullPathFileName, const char *options );
	void LogToAllReslist( char const *line );

	bool		m_bActive;
	char		m_szCurrentDir[_MAX_PATH];

	// persistent across restarts
	CUtlRBTree< CUtlString, int > m_Logged;
	CUtlString	m_sResListDir;
	CUtlString	m_sFullGamePath;
};

static CLogAllFiles g_LogFiles;

static bool AllLogLessFunc( CUtlString const &pLHS, CUtlString const &pRHS )
{
	return Q_stricmp( pLHS.Get(), pRHS.Get() ) < 0;
}

CLogAllFiles::CLogAllFiles() :
	m_bActive( false ),
	m_Logged( 0, 0, AllLogLessFunc )
{
	m_sResListDir = "reslists";
}

void CLogAllFiles::Init()
{
	// Can't do this in edit mode
	if ( CommandLine()->CheckParm( "-edit" ) )
	{
		return;
	}

	if ( !CommandLine()->CheckParm( "-makereslists" ) )
	{
		return;
	}

	m_bActive = true;

	char const *pszDir = NULL;
	if ( CommandLine()->CheckParm( "-reslistdir", &pszDir ) && pszDir )
	{
		char szDir[ MAX_PATH ];
		Q_strncpy( szDir, pszDir, sizeof( szDir ) );
		if ( szDir[0] == '/' || szDir[0] == '\\' || strpbrk( szDir, ":\"" ) || strstr( szDir, ".." ) )
			Error( "Invalid -reslistdir '%s'\n", szDir );
		size_t len = strlen( szDir );
		if ( len && ( szDir[len-1] == '/' || szDir[len-1] == '\\' ) )
			szDir[len-1] = 0;
		Q_strlower( szDir );
		V_FixSlashes( szDir );
		if ( Q_strlen( szDir ) > 0 )
		{
			m_sResListDir = szDir;
		}
	}

	// game directory has not been established yet, must derive ourselves
	char path[MAX_PATH];
	if ( !_fullpath( path, CommandLine()->ParmValue( "-game", "hl2" ), sizeof( path ) ) )
		return;
	V_FixSlashes( path );
	Q_strlower( path );
	m_sFullGamePath = path;

	// create file to dump out to
	char szDir[ MAX_PATH ];
	Q_snprintf( szDir, sizeof( szDir ), "%s\\%s", m_sFullGamePath.String(), m_sResListDir.String() );
	g_pFullFileSystem->CreateDirHierarchy( szDir, "GAME" );

	g_pFullFileSystem->AddLoggingFunc( &LogAllFilesFunc );

	if ( !CommandLine()->FindParm( "-startmap" ) && !CommandLine()->FindParm( "-startstage" ) )
	{
		m_Logged.RemoveAll();
		g_pFullFileSystem->RemoveFile( CFmtStr( "%s\\%s\\%s", m_sFullGamePath.String(), m_sResListDir.String(), ALL_RESLIST_FILE ), "GAME" );
	}

	// The engine reads its previous list when resuming at -startmap.
	if ( CommandLine()->FindParm( "-startmap" ) )
		m_Logged.Insert( CFmtStr( "%s\\%s\\%s", m_sFullGamePath.String(), m_sResListDir.String(), ENGINE_RESLIST_FILE ).Access() );

	::GetCurrentDirectory( sizeof(m_szCurrentDir), m_szCurrentDir );
	Q_strncat( m_szCurrentDir, "\\", sizeof(m_szCurrentDir) );
	Q_strlower( m_szCurrentDir );
}

void CLogAllFiles::Shutdown()
{
	if ( !m_bActive )
		return;

	m_bActive = false;

	if ( CommandLine()->CheckParm( "-makereslists" ) )
	{
		g_pFullFileSystem->RemoveLoggingFunc( &LogAllFilesFunc );
	}

	// Now load and sort all.lst
	SortResList( CFmtStr( "%s\\%s\\%s", m_sFullGamePath.String(), m_sResListDir.String(), ALL_RESLIST_FILE ), "GAME" );
	// Now load and sort engine.lst
	SortResList( CFmtStr( "%s\\%s\\%s", m_sFullGamePath.String(), m_sResListDir.String(), ENGINE_RESLIST_FILE ), "GAME" );

	m_Logged.RemoveAll();
}

void CLogAllFiles::LogToAllReslist( char const *line )
{
	// Open for append, write data, close.
	FileHandle_t fh = g_pFullFileSystem->Open( CFmtStr( "%s\\%s\\%s", m_sFullGamePath.String(), m_sResListDir.String(), ALL_RESLIST_FILE ), "at", "GAME" );
	if ( fh != FILESYSTEM_INVALID_HANDLE )
	{
		g_pFullFileSystem->Write("\"", 1, fh);
		g_pFullFileSystem->Write( line, Q_strlen(line), fh );
		g_pFullFileSystem->Write("\"\n", 2, fh);
		g_pFullFileSystem->Close( fh );
	}
}

void CLogAllFiles::LogFile(const char *fullPathFileName, const char *options)
{
	if ( !m_bActive )
	{
		Assert( 0 );
		return;
	}

	// write out to log file
	Assert( fullPathFileName[1] == ':' );

	int idx = m_Logged.Find( fullPathFileName );
	if ( idx != m_Logged.InvalidIndex() )
	{
		return;
	}

	m_Logged.Insert( fullPathFileName );

	// make it relative to our root directory
	const char *relative = Q_stristr( fullPathFileName, GetBaseDirectory() );
	if ( relative )
	{
		relative += ( Q_strlen( GetBaseDirectory() ) + 1 );

		char rel[ MAX_PATH ];
		Q_strncpy( rel, relative, sizeof( rel ) );
		Q_strlower( rel );
		V_FixSlashes( rel );

		LogToAllReslist( rel );
	}
}

//-----------------------------------------------------------------------------
// Purpose: callback function from filesystem
//-----------------------------------------------------------------------------
void CLogAllFiles::LogAllFilesFunc(const char *fullPathFileName, const char *options)
{
	if ( options[0] == 'r' )
		g_LogFiles.LogFile( fullPathFileName, options );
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
	const char *DetermineDefaultMod();
	const char *DetermineDefaultGame();

	bool m_bCOMInitialized = false;
	const char *m_pEngineVersion;
	IEngineAPI002 *m_pEngineAPI002 = NULL;
	IEngineAPI001 *m_pLegacyEngine = NULL;
};

bool CSourceAppSystemGroup::Create()
{
	m_bCOMInitialized = SUCCEEDED( CoInitialize( NULL ) );

	unsigned long st = Plat_MSTime();

	AppSystemInfo_t appSystems[] =
	{
		{ "engine.dll", CVAR_QUERY_INTERFACE_VERSION },
		{ "inputsystem.dll", INPUTSYSTEM_INTERFACE_VERSION },
		{ "materialsystem.dll", MATERIAL_SYSTEM_INTERFACE_VERSION },
		{ "datacache.dll", DATACACHE_INTERFACE_VERSION },
		{ "datacache.dll", MDLCACHE_INTERFACE_VERSION },
		{ "datacache.dll", STUDIO_DATA_CACHE_INTERFACE_VERSION },
		{ "studiorender.dll", STUDIO_RENDER_INTERFACE_VERSION },
		{ "vphysics.dll", VPHYSICS_INTERFACE_VERSION },
		{ "valve_avi.dll", AVI_INTERFACE_VERSION },
		{ "valve_avi.dll", BIK_INTERFACE_VERSION },
		{ "vguimatsurface.dll", VGUI_SURFACE_INTERFACE_VERSION },
		{ "vgui2.dll", VGUI_IVGUI_INTERFACE_VERSION },
		{ "engine.dll", VENGINE_LAUNCHER_API_VERSION },
		{ "", "" }
	};

	if ( AddSystems( appSystems ) )
	{
		g_pEngineAPI = (IEngineAPI *)FindSystem( VENGINE_LAUNCHER_API_VERSION );
		m_pEngineVersion = VENGINE_LAUNCHER_API_VERSION;
	}
	else
	{
		CreateInterfaceFn engineFactory = Sys_GetFactory( "engine.dll" );
		if ( !engineFactory )
			return false;

		if ( FindSystem( CVAR_QUERY_INTERFACE_VERSION ) )
		{
			if ( !FindSystem( INPUTSYSTEM_INTERFACE_VERSION ) || !FindSystem( MATERIAL_SYSTEM_INTERFACE_VERSION ) ||
				!FindSystem( DATACACHE_INTERFACE_VERSION ) || !FindSystem( MDLCACHE_INTERFACE_VERSION ) ||
				 !FindSystem( STUDIO_DATA_CACHE_INTERFACE_VERSION ) || !FindSystem( STUDIO_RENDER_INTERFACE_VERSION ) ||
				 !FindSystem( VPHYSICS_INTERFACE_VERSION ) ||
				!FindSystem( VGUI_SURFACE_INTERFACE_VERSION ) )
				return false;
			if ( !FindSystem( VGUI_IVGUI_INTERFACE_VERSION ) )
			{
				ReportLauncherError( "Interface missing", "vgui2.dll [" VGUI_IVGUI_INTERFACE_VERSION "]" );
				return false;
			}
		}

		m_pEngineAPI002 = (IEngineAPI002 *)engineFactory( VENGINE_LAUNCHER_API_VERSION_002, NULL );
		if ( m_pEngineAPI002 )
		{
			m_pEngineVersion = VENGINE_LAUNCHER_API_VERSION_002;
			AddSystem( m_pEngineAPI002, m_pEngineVersion );
		}
		else
		{
			// 001 has only Run and must never be registered as an IAppSystem.
			m_pEngineVersion = VENGINE_LAUNCHER_API_VERSION_001;
			m_pLegacyEngine = (IEngineAPI001 *)engineFactory( m_pEngineVersion, NULL );
			if ( !m_pLegacyEngine )
			{
				ReportLauncherError( "Interface missing", "engine.dll [" VENGINE_LAUNCHER_API_VERSION ", 002, 001]" );
				return false;
			}
		}
	}
	COM_TimestampedLog( "Ready engine.dll [%s]", m_pEngineVersion );

	// Engines predating ICvarQuery initialize the material system themselves.
	const bool bHasCvarQuery = FindSystem( CVAR_QUERY_INTERFACE_VERSION ) != NULL;
	if ( !bHasCvarQuery )
	{
		if ( LoadModule( "materialsystem.dll" ) == APP_MODULE_INVALID )
			return false;

		AppSystemInfo_t legacySystems[] =
		{
			{ "inputsystem.dll", INPUTSYSTEM_INTERFACE_VERSION },
			{ "datacache.dll", DATACACHE_INTERFACE_VERSION },
			{ "vphysics.dll", VPHYSICS_INTERFACE_VERSION },
			{ "valve_avi.dll", AVI_INTERFACE_VERSION },
			{ "valve_avi.dll", BIK_INTERFACE_VERSION },
			{ "vguimatsurface.dll", VGUI_SURFACE_INTERFACE_VERSION },
			{ "vgui2.dll", VGUI_IVGUI_INTERFACE_VERSION },
			{ "", "" }
		};
		if ( !AddSystems( legacySystems ) )
			return false;
	}

	IMaterialSystem *pMaterialSystem = (IMaterialSystem*)FindSystem( MATERIAL_SYSTEM_INTERFACE_VERSION );
	if ( !pMaterialSystem )
	{
		ReportLauncherError( "Interface missing", "materialsystem.dll [" MATERIAL_SYSTEM_INTERFACE_VERSION "]" );
		return false;
	}

	if ( bHasCvarQuery )
	{
		pMaterialSystem->SetShaderAPI( SelectShaderAPIDLL() );
	}

	COM_TimestampedLog( "LoadAppSystems: Took %.4f secs to load libraries and get factories.", ( Plat_MSTime() - st ) * 0.001 );
	return true;
}

bool CSourceAppSystemGroup::PreInit()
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
	steamInfo.m_pDirectoryName = DetermineDefaultMod();
	if ( FileSystem_SetupSteamEnvironment( steamInfo ) != FS_OK )
	{
		ReportLauncherError( "GameInfo", FileSystem_GetLastErrorString() );
		return false;
	}

	CFSMountContentInfo fsInfo;
	fsInfo.m_pFileSystem = g_pFullFileSystem;
	fsInfo.m_bToolsMode = false;
	fsInfo.m_pDirectoryName = steamInfo.m_GameInfoPath;
	if ( FileSystem_MountContent( fsInfo ) != FS_OK )
	{
		ReportLauncherError( "FileSystem_MountContent", FileSystem_GetLastErrorString() );
		return false;
	}

	fsInfo.m_pFileSystem->AddSearchPath( "platform", "PLATFORM" );

	reslistgenerator->Init( GetBaseDirectory(), DetermineDefaultMod() );
	reslistgenerator->SetupCommandLine();
	g_LogFiles.Init();

	if ( g_pEngineAPI )
	{
		StartupInfo_t info;
		info.m_pInstance = GetAppInstance();
		info.m_pBaseDirectory = GetBaseDirectory();
		info.m_pInitialMod = DetermineDefaultMod();
		info.m_pInitialGame = DetermineDefaultGame();
		info.m_pParentAppSystemGroup = this;
		info.m_bTextMode = g_bTextMode;

		g_pEngineAPI->SetStartupInfo( info );
	}
	else if ( m_pEngineAPI002 )
	{
		StartupInfo002_t info = { GetAppInstance(), GetBaseDirectory() };
		m_pEngineAPI002->SetStartupInfo( info );
	}
	return true;
}

int CSourceAppSystemGroup::Main()
{
	if ( reslistgenerator->IsActive() && CommandLine()->FindParm( "-collate" ) )
		return RUN_OK;

	COM_TimestampedLog( "Run %s", m_pEngineVersion );
	if ( m_pLegacyEngine )
		return m_pLegacyEngine->Run( GetAppInstance(), GetBaseDirectory(), GetFactory() ) ? RUN_RESTART : RUN_OK;

	int nRetval = g_pEngineAPI ? g_pEngineAPI->Run() : m_pEngineAPI002->Run();
	if ( nRetval < 0 )
		ReportLauncherError( "Run", m_pEngineVersion );
	else if ( m_pEngineAPI002 )
		return nRetval == RUN_RESTART_002 ? RUN_RESTART : RUN_OK;
	return nRetval;
}

void CSourceAppSystemGroup::PostShutdown()
{
	g_LogFiles.Shutdown();
	reslistgenerator->Shutdown();
	DisconnectTier3Libraries();
	DisconnectTier2Libraries();
	ConVar_Unregister( );
	DisconnectTier1Libraries();
}

void CSourceAppSystemGroup::Destroy()
{
	// AppSystemGroup skips PostShutdown if PreInit failed.
	if ( GetErrorStage() == PREINITIALIZATION )
	{
		DisconnectTier3Libraries();
		DisconnectTier2Libraries();
		ConVar_Unregister( );
		DisconnectTier1Libraries();
	}

	g_pEngineAPI = NULL;
	m_pEngineAPI002 = NULL;
	m_pLegacyEngine = NULL;

	if ( m_bCOMInitialized )
		CoUninitialize();
}

const char *CSourceAppSystemGroup::DetermineDefaultMod()
{
	return CommandLine()->ParmValue( "-game", DetermineDefaultGame() );
}

const char *CSourceAppSystemGroup::DetermineDefaultGame()
{
	return CommandLine()->ParmValue( "-defaultgamedir", "hl2" );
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

	g_bTextMode = CommandLine()->CheckParm( "-textmode" ) != NULL;
	if ( g_bTextMode )
		InitTextMode();

	if ( CommandLine()->CheckParm( "-low" ) )
	{
		SetPriorityClass( GetCurrentProcess(), IDLE_PRIORITY_CLASS );
	}
	else if ( CommandLine()->CheckParm( "-high" ) )
	{
		SetPriorityClass( GetCurrentProcess(), HIGH_PRIORITY_CLASS );
	}

	registry->Init();
	do
	{
		bool bAutoConfig = CommandLine()->FindParm( "-autoconfig" ) != 0;
		CSourceAppSystemGroup sourceSystems;
		CSteamApplication steamApplication( &sourceSystems );
		nRetval = steamApplication.Run();
		if ( nRetval == INIT_RESTART && sourceSystems.GetErrorStage() == CAppSystemGroup::INITIALIZATION )
			nRetval = RUN_RESTART;

		if ( nRetval < 0 )
			break;
		if ( nRetval != RUN_RESTART && reslistgenerator->ShouldContinue() )
		{
			nRetval = RUN_RESTART;
			continue;
		}

		COM_TimestampedLog( "Engine returned %s", nRetval == RUN_RESTART ? "restart" : "exit" );
		if ( nRetval == RUN_RESTART )
		{
			// Remove any overrides in case settings changed
			CommandLine()->RemoveParm( "-w" );
			CommandLine()->RemoveParm( "-h" );
			CommandLine()->RemoveParm( "-width" );
			CommandLine()->RemoveParm( "-height" );
			CommandLine()->RemoveParm( "-sw" );
			CommandLine()->RemoveParm( "-startwindowed" );
			CommandLine()->RemoveParm( "-windowed" );
			CommandLine()->RemoveParm( "-window" );
			CommandLine()->RemoveParm( "-full" );
			CommandLine()->RemoveParm( "-fullscreen" );
			CommandLine()->RemoveParm( "-dxlevel" );
			CommandLine()->RemoveParm( "-freq" );
			CommandLine()->RemoveParm( "-refresh" );
			CommandLine()->RemoveParm( "-refreshrate" );
			CommandLine()->RemoveParm( "-mat_antialias" );
			CommandLine()->RemoveParm( "-mat_aaquality" );
			// Keep -autoconfig when HandleSetModeError just requested it.
			if ( bAutoConfig && !CommandLine()->FindParm( "-safe" ) )
				CommandLine()->RemoveParm( "-autoconfig" );
			CommandLine()->RemoveParm( "+mat_hdr_level" );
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
