#include "winquake.h"
#include <conio.h>
#include "sys.h"
#include "quakedef.h"
#include "MapReslistGenerator.h"
#include "idedicatedexports.h"
#include "engine_launcher_api.h"
#include "shaderapi_selection.h"
#include "appframework/IAppSystemGroup.h"
#include "tier3/tier3.h"
#include "inputsystem/iinputsystem.h"
#include "gl_shader.h"
#include "gl_matsysiface.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/materialsystem_config.h"
#include "vstdlib/cvar.h"
#include "tgawriter.h"
#include "eiface.h"
#include "IHammer.h"
#include "sys_dll.h"
#include "ivideomode.h"
#include "common.h"
#include "iregistry.h"
#include "keys.h"
#include "cdll_engine_int.h"
#include "traceinit.h"
#include "iengine.h"
#include "igame.h"
#include "tier0/vcrmode.h"
#include "engine_hlds_api.h"
#include "filesystem_engine.h"
#include "filesystem_init.h"
#include "filesystem.h"
#include "datacache/idatacache.h"
#include "datacache/imdlcache.h"
#include "SoundEmitterSystem/isoundemittersystembase.h"
#include "scenefilecache/ISceneFileCache.h"
#include "istudiorender.h"
#include "vphysics_interface.h"
#include "console.h"
#include "vstdlib/ICommandLine.h"
#include "tier0/minidump.h"
#ifndef SWDS
#include "sys_mainwind.h"
#include "vgui/isystem.h"
#include "vgui/IVGui.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "vgui_controls/controls.h"
#endif

void ConnectMDLCacheNotify();
void DisconnectMDLCacheNotify();

IPhysics *g_pPhysics = NULL;
IHammer *g_pHammer = NULL;
IDedicatedExports *dedicated = NULL;
void Host_ReadPreStartupConfiguration();
	
extern void	(*VID_FlipScreen)( void );
int		(*D_SurfaceCacheForRes)(int width, int height);
extern void	(*Launcher_ConsolePrintf)(char *fmt, ...);

void GameSetState(int iState );
void Host_GetHostInfo(float *fps, int *nActive, int *nMaxPlayers, char *pszMap, int maxlen );
void Sys_InitFloatTime (void);
void Sys_ShutdownFloatTime(void);
void SeedRandomNumberGenerator(void);
const char *Key_BindingForKey( int keynum );
char *Key_KeynumToString (int keynum);
int			LoadGame(const char *pName);
BOOL		SaveGame(const char *pszSlot, const char *pszComment);
void COM_ShutdownFileSystem( void );
void COM_InitFilesystem( const char *pFullModPath );

#ifdef _WIN32
void VGui_GetMouse();
void VGui_ReleaseMouse();
int GL_SetMode (HWND mainwindow, HDC *pmaindc, HGLRC *pbaseRC, int fD3D, const char *pszDriver, const char *pszCmdLine );
void GL_Shutdown (HWND hwnd, HDC hdc, HGLRC hglrc);
BOOL  ( WINAPI * qwglSwapBuffers)(HDC);
#endif

void MaskExceptions (void);

extern int	gD3DMode;

#ifdef _WIN32
HWND				*pmainwindow = NULL;
#endif

#ifndef SWDS

//-----------------------------------------------------------------------------
// Purpose: exports an interface that can be used by the launcher to run the engine
//			this is the exported function when compiled as a blob
//-----------------------------------------------------------------------------
void EXPORT F( IEngineAPI001 **api )
{
	*api = ( IEngineAPI001 * )(Sys_GetFactoryThis()(VENGINE_LAUNCHER_API_VERSION_001, NULL));
}

#endif // SWDS

#ifndef SWDS
HGLRC	baseRC;
HDC		maindc;

void Sys_VID_FlipScreen( void )
{
#if defined( GLQUAKE )
	qwglSwapBuffers( maindc );
#else
	videomode->FlipScreen();
#endif
}
#endif

#define SURFCACHE_SIZE_AT_320X200	1024*1024

int Sys_GetSurfaceCacheSize(int width, int height)
{
	int size, pix;

	const char *pCacheSize = CommandLine()->ParmValue("-surfcachesize");
	if ( pCacheSize )
	{
		size = atoi( pCacheSize ) * 1024;
		return size;
	}
	
	size = SURFCACHE_SIZE_AT_320X200 * 3;
	pix = width*height*2;

	if (pix > 64000)
	{
		size += (pix-64000)*3;
	}

	return size;
}

#ifndef SWDS
void Sys_GetCDKey( char *pszCDKey, int *nLength, int *bDedicated )
{
	char key[ 32 ];
	Q_strncpy( key, registry->ReadString( "key", "" ), 31 );
	key[ 31 ] = 0;

	strcpy( pszCDKey, key );
	if ( nLength )
	{
		*nLength = strlen( key );
	}
	if ( bDedicated )
	{
		*bDedicated = false;
	}
}
#endif

extern qboolean cs_initialized;
extern int			lowshift;
extern double		pfreq;
static char	*empty_string = "";


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
extern void SCR_UpdateScreen(void);
extern qboolean g_bMajorMapChange; 
extern qboolean g_bPrintingKeepAliveDots;

void Sys_ShowProgressTicks(char* specialProgressMsg)
{
#ifdef LATER
#define MAX_NUM_TICS 40

	static long numTics = 0;

	// Nothing to do if not using Steam
	if ( ! COM_CheckParm(STEAM_PARM) )
		return;

	// Update number of tics to show...
	numTics++;
	if ( isDedicated )
	{
		if ( g_bMajorMapChange )
		{
			g_bPrintingKeepAliveDots = TRUE;
			Sys_Printf(".");
		}
	}
	else
	{
		int i;
		int numTicsToPrint = numTics % (MAX_NUM_TICS-1);
		char msg[MAX_NUM_TICS+1];

		Q_strncpy(msg, ".", sizeof(msg)-1);
		msg[sizeof(msg)-1] = '\0';

		// Now add in the growing number of tics...
		for ( i = 1 ; i < numTicsToPrint ; i++ )
		{
			strncat(msg, ".", sizeof(msg)-1);
			msg[sizeof(msg)-1] = '\0';
		}

		Cvar_Set("scr_connectmsg1", msg);
		Cvar_Set("scr_connectmsg2", "Downloading resources...");
		SCR_UpdateScreen();
	}
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void ClearIOStates( void )
{
#ifndef SWDS
	int		i;
	
	// send an up event for each key, to make sure the server clears them all
	for (i=0 ; i<256 ; i++)
	{
		Key_Event( i, false );
	}
	
	Key_ClearStates ();
	if ( g_ClientDLL )  g_ClientDLL->IN_ClearStates ();
#endif
}

#ifndef SWDS
#include "gl_matsysiface.h"
#endif

//-----------------------------------------------------------------------------
// Inner loop: initialize and shut down the systems shared by the game DLLs.
//-----------------------------------------------------------------------------
class CModAppSystemGroup : public CAppSystemGroup
{
	typedef CAppSystemGroup BaseClass;
public:
	// constructor
	CModAppSystemGroup( bool bServerOnly, CAppSystemGroup *pParentAppSystem = NULL )
		: BaseClass( pParentAppSystem ),
		m_bServerOnly( bServerOnly ), m_bOwnsCvar( !g_pCVar )
	{
		// The dedicated launcher supplies a factory instead of a parent group.
		if ( !pParentAppSystem )
			LoadModule( g_AppSystemFactory );
	}

	CreateInterfaceFn GetFactory()
	{
		return CAppSystemGroup::GetFactory();
	}

	// Methods of IAppSystemGroup
	virtual bool Create();
	virtual bool PreInit();
	virtual int Main();
	virtual void PostShutdown();
	virtual void Destroy();

private:

	bool IsServerOnly() const
	{
		return m_bServerOnly;
	}
	bool ModuleAlreadyInList( CUtlVector< AppSystemInfo_t >& list, const char *moduleName, const char *interfaceName );

	bool AddLegacySystems();
	bool	m_bServerOnly;
	bool	m_bOwnsCvar;
};

//-----------------------------------------------------------------------------
// The SDK launches the game with the full path to gameinfo.txt, so we need
// to strip off the path.
//-----------------------------------------------------------------------------
const char *GetModDirFromPath( const char *pszPath )
{
	char *pszSlash = Q_strrchr( pszPath, '\\' );
	if ( pszSlash )
	{
		return pszSlash + 1;
	}
	else if ( ( pszSlash  = Q_strrchr( pszPath, '/' ) ) != NULL )
	{
		return pszSlash + 1;
	}

	// Must just be a mod directory already.
	return pszPath;
}

#ifndef SWDS

//-----------------------------------------------------------------------------
// 001 and 002 have no parent group. ICvar must be available before ModInit
// so the material system can register and configure its own ConVars.
//-----------------------------------------------------------------------------
class CLegacyAppSystemGroup : public CDefaultAppSystemGroup< CAppSystemGroup >
{
public:
	using CAppSystemGroup::GetFactory;

	virtual bool Create()
	{
		LoadModule( g_AppSystemFactory );
		if ( !g_pCVar && ( !AddSystem( LoadModule( VStdLib_GetICVarFactory() ), CVAR_INTERFACE_VERSION ) ||
			!AddSystem( LoadModule( Sys_GetFactoryThis() ), CVAR_QUERY_INTERFACE_VERSION ) ) )
			return false;
		if ( !g_pInputSystem && !AddSystem( LoadModule( "inputsystem.dll" ), INPUTSYSTEM_INTERFACE_VERSION ) )
			return false;
		if ( !g_pDataCache && !AddSystem( LoadModule( "datacache.dll" ), DATACACHE_INTERFACE_VERSION ) )
			return false;
		if ( !g_pMDLCache )
		{
			AppModule_t dataCache = LoadModule( "datacache.dll" );
			if ( !AddSystem( dataCache, MDLCACHE_INTERFACE_VERSION ) ||
				 !AddSystem( dataCache, STUDIO_DATA_CACHE_INTERFACE_VERSION ) )
				return false;
		}
		if ( !g_pStudioRender && !AddSystem( LoadModule( "studiorender.dll" ), STUDIO_RENDER_INTERFACE_VERSION ) )
			return false;
		if ( !g_pPhysics && !AddSystem( LoadModule( "vphysics.dll" ), VPHYSICS_INTERFACE_VERSION ) )
			return false;
		if ( !g_pMatSystemSurface && !AddSystem( LoadModule( "vguimatsurface.dll" ), VGUI_SURFACE_INTERFACE_VERSION ) )
			return false;
		return g_pVGui || AddSystem( LoadModule( "vgui2.dll" ), VGUI_IVGUI_INTERFACE_VERSION );
	}

	virtual bool PreInit()
	{
		CreateInterfaceFn factory = GetFactory();
		if ( !g_pCVar )
		{
			DisconnectTier1Libraries();
			ConnectTier1Libraries( &factory, 1 );
		}
		g_pInputSystem = (IInputSystem *)factory( INPUTSYSTEM_INTERFACE_VERSION, NULL );
		if ( !g_pMatSystemSurface || !g_pVGui || !g_pDataCache || !g_pMDLCache || !g_pStudioRender || !g_pPhysicsCollision )
		{
			DisconnectTier3Libraries();
			ConnectTier3Libraries( &factory, 1 );
		}
		return g_pCVar && g_pInputSystem && g_pMatSystemSurface && g_pVGui;
	}

	virtual int Main() { return 0; }
};

//-----------------------------------------------------------------------------
// Main engine interface to launcher + tools
//-----------------------------------------------------------------------------
class CEngineAPI : public CTier3AppSystem< IEngineAPI >, public IEngineAPI001
{
	typedef CTier3AppSystem< IEngineAPI > BaseClass;

public:
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

	// This function must be called before init
	virtual void SetStartupInfo( StartupInfo_t &info );

	virtual int Run( );

	// Sets the engine to run in a particular editor window
	virtual void SetEngineWindow( void *hWnd );

	// Posts a console command
	virtual void PostConsoleCommand( const char *pConsoleCommand );

	// Are we running the simulation?
	virtual bool IsRunningSimulation( ) const;

	// Start/stop running the simulation
	virtual void ActivateSimulation( bool bActive );

	// Reset the map we're on
	virtual void SetMap( const char *pMapName );

	virtual bool Run( void *instance, char *basedir, CreateInterfaceFn launcherFactory );

	bool MainLoop();

private:
	int RunListenServer();

	bool InitRegistry( const char *pModName );
	void ShutdownRegistry();
	bool OnStartup( void *pInstance, const char *pStartupModName );
	void OnShutdown();

	// Initialization, shutdown of a mod.
	bool ModInit( const char *pModName, const char *pGameDir );
	void ModShutdown();
	InitReturnVal_t HandleSetModeError();

	void PumpMessages();
	void PumpMessagesEditMode( bool &bIdle, long &lIdleCount );

	void *m_hEditorHWnd;
	StartupInfo_t m_StartupInfo;
	bool m_bOwnsMaterialSystem;
	CLegacyAppSystemGroup *m_pLegacySystems;
};

static CEngineAPI s_EngineAPI;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CEngineAPI, IEngineAPI, VENGINE_LAUNCHER_API_VERSION, s_EngineAPI );
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CEngineAPI, IEngineAPI001, VENGINE_LAUNCHER_API_VERSION_001, s_EngineAPI );

// 002 shares the engine instance, but has its own startup record and Run results.
class CEngineAPI002 : public IEngineAPI002
{
public:
	bool Connect( CreateInterfaceFn factory ) override { return s_EngineAPI.Connect( factory ); }
	void Disconnect() override { s_EngineAPI.Disconnect(); }
	void *QueryInterface( const char *pName ) override { return s_EngineAPI.QueryInterface( pName ); }
	InitReturnVal_t Init() override { return s_EngineAPI.Init(); }
	void Shutdown() override { s_EngineAPI.Shutdown(); }

	void SetStartupInfo( StartupInfo002_t &info ) override
	{
		StartupInfo_t startup = { info.m_pInstance, info.m_pBaseDirectory };
		s_EngineAPI.SetStartupInfo( startup );
	}

	int Run() override
	{
		int result = s_EngineAPI.Run();
		if ( result == RUN_RESTART )
			return RUN_RESTART_002;
		return result == RUN_OK ? RUN_OK_002 : result;
	}
};

EXPOSE_SINGLE_INTERFACE( CEngineAPI002, IEngineAPI002, VENGINE_LAUNCHER_API_VERSION_002 );

bool CEngineAPI::Connect( CreateInterfaceFn factory )
{
	if ( !factory )
		return false;

	// Store off the app system factory...
	g_AppSystemFactory = factory;

	if ( !BaseClass::Connect( factory ) )
		return false;

	g_pFileSystem = g_pFullFileSystem;
	if ( !g_pFileSystem )
	{
		BaseClass::Disconnect();
		g_AppSystemFactory = NULL;
		return false;
	}

	g_pFileSystem->SetWarningFunc( Warning );
	TGAWriter::SetFileSystem( factory );

	// Launchers 001/002 and older editor hosts load the DLL without adding it as a system.
	m_bOwnsMaterialSystem = materials && !g_pMaterialSystemHardwareConfig;
	g_pPhysics = (IPhysics*)factory( VPHYSICS_INTERFACE_VERSION, NULL );
	if ( !g_pDataCache || !g_pMDLCache || !g_pStudioRender || !g_pPhysics || !g_pInputSystem || !g_pMatSystemSurface || !g_pVGui || ( m_bOwnsMaterialSystem && !g_pCVar ) )
	{
		m_pLegacySystems = new CLegacyAppSystemGroup;
		if ( m_pLegacySystems->Startup() != INIT_OK )
		{
			m_bOwnsMaterialSystem = false;
			Disconnect();
			return false;
		}
		factory = m_pLegacySystems->GetFactory();
		g_pPhysics = (IPhysics*)factory( VPHYSICS_INTERFACE_VERSION, NULL );
	}

	if ( m_bOwnsMaterialSystem )
	{
		materials->SetShaderAPI( SelectShaderAPIDLL() );
		if ( !materials->Connect( factory ) )
		{
			m_bOwnsMaterialSystem = false;
			Disconnect();
			return false;
		}
		g_pMaterialSystemHardwareConfig = materials->GetHardwareConfig( MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, NULL );
	}

	if ( !g_pDataCache || !g_pMDLCache || !g_pStudioRender || !g_pPhysics || !Shader_Connect( true ) )
	{
		Disconnect();
		return false;
	}

	g_pHammer = (IHammer *)factory( INTERFACEVERSION_HAMMER, NULL );
	ConnectMDLCacheNotify();
	return true;
}

void CEngineAPI::Disconnect()
{
	if ( g_pMDLCache )
		DisconnectMDLCacheNotify();

	// A failed startup can skip RunListenServer and OnShutdown.
	if ( g_AppSystemFactory && m_StartupInfo.m_pBaseDirectory )
	{
		TRACESHUTDOWN( COM_ShutdownFileSystem() );
	}

	g_pHammer = NULL;
	g_pPhysics = NULL;

	Shader_Disconnect();
	if ( m_bOwnsMaterialSystem )
	{
		materials->Disconnect();
		m_bOwnsMaterialSystem = false;
	}
	if ( m_pLegacySystems )
	{
		m_pLegacySystems->Shutdown();
		delete m_pLegacySystems;
		m_pLegacySystems = NULL;
	}

	g_pFileSystem = NULL;

	BaseClass::Disconnect();

	g_AppSystemFactory = NULL;
	m_StartupInfo = {};
}

void *CEngineAPI::QueryInterface( const char *pInterfaceName )
{
	CreateInterfaceFn factory = Sys_GetFactoryThis();
	return factory( pInterfaceName, NULL );
}

void CEngineAPI::SetStartupInfo( StartupInfo_t &info )
{
	// Set up the engineparms_t which contains global information about the mod
	host_parms.basedir = const_cast<char*>( info.m_pBaseDirectory );

	// Copy off all the startup info
	m_StartupInfo = info;
	g_bTextMode = info.m_bTextMode;
	if ( m_pLegacySystems )
		m_StartupInfo.m_pParentAppSystemGroup = m_pLegacySystems;

	// 001 and 002 only supply the instance and base directory.
	if ( !m_StartupInfo.m_pInitialGame )
		m_StartupInfo.m_pInitialGame = CommandLine()->ParmValue( "-defaultgamedir", "hl2" );
	if ( !m_StartupInfo.m_pInitialMod )
		m_StartupInfo.m_pInitialMod = CommandLine()->ParmValue( "-game", m_StartupInfo.m_pInitialGame );

	if ( m_StartupInfo.m_pBaseDirectory )
	{
		// Needs to be done prior to init material system config
		Q_strncpy( com_defaultgamedir, m_StartupInfo.m_pInitialGame, sizeof( com_defaultgamedir ) );
		TRACEINIT( COM_InitFilesystem( m_StartupInfo.m_pInitialMod ), COM_ShutdownFileSystem() );
	}
}

InitReturnVal_t CEngineAPI::Init()
{
	if ( !g_AppSystemFactory || !m_StartupInfo.m_pBaseDirectory )
		return INIT_FAILED;

	InitReturnVal_t nRetVal = BaseClass::Init();
	if ( nRetVal != INIT_OK )
		return nRetVal;

	m_hEditorHWnd = NULL;

	if ( m_bOwnsMaterialSystem && materials->Init() != INIT_OK )
	{
		BaseClass::Shutdown();
		return INIT_FAILED;
	}

	SetupFPUControlWord();
	VideoMode_Create();
	if ( !OnStartup( m_StartupInfo.m_pInstance, m_StartupInfo.m_pInitialMod ) )
	{
		VideoMode_Destroy();
		if ( m_bOwnsMaterialSystem )
			materials->Shutdown();
		BaseClass::Shutdown();
		return INIT_FAILED;
	}
	return INIT_OK;
}

void CEngineAPI::Shutdown()
{
	// The parent may fail its own startup after Init and never enter Run.
	if ( g_AppSystemFactory )
	{
		OnShutdown();
		g_AppSystemFactory = NULL;
	}
	if ( m_bOwnsMaterialSystem )
		materials->Shutdown();
	VideoMode_Destroy();
	BaseClass::Shutdown();
}

//-----------------------------------------------------------------------------
// Sets the engine to run in a particular editor window
//-----------------------------------------------------------------------------
void CEngineAPI::SetEngineWindow( void *hWnd )
{
	if ( !InEditMode() || !videomode || !game->GetMainWindow() || ( hWnd && !IsWindow( (HWND)hWnd ) ) )
		return;

	// Detach input from the previous editor window
	game->InputDetachFromGameWindow();

	m_hEditorHWnd = hWnd;
	videomode->SetGameWindow( m_hEditorHWnd );
}


//-----------------------------------------------------------------------------
// Posts a console command
//-----------------------------------------------------------------------------
void CEngineAPI::PostConsoleCommand( const char *pCommand )
{
	if ( !pCommand || !*pCommand )
		return;

	Cbuf_AddText( pCommand );
	if ( pCommand[strlen( pCommand ) - 1] != '\n' )
		Cbuf_AddText( "\n" );
}


//-----------------------------------------------------------------------------
// Is the engine currently running?
//-----------------------------------------------------------------------------
bool CEngineAPI::IsRunningSimulation() const
{
	return (eng->GetState() == IEngine::DLL_ACTIVE);
}


//-----------------------------------------------------------------------------
// Reset the map we're on
//-----------------------------------------------------------------------------
void CEngineAPI::SetMap( const char *pMapName )
{
	if ( !pMapName || !*pMapName )
		return;

	char buf[MAX_PATH];
	Q_snprintf( buf, MAX_PATH, "map %s", pMapName );
	PostConsoleCommand( buf );
}


//-----------------------------------------------------------------------------
// Start/stop running the simulation
//-----------------------------------------------------------------------------
void CEngineAPI::ActivateSimulation( bool bActive )
{
	// FIXME: Not sure what will happen in this case
	if ( ( eng->GetState() != IEngine::DLL_ACTIVE )	&&
		 ( eng->GetState() != IEngine::DLL_PAUSED ) )
	{
		return;
	}

	bool bCurrentlyActive = (eng->GetState() != IEngine::DLL_PAUSED);
	if ( bActive == bCurrentlyActive )
		return;

	// FIXME: Should attachment/detachment be part of the state machine in IEngine?
	if ( !bActive )
	{
		eng->SetNextState( IEngine::DLL_PAUSED );

		// Detach input from the previous editor window
		game->InputDetachFromGameWindow();
	}
	else
	{
		// Start accepting input from the new window
		if ( game->InputAttachToGameWindow() )
			eng->SetNextState( IEngine::DLL_ACTIVE );
	}
}


CUtlVector<char> g_TextModeLine;

int NextGetch()
{
	return _kbhit() ? _getch() : -1;
}

void EatTextModeKeyPresses()
{
	if ( !g_bTextMode )
		return;

	int ch;
	while ( (ch = NextGetch()) != -1 )
	{
		if ( ch == 8 )
		{
			// Backspace..
			if ( g_TextModeLine.Count() )
			{
				g_TextModeLine.Remove( g_TextModeLine.Count() - 1 );
			}
		}
		else if ( ch == '\r' )
		{
			// Finish the line.
			if ( g_TextModeLine.Count() )
			{
				g_TextModeLine.AddMultipleToTail( 2, "\n" );
				Cbuf_AddText( g_TextModeLine.Base() );
				g_TextModeLine.Purge();
			}
			printf( "\n" );
		}
		else
		{
			g_TextModeLine.AddToTail( (char)ch );
		}

		printf( "%c", ch );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Message pump when running stand-alone
//-----------------------------------------------------------------------------
void CEngineAPI::PumpMessages()
{
	MSG msg;
	while ( PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ) )
	{
		if ( msg.message == WM_QUIT )
		{
			eng->SetQuitting( IEngine::QUIT_TODESKTOP );
			break;
		}
		TranslateMessage( &msg );
		DispatchMessageW( &msg );
	}

	g_pInputSystem->PollInputState();
	SetupFPUControlWord();
	EatTextModeKeyPresses();
	game->DispatchAllStoredGameMessages();
}

void CEngineAPI::PumpMessagesEditMode( bool &bIdle, long &lIdleCount )
{
	MSG msg;

	if ( bIdle && !g_pHammer->HammerOnIdle( lIdleCount++ ) )
	{
		bIdle = false;
	}

	g_pInputSystem->PollInputState();

	while ( PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE) )
	{
		if ( msg.message == WM_QUIT )
		{
			eng->SetQuitting( IEngine::QUIT_TODESKTOP );
			break;
		}

		if ( !g_pHammer->HammerPreTranslateMessage(&msg) )
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}

		// Reset idle state after pumping idle message.
		if ( g_pHammer->HammerIsIdleMessage(&msg) )
		{
			bIdle = true;
			lIdleCount = 0;
		}
	}

	SetupFPUControlWord();
	game->DispatchAllStoredGameMessages();
}

bool CEngineAPI::MainLoop()
{
	bool bIdle = true;
	long lIdleCount = 0;

	// Main message pump
	while ( true )
	{
		// Pump messages unless someone wants to quit
		if ( eng->GetQuitting() != IEngine::QUIT_NOTQUITTING )
		{
			if ( eng->GetQuitting() != IEngine::QUIT_TODESKTOP )
				return true;
			return false;
		}

		// Pump the message loop
		if ( !InEditMode() )
		{
			PumpMessages();
		}
		else
		{
			PumpMessagesEditMode( bIdle, lIdleCount );
		}

		// Run engine frame + hammer frame
		if ( !InEditMode() || m_hEditorHWnd )
		{
			g_pVCR->SyncToken( "Frame" );
			eng->Frame();
		}

		if ( InEditMode() )
		{
			g_pHammer->RunFrame();
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// Registry settings are per mod. Keep Beta separate from installed Source games.
//-----------------------------------------------------------------------------
bool CEngineAPI::InitRegistry( const char *pModName )
{
	char szRegSubPath[MAX_PATH];
	Q_snprintf( szRegSubPath, sizeof(szRegSubPath), "%s\\%s", "Half-Life", pModName );
	return registry->Init( szRegSubPath );
}

void CEngineAPI::ShutdownRegistry( )
{
	registry->Shutdown( );
}

//-----------------------------------------------------------------------------
// One-time setup, based on the initially selected mod
//-----------------------------------------------------------------------------
bool CEngineAPI::OnStartup( void *pInstance, const char *pStartupModName )
{
	COM_TimestampedLog( "game->Init" );

	// This has to happen before CreateGameWindow to set up the instance.
	if ( !game->Init( pInstance ) )
		return false;

	char szPath[MAX_PATH];
	Q_strncpy( szPath, pStartupModName, sizeof( szPath ) );
	V_FixSlashes( szPath );
	COM_StripTrailingSlash( szPath );
	if ( !InitRegistry( GetModDirFromPath( szPath ) ) )
	{
		game->Shutdown();
		return false;
	}

	COM_TimestampedLog( "videomode->Init" );
	if ( !videomode->Init( ) )
	{
		ShutdownRegistry();
		game->Shutdown();
		return false;
	}

	materials->ModInit();
	InitMaterialSystemConfig( InEditMode() );
	ShutdownRegistry();
	return true;
}

//-----------------------------------------------------------------------------
// One-time shutdown (shuts down stuff set up in OnStartup)
//-----------------------------------------------------------------------------
void CEngineAPI::OnShutdown()
{
	if ( videomode )
	{
		videomode->Shutdown();
	}

	// Shut down the game
	game->Shutdown();

	materials->ModShutdown();
	TRACESHUTDOWN( COM_ShutdownFileSystem() );
}

//-----------------------------------------------------------------------------
// Initialization, shutdown of a mod.
//-----------------------------------------------------------------------------
bool CEngineAPI::ModInit( const char *pModName, const char *pGameDir )
{
	// Set up the engineparms_t which contains global information about the mod
	char szPath[MAX_PATH];
	Q_strncpy( szPath, pModName, sizeof( szPath ) );
	V_FixSlashes( szPath );
	COM_StripTrailingSlash( szPath );
	if ( !InitRegistry( GetModDirFromPath( szPath ) ) )
		return false;
	host_parms.mod = COM_StringCopy( GetModDirFromPath( szPath ) );
	host_parms.game = COM_StringCopy( pGameDir );

	MapReslistGenerator_Init();
	Host_ReadPreStartupConfiguration();

	Con_BeginEarlyCapture();
	bool bSuccess = videomode->CreateGameWindow( g_pMaterialSystemConfig->m_VideoMode.m_Width,
		g_pMaterialSystemConfig->m_VideoMode.m_Height, g_pMaterialSystemConfig->Windowed() );
	Con_EndEarlyCapture();
	return bSuccess;
}

void CEngineAPI::ModShutdown()
{
	MapReslistGenerator_Shutdown();
	COM_StringFree( host_parms.mod );
	COM_StringFree( host_parms.game );
	host_parms.mod = host_parms.game = NULL;

	// Stop accepting input from the window
	game->InputDetachFromGameWindow();
	ShutdownRegistry();
}

InitReturnVal_t CEngineAPI::HandleSetModeError()
{
	// show an error, see if the user wants to restart
	if ( CommandLine()->FindParm( "-safe" ) )
	{
		Sys_MessageBox( "Failed to set video mode in safe mode.\n", "Video mode error", false );
		return INIT_FAILED;
	}

	if ( CommandLine()->FindParm( "-autoconfig" ) )
	{
		if ( Sys_MessageBox( "Failed to set video mode - falling back to safe mode settings.\n\nGame will now restart with the new video settings.", "Video - safe mode fallback", true ))
		{
			CommandLine()->AppendParm( "-safe", NULL );
			return (InitReturnVal_t)INIT_RESTART;
		}
		return INIT_FAILED;
	}

	if ( Sys_MessageBox( "Failed to set video mode - resetting to defaults.\n\nGame will now restart with the new video settings.", "Video mode warning", true ) )
	{
		CommandLine()->AppendParm( "-autoconfig", NULL );
		return (InitReturnVal_t)INIT_RESTART;
	}

	return INIT_FAILED;
}

//-----------------------------------------------------------------------------
// Purpose: Main loop for non-dedicated servers
//-----------------------------------------------------------------------------
int CEngineAPI::RunListenServer()
{
	//
	// NOTE: Systems set up here should depend on the mod
	// Systems which are mod-independent should be set up in the launcher or Init()
	//

	int nRunResult = -1;

	// Happens every time we start up and shut down a mod
	if ( ModInit( m_StartupInfo.m_pInitialMod, m_StartupInfo.m_pInitialGame ) )
	{
		CModAppSystemGroup modAppSystemGroup( false, m_StartupInfo.m_pParentAppSystemGroup );

		// Store off the app system factory...
		g_AppSystemFactory = modAppSystemGroup.GetFactory();

		nRunResult = modAppSystemGroup.Run();
	}
	else if ( host_parms.mod && eng->GetQuitting() != IEngine::QUIT_TODESKTOP )
	{
		if ( HandleSetModeError() == INIT_RESTART )
			nRunResult = RUN_RESTART;
	}

	g_AppSystemFactory = NULL;

	// Shuts down the mod, including a partially created game window.
	ModShutdown();

	// Disconnects from the editor window
	if ( m_hEditorHWnd )
		videomode->SetGameWindow( NULL );

	// Closes down things that were set up in OnStartup
	OnShutdown();

	return nRunResult;
}

int CEngineAPI::Run()
{
#ifdef _WIN32
	if ( !Plat_IsInDebugSession() && !CommandLine()->FindParm( "-nominidumps" ) )
	{
		__try
		{
			return RunListenServer();
		}
		// Let the executable log the exception and set the exit status.
		__except ( WriteMiniDumpUsingExceptionInfo( GetExceptionCode(), GetExceptionInformation(), MiniDumpNormal ), EXCEPTION_CONTINUE_SEARCH )
		{
		}
	}
#endif
	return RunListenServer();
}

// Compatibility entry point for launcher.dll built against version 001.
bool CEngineAPI::Run( void *instance, char *basedir, CreateInterfaceFn launcherFactory )
{
	if ( !Connect( launcherFactory ) )
		return false;

	StartupInfo_t info = { instance, basedir };
	SetStartupInfo( info );
	bool restart = false;
	if ( Init() == INIT_OK )
	{
		restart = Run() == RUN_RESTART;
		Shutdown();
	}
	Disconnect();
	return restart;
}
#endif

//-----------------------------------------------------------------------------
// Shared app systems for older client and server DLLs.
//-----------------------------------------------------------------------------
bool CModAppSystemGroup::AddLegacySystems()
{
	AppSystemInfo_t appSystems[] =
	{
		{ "soundemittersystem.dll", SOUNDEMITTERSYSTEM_INTERFACE_VERSION },
		{ "scenefilecache.dll", SCENE_FILE_CACHE_INTERFACE_VERSION },
		{ "", "" }
	};
	return AddSystems( appSystems );
}

//-----------------------------------------------------------------------------
// Instantiate all main libraries
//-----------------------------------------------------------------------------
bool CModAppSystemGroup::Create()
{
	// The legacy dedicated launcher has no parent app system group.
	if ( IsServerOnly() && !dedicated && !FindSystem( VPHYSICS_INTERFACE_VERSION ) &&
		!AddSystem( LoadModule( "vphysics.dll" ), VPHYSICS_INTERFACE_VERSION ) )
		return false;

	if ( IsServerOnly() && !dedicated )
	{
		AppSystemInfo_t appSystems[] =
		{
			{ "datacache.dll", DATACACHE_INTERFACE_VERSION },
			{ "datacache.dll", MDLCACHE_INTERFACE_VERSION },
			{ "datacache.dll", STUDIO_DATA_CACHE_INTERFACE_VERSION },
			{ "studiorender.dll", STUDIO_RENDER_INTERFACE_VERSION },
			{ "", "" }
		};
		if ( !AddSystems( appSystems ) )
			return false;
	}

	if ( m_bOwnsCvar )
	{
		if ( !AddSystem( LoadModule( VStdLib_GetICVarFactory() ), CVAR_INTERFACE_VERSION ) ||
			 !AddSystem( LoadModule( Sys_GetFactoryThis() ), CVAR_QUERY_INTERFACE_VERSION ) )
			return false;
	}

#ifndef SWDS
	if ( !IsServerOnly() )
	{
		if ( !ClientDLL_Load() )
			return false;
	}
#endif

	if ( !ServerDLL_Load() )
		return false;

	IClientDLLSharedAppSystems *clientSharedSystems = 0;

#ifndef SWDS
	if ( !IsServerOnly() )
	{
		clientSharedSystems = ( IClientDLLSharedAppSystems * )ClientDLL_GetFactory()( CLIENT_DLL_SHARED_APPSYSTEMS, NULL );
		if ( !clientSharedSystems )
			return AddLegacySystems();
	}
#endif

	IServerDLLSharedAppSystems *serverSharedSystems = ( IServerDLLSharedAppSystems * )g_ServerFactory( SERVER_DLL_SHARED_APPSYSTEMS, NULL );
	if ( !serverSharedSystems )
	{
		Assert( IsServerOnly() || !"Expected both game and client .dlls to have or not have shared app systems interfaces!!!" );
		return AddLegacySystems();
	}

	// Load game and client .dlls and build list then
	CUtlVector< AppSystemInfo_t >	systems;

	int i;
	int serverCount = serverSharedSystems->Count();
	for ( i = 0 ; i < serverCount; ++i )
	{
		const char *dllName = serverSharedSystems->GetDllName( i );
		const char *interfaceName = serverSharedSystems->GetInterfaceName( i );

		AppSystemInfo_t info;
		info.m_pModuleName = dllName;
		info.m_pInterfaceName = interfaceName;

		systems.AddToTail( info );
	}

	if ( !IsServerOnly() )
	{
		int clientCount = clientSharedSystems->Count();
		for ( i = 0 ; i < clientCount; ++i )
		{
			const char *dllName = clientSharedSystems->GetDllName( i );
			const char *interfaceName = clientSharedSystems->GetInterfaceName( i );

			if ( ModuleAlreadyInList( systems, dllName, interfaceName ) )
				continue;

			AppSystemInfo_t info;
			info.m_pModuleName = dllName;
			info.m_pInterfaceName = interfaceName;

			systems.AddToTail( info );
		}
	}

	AppSystemInfo_t info;
	info.m_pModuleName = "";
	info.m_pInterfaceName = "";
	systems.AddToTail( info );

	if ( !AddSystems( systems.Base() ) )
		return false;

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Fixme, we might need to verify if the interface names differ for the client versus the server
// Input  : list -
//			*moduleName -
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CModAppSystemGroup::ModuleAlreadyInList( CUtlVector< AppSystemInfo_t >& list, const char *moduleName, const char *interfaceName )
{
	for ( int i = 0; i < list.Count(); ++i )
	{
		if ( !Q_stricmp( list[ i ].m_pModuleName, moduleName ) )
		{
			if ( Q_stricmp( list[ i ].m_pInterfaceName, interfaceName ) )
			{
				Error( "Game and client .dlls requesting different versions '%s' vs. '%s' from '%s'\n",
					list[ i ].m_pInterfaceName, interfaceName, moduleName );
			}
			return true;
		}
	}

	return false;
}

bool CModAppSystemGroup::PreInit()
{
	if ( m_bOwnsCvar )
	{
		CreateInterfaceFn factory = GetFactory();
		DisconnectTier1Libraries();
		ConnectTier1Libraries( &factory, 1 );
		ConVar_Register();
	}
	if ( IsServerOnly() && !dedicated )
	{
		CreateInterfaceFn factory = GetFactory();
		ConnectTier3Libraries( &factory, 1 );
		ConnectMDLCacheNotify();
	}
	return true;
}

void SV_ShutdownGameDLL();
int CModAppSystemGroup::Main()
{
	int nRunResult = RUN_OK;

	if ( IsServerOnly() )
	{
		if ( !eng->Load( true, host_parms.basedir ) )
			return -1;

		// VENGINE_HLDS_API_VERSION001 drives RunFrame outside the group.
		if ( dedicated )
		{
			dedicated->RunServer();
			eng->Unload();
			SV_ShutdownGameDLL();
		}
	}
	else
	{
		eng->SetQuitting( IEngine::QUIT_NOTQUITTING );

		COM_TimestampedLog( "eng->Load" );

		// Start up the game engine
		if ( eng->Load( false, host_parms.basedir ) )
		{
#if !defined(SWDS)
			if ( s_EngineAPI.MainLoop() )
			{
				nRunResult = RUN_RESTART;
			}

			// unload systems
			eng->Unload();
#endif
			SV_ShutdownGameDLL();
		}
		else
		{
			return -1;
		}
	}

	return nRunResult;
}

void CModAppSystemGroup::PostShutdown()
{
	if ( IsServerOnly() && !dedicated )
	{
		DisconnectMDLCacheNotify();
		DisconnectTier3Libraries();
	}

	if ( m_bOwnsCvar )
	{
		ConVar_Unregister();
		DisconnectTier1Libraries();
	}
}

void CModAppSystemGroup::Destroy()
{
	// unload game and client .dlls
	ServerDLL_Unload();
#ifndef SWDS
	if ( !IsServerOnly() )
	{
		ClientDLL_Unload();
	}
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Expose engine interface to launcher
//-----------------------------------------------------------------------------
class CDedicatedServerAPI : public CTier3AppSystem< IDedicatedServerAPI >
{
	typedef CTier3AppSystem< IDedicatedServerAPI > BaseClass;

public:
	CDedicatedServerAPI() :
	  m_pDedicatedServer( 0 )
	{
	}
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );

	virtual bool ModInit( ModInfo_t &info );
	virtual void ModShutdown( void );

	virtual bool RunFrame( void );

	virtual void AddConsoleText( char *text );
	virtual void UpdateStatus(float *fps, int *nActive, int *nMaxPlayers, char *pszMap, int maxlen );
	virtual void UpdateHostname(char *pszHostname, int maxlen);

private:
	CModAppSystemGroup *m_pDedicatedServer;
};


//-----------------------------------------------------------------------------
// Singleton
//-----------------------------------------------------------------------------
static CDedicatedServerAPI s_DedicatedServerAPI;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDedicatedServerAPI, IDedicatedServerAPI, VENGINE_HLDS_API_VERSION, s_DedicatedServerAPI );

class CDedicatedServerAPI001 : public IDedicatedServerAPI001
{
public:
	bool		Init( const char *rootdir, CreateInterfaceFn launcherFactory );
	void		Shutdown( void );

	bool		RunFrame( void );

	void		AddConsoleText( char *text );
	void		UpdateStatus(float *fps, int *nActive, int *nMaxPlayers, char *pszMap);

private:
	bool Connect( CreateInterfaceFn factory );
	void Disconnect();

};


/*
==================
BuildMapCycleListHints

Creates the hint list for a multiplayer map rotation from the map cycle.
The map cycle message is a text string with CR/CRLF separated lines.
	-removes comments
	-removes arguments
*/
char *szCommonPreloads  = "MP_Preloads";
char *szReslistsBaseDir = "reslists2";
char *szReslistsExt     = ".lst";

int BuildMapCycleListHints(char **hints)
{
	char szMap[ MAX_OSPATH + 2 ]; // room for one path plus <CR><LF>
	unsigned int length;
	char *pFileList;
	char szMod[MAX_OSPATH];

	// Determine the mod directory.
	COM_FileBase(com_gamedir, szMod);

	// Open mapcycle.txt
	char cszMapCycleTxtFile[MAX_OSPATH];
	Q_snprintf(cszMapCycleTxtFile, sizeof( cszMapCycleTxtFile ), "%s\\mapcycle.txt", szMod);
	FileHandle_t pFile = g_pFileSystem->Open(cszMapCycleTxtFile, "rb");
	if ( pFile == FILESYSTEM_INVALID_HANDLE )
	{
		Con_Printf("Unable to open %s", cszMapCycleTxtFile);
		return 0;
	}

	// Start off with the common preloads.
	Q_snprintf(szMap, sizeof( szMap ), "%s\\%s\\%s%s\r\n", szReslistsBaseDir, szMod, szCommonPreloads, szReslistsExt);
	int hintsSize = strlen(szMap) + 1;
	*hints = (char*)malloc( hintsSize );
	if ( *hints == NULL )
	{
		Con_Printf("Unable to allocate memory for map cycle hints list");
		return 0;
	}
	strcpy(*hints, szMap);
		
	// Read in and parse mapcycle.txt
	length = g_pFileSystem->Size(pFile);
	if ( length )
	{
		pFileList = (char *)malloc(length);
		if (   pFileList 
			&& ( 1 == g_pFileSystem->Read(pFileList, length, pFile) )
		   )
		{
			while ( 1 )
			{
				pFileList = COM_Parse( pFileList );
				if ( strlen( com_token ) <= 0 )
					break;

				Q_strncpy(szMap, com_token, sizeof(szMap)-1);
				szMap[sizeof(szMap)-1] = '\0';

				// Any more tokens on this line?
				if ( COM_TokenWaiting( pFileList ) )
				{
					pFileList = COM_Parse( pFileList );
				}

				char mapLine[sizeof(szMap)];
				Q_snprintf(mapLine, sizeof(mapLine), "%s\\%s\\%s%s\r\n", szReslistsBaseDir, szMod, szMap, szReslistsExt);
				*hints = (char*)realloc(*hints, strlen(*hints) + 1 + strlen(mapLine) + 1); // count NULL string terminators
				if ( *hints == NULL )
				{
					Con_Printf("Unable to reallocate memory for map cycle hints list");
					return 0;
				}
				Q_strncat(*hints, mapLine, hintsSize);
			}
		}
	}

	g_pFileSystem->Close(pFile);

	// Tack on <moddir>\mp_maps.txt to the end to make sure we load reslists for all multiplayer maps we know of
	Q_snprintf(szMap, sizeof( szMap ), "%s\\%s\\mp_maps.txt\r\n", szReslistsBaseDir, szMod);
	*hints = (char*)realloc(*hints, strlen(*hints) + 1 + strlen(szMap) + 1); // count NULL string terminators
	Q_strncat(*hints, szMap, hintsSize);

	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : type - 0 == normal, 1 == dedicated server
//			*instance - 
//			*basedir - 
//			*cmdline - 
//			launcherFactory - 
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// Connect, disconnect
//-----------------------------------------------------------------------------
bool CDedicatedServerAPI::Connect( CreateInterfaceFn factory )
{
	// Store off the app system factory...
	g_AppSystemFactory = factory;

	if ( !BaseClass::Connect( factory ) )
		return false;

	dedicated = ( IDedicatedExports * )factory( VENGINE_DEDICATEDEXPORTS_API_VERSION, NULL );
	if ( !dedicated )
		return false;

	g_pFileSystem = g_pFullFileSystem;
	if ( !g_pFileSystem )
		return false;
	g_pFileSystem->SetWarningFunc( Warning );

	if ( !Shader_Connect( false ) )
		return false;

	if ( !g_pStudioRender )
	{
		Sys_Error( "Unable to init studio render system version %s\n", STUDIO_RENDER_INTERFACE_VERSION );
		return false;
	}

	g_pPhysics = (IPhysics*)factory( VPHYSICS_INTERFACE_VERSION, NULL );

	if ( !g_pDataCache || !g_pPhysics || !g_pMDLCache )
	{
		Warning( "Engine wasn't able to acquire required interfaces!\n" );
		return false;
	}

	ConnectMDLCacheNotify();
	return true;
}

void CDedicatedServerAPI::Disconnect()
{
	DisconnectMDLCacheNotify();

	g_pPhysics = NULL;

	Shader_Disconnect();

	g_pFileSystem = NULL;

	dedicated = NULL;

	BaseClass::Disconnect();

	g_AppSystemFactory = NULL;
}

//-----------------------------------------------------------------------------
// Query interface
//-----------------------------------------------------------------------------
void *CDedicatedServerAPI::QueryInterface( const char *pInterfaceName )
{
	// Loading the engine DLL mounts *all* engine interfaces
	CreateInterfaceFn factory = Sys_GetFactoryThis();	// This silly construction is necessary
	return factory( pInterfaceName, NULL );				// to prevent the LTCG compiler from crashing.
}

bool CDedicatedServerAPI::ModInit( ModInfo_t &info )
{
	eng->SetQuitting( IEngine::QUIT_NOTQUITTING );

	// Set up the engineparms_t which contains global information about the mod
	host_parms.basedir = const_cast<char*>(info.m_pBaseDirectory);
	host_parms.mod = const_cast<char*>(GetModDirFromPath(info.m_pInitialMod));
	host_parms.game = const_cast<char*>(info.m_pInitialGame);
	g_bTextMode = info.m_bTextMode;

	Q_strncpy( com_defaultgamedir, info.m_pInitialGame, sizeof( com_defaultgamedir ) );
	TRACEINIT( COM_InitFilesystem( info.m_pInitialMod ), COM_ShutdownFileSystem() );
	materials->ModInit();

	// Setup the material system config record, CreateGameWindow depends on it
	// (when we're running stand-alone)
#ifndef SWDS
	InitMaterialSystemConfig( true );
#endif

	// Initialize general game stuff and create the main window
	if ( game->Init( NULL ) )
	{
		m_pDedicatedServer = new CModAppSystemGroup( true, info.m_pParentAppSystemGroup );

		// Store off the app system factory...
		g_AppSystemFactory = m_pDedicatedServer->GetFactory();

		if ( dedicated )
			return m_pDedicatedServer->Run() == RUN_OK;

		return m_pDedicatedServer->Startup() == INIT_OK && m_pDedicatedServer->Main() == RUN_OK;
	}

	return false;
}

void CDedicatedServerAPI::ModShutdown( void )
{
	if ( m_pDedicatedServer )
	{
		if ( !dedicated )
		{
			eng->Unload();
			SV_ShutdownGameDLL();
			m_pDedicatedServer->Shutdown();
		}
		delete m_pDedicatedServer;
		m_pDedicatedServer = NULL;
		game->Shutdown();
	}

	g_AppSystemFactory = NULL;
	materials->ModShutdown();
	TRACESHUTDOWN( COM_ShutdownFileSystem() );
	host_parms.mod = host_parms.game = NULL;
}

bool CDedicatedServerAPI::RunFrame( void )
{
	// Bail if someone wants to quit.
	if ( eng->GetQuitting() != IEngine::QUIT_NOTQUITTING )
	{
		return false;
	}

	// Run engine frame
	eng->Frame();
	return true;
}

void CDedicatedServerAPI::AddConsoleText( char *text )
{
	Cbuf_AddText( text );
}

void CDedicatedServerAPI::UpdateStatus(float *fps, int *nActive, int *nMaxPlayers, char *pszMap, int maxlen )
{
	Host_GetHostInfo( fps, nActive, nMaxPlayers, pszMap, maxlen );
}

extern ConVar host_name;
void CDedicatedServerAPI::UpdateHostname(char *pszHostname, int maxlen)
{
	if ( pszHostname && ( maxlen > 0 ) )
	{
		Q_strncpy( pszHostname, host_name.GetString(), maxlen );
	}
}

bool CDedicatedServerAPI001::Connect( CreateInterfaceFn factory )
{
	// Store off the app system factory...
	g_AppSystemFactory = factory;

	if ( !factory( VENGINE_DEDICATEDEXPORTS_API_VERSION_001, NULL ) )
		return false;

	// The 001 dedicated launcher supplies a factory but has no app system group.
	IMaterialSystem *pMaterialSystem = (IMaterialSystem*)factory( MATERIAL_SYSTEM_INTERFACE_VERSION, NULL );
	if ( !pMaterialSystem )
		return false;

	pMaterialSystem->SetShaderAPI( "shaderapiempty.dll" );
	if ( !pMaterialSystem->Connect( factory ) )
		return false;

	ConnectTier2Libraries( &factory, 1 );
	TRACEINIT( FileSystem_Init( factory ), FileSystem_Shutdown() );

	if ( !Shader_Connect( false ) )
	{
		Disconnect();
		return false;
	}
	return true;
}

void CDedicatedServerAPI001::Disconnect()
{
	Shader_Disconnect();
	TRACESHUTDOWN( FileSystem_Shutdown() );
	materials->Disconnect();
	DisconnectTier2Libraries();
	g_AppSystemFactory = NULL;
}

bool CDedicatedServerAPI001::Init( const char *rootdir, CreateInterfaceFn launcherFactory )
{
	if ( !Connect( launcherFactory ) )
		return false;

	ModInfo_t info = {};
	info.m_pBaseDirectory = rootdir;
	info.m_pInitialGame = CommandLine()->ParmValue( "-defaultgamedir", "hl2" );
	info.m_pInitialMod = CommandLine()->ParmValue( "-game", info.m_pInitialGame );
	CFSMountContentInfo fsInfo;
	fsInfo.m_pFileSystem = g_pFileSystem;
	fsInfo.m_bToolsMode = false;
	fsInfo.m_pDirectoryName = info.m_pInitialMod;
	if ( FileSystem_MountContent( fsInfo ) != FS_OK || materials->Init() != INIT_OK )
	{
		Disconnect();
		return false;
	}

	if ( s_DedicatedServerAPI.ModInit( info ) )
		return true;

	Shutdown();
	return false;
}

void CDedicatedServerAPI001::Shutdown( void )
{
	if ( !materials )
		return;

	s_DedicatedServerAPI.ModShutdown();
	materials->Shutdown();
	Disconnect();
}

bool CDedicatedServerAPI001::RunFrame()
{
	return s_DedicatedServerAPI.RunFrame();
}

void CDedicatedServerAPI001::AddConsoleText( char *text )
{
	s_DedicatedServerAPI.AddConsoleText( text );
}

void CDedicatedServerAPI001::UpdateStatus( float *fps, int *nActive, int *nMaxPlayers, char *pszMap )
{
	// The 001 console uses char szMap[32].
	s_DedicatedServerAPI.UpdateStatus( fps, nActive, nMaxPlayers, pszMap, 32 );
}

EXPOSE_SINGLE_INTERFACE( CDedicatedServerAPI001, IDedicatedServerAPI001, VENGINE_HLDS_API_VERSION_001 );

#ifndef SWDS
#include "igameuifuncs.h"
#include "kbutton.h"

class CGameUIFuncs : public IGameUIFuncs
{
public:
	bool		IsKeyDown( char const *keyname, bool& isdown )
	{
		kbutton_t *key = g_ClientDLL ? g_ClientDLL->IN_FindKey( keyname ) : NULL;
		if ( !key )
			return false;

		isdown = ( key->state & 1 ) ? true : false;

		return true;
	}

	const char	*Key_NameForKey( int keynum )
	{
		return ::Key_KeynumToString( keynum );
	}

	const char	*Key_BindingForKey( int keynum )
	{
		return ::Key_BindingForKey( keynum );
	}

	void		GetVideoModes( struct vmode_s **liststart, int *count )
	{
		VideoMode_GetVideoModes( liststart, count );
	}

	void		GetCurrentVideoMode( int *wide, int *tall, int *bpp )
	{
		VideoMode_GetCurrentVideoMode( wide, tall, bpp );
	}

	void		GetCurrentRenderer( char *name, int namelen, int *windowed )
	{
		VideoMode_GetCurrentRenderer( name, namelen, windowed );
	}

	virtual vgui::KeyCode GetVGUI2KeyCodeForBind( const char *bind )
	{
		ButtonCode_t code = g_pInputSystem->StringToButtonCode( Key_NameForBinding( bind ) );
		if ( code == BUTTON_CODE_INVALID )
			return vgui::KEY_NONE;

		return vgui::system()->KeyCode_VirtualKeyToVGUI( g_pInputSystem->ButtonCodeToVirtualKey( code ) );
	}
};

EXPOSE_SINGLE_INTERFACE( CGameUIFuncs, IGameUIFuncs, VENGINE_GAMEUIFUNCS_VERSION );

#endif
