//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Implements all the functions exported by the GameUI dll
//
// $NoKeywords: $
//=============================================================================

#include <windows.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <stdio.h>
#include <io.h>
#include <tier0/dbg.h>
#include "tier1/tier1.h"
#include "tier2/tier2.h"
#include "tier3/tier3.h"
#include <direct.h>

#ifdef SendMessage
#undef SendMessage
#endif

#include "FileSystem.h"
#include "GameUI_Interface.h"
#include "Sys_Utils.h"
#include "string.h"
#include "vstdlib/icommandline.h"

// interface to engine
#include "EngineInterface.h"

#include "keydefs.h"
#include "VGuiSystemModuleLoader.h"

#include "GameConsole.h"
#include "LoadingDialog.h"
#include "ModInfo.h"
#include "cl_dll/IGameClientExports.h"

#include "IGameUIFuncs.h"
#include <IEngineVGUI.h>

// vgui2 interface
// note that GameUI project uses ..\vgui2\include, not ..\utils\vgui\include
#include "BasePanel.h"

#include <vgui/Cursor.h>
#include <KeyValues.h>
#include <vgui/ILocalize.h>
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui/IVGui.h>
#include <vgui/ISystem.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Menu.h>
#include <vgui_controls/PHandle.h>

//#include "engine/IEngineSound.h"
#include "tier0/vcrmode.h"


// in-game UI elements
#include "Taskbar.h"
#include "Friends/IFriendsUser.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

IGameUIFuncs *gameuifuncs = NULL;
IEngineVGui *enginevguifuncs = NULL;
vgui::ISurface *enginesurfacefuncs = NULL;
IFriendsUser *g_pFriendsUser = NULL;

// SRC functions
// interface to the engine
#include "tier0/dbg.h"
#include "engine/IEngineSound.h"


IVEngineClient *engine = NULL;
IEngineSound *enginesound = NULL;

// interface to the app
CTaskbar *g_pTaskbar = NULL;

static CBasePanel *staticPanel = NULL;

class CGameUI;
CGameUI *g_pGameUI = NULL;

class CLoadingDialog;
vgui::DHANDLE<CLoadingDialog> g_hLoadingDialog;

static CGameUI g_GameUI;

vgui::VPANEL g_hLoadingBackgroundDialog = NULL;

static IGameClientExports *g_pGameClientExports = NULL;
IGameClientExports *GameClientExports()
{
	return g_pGameClientExports;
}

//-----------------------------------------------------------------------------
// Purpose: singleton accessor
//-----------------------------------------------------------------------------
CGameUI &GameUI()
{
	return g_GameUI;
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CGameUI, IGameUI, GAMEUI_INTERFACE_VERSION, g_GameUI);

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CGameUI::CGameUI()
{
	g_pGameUI = this;
	m_GameFactory = NULL;
	m_iGameIP = 0;
	m_iGameConnectionPort = 0;
	m_iGameQueryPort = 0;
	m_bOpenProgressOnStart = false;
	m_bTryingToLoadFriends = false;
	m_bActivatedUI = false;
}

//-----------------------------------------------------------------------------
// Purpose: Destructor
//-----------------------------------------------------------------------------
CGameUI::~CGameUI()
{
	g_pGameUI = NULL;
}

void CGameUI::Initialize( CreateInterfaceFn factory )
{
	ConnectTier1Libraries( &factory, 1 );
	ConnectTier2Libraries( &factory, 1 );
	ConVar_Register( FCVAR_CLIENTDLL );
	ConnectTier3Libraries( &factory, 1 );

	enginesound = (IEngineSound *)factory(IENGINESOUND_CLIENT_INTERFACE_VERSION, NULL);
	engine = (IVEngineClient *)factory( VENGINE_CLIENT_INTERFACE_VERSION, NULL );

	vgui::VGui_InitInterfacesList( "GameUI", &factory, 1 );

	enginevguifuncs = (IEngineVGui *)factory( VENGINE_VGUI_VERSION, NULL );
	gameuifuncs = (IGameUIFuncs *)factory( VENGINE_GAMEUIFUNCS_VERSION, NULL );
	enginesurfacefuncs = (vgui::ISurface *)factory( VGUI_SURFACE_INTERFACE_VERSION, NULL );
	if ( !engine || !enginesound || !enginevguifuncs || !gameuifuncs || !enginesurfacefuncs )
	{
		Error("CGameUI::Initialize() failed to get necessary interfaces\n");
	}

	// load localization file
	vgui::localize()->AddFile(vgui::filesystem(), "Resource/gameui_%language%.txt");
	const char *uiLanguage = CommandLine()->ParmValue( "-language", "" );
	if ( !_stricmp( uiLanguage, "russian" ) )
		vgui::localize()->AddFile( vgui::filesystem(), "Resource/OptionsUI_russian.txt" );
	else if ( _stricmp( uiLanguage, "english" ) )
		vgui::localize()->AddFile( vgui::filesystem(), "Resource/OptionsUI_%language%.txt" );
	// The beta localizer keeps the first definition of each token.
	vgui::localize()->AddFile( vgui::filesystem(), "Resource/OptionsUI_english.txt" );

	ModInfo().LoadCurrentGameInfo();

	// load localization file for kb_act.lst
	vgui::localize()->AddFile(vgui::filesystem(), "Resource/valve_%language%.txt");

	// setup base panel
	staticPanel = new CBasePanel();
	const vgui::HScheme gameUIScheme = vgui::scheme()->LoadSchemeFromFile( "Resource/GameUIScheme.res", "GameUI" );
	if ( gameUIScheme )
		staticPanel->SetScheme( gameUIScheme );
	staticPanel->SetBounds(0, 0, 400, 300);
	staticPanel->SetPaintBorderEnabled(false);
	staticPanel->SetPaintBackgroundEnabled(true);
	staticPanel->SetPaintEnabled(false);
	staticPanel->SetVisible( true );
	staticPanel->SetMouseInputEnabled( false );
	staticPanel->SetKeyBoardInputEnabled( false );

	vgui::VPANEL rootpanel = enginevguifuncs->GetPanel( PANEL_GAMEUIDLL );
	staticPanel->SetParent( rootpanel );
}

void CGameUI::PostInit()
{
}

void CGameUI::Connect( CreateInterfaceFn gameFactory )
{
	g_pGameClientExports = (IGameClientExports *)gameFactory(GAMECLIENTEXPORTS_INTERFACE_VERSION, NULL);

	if (!g_pGameClientExports)
	{
		Error("CGameUI::Connect() failed to get necessary interfaces\n");
	}

	m_GameFactory = gameFactory;
}

static bool g_bBackgroundMapPending = false;
static bool g_bStartupBackgroundLoading = false;
static double g_flStartupFadeStart = -1.0;

void CGameUI::Start()
{
	if ( FindPlatformDirectory( m_szPlatformDir, sizeof(m_szPlatformDir) ) )
	{
		char szConfigDir[512];
		Q_strncpy( szConfigDir, m_szPlatformDir, sizeof(szConfigDir) );
		Q_strncat( szConfigDir, "config", sizeof(szConfigDir) );
		g_pFullFileSystem->AddSearchPath( szConfigDir, "CONFIG" );
		g_pFullFileSystem->CreateDirHierarchy( "", "CONFIG" );
		vgui::system()->SetUserConfigFile( "InGameDialogConfig.vdf", "CONFIG" );

		// localization
		vgui::localize()->AddFile(vgui::filesystem(), "Resource/platform_%language%.txt");
		vgui::localize()->AddFile(vgui::filesystem(), "Resource/vgui_%language%.txt");
	}

	m_bTryingToLoadFriends = true;

	// task bar - needs to be first thing created
	g_pTaskbar = new CTaskbar(staticPanel,"TaskBar");
	g_pTaskbar->SetVisible(false);

	staticPanel->SetBackgroundRenderState(CBasePanel::BACKGROUND_DESKTOPIMAGE);

	const char *gamePath = engine->GetGameDirectory();
	const char *gameName = strrchr( gamePath, '/' );
	if ( !gameName )
		gameName = strrchr( gamePath, '\\' );
	gameName = gameName ? gameName + 1 : gamePath;
	if ( !stricmp( gameName, "hl2" ) &&
		!CommandLine()->FindParm( "+map" ) &&
		!CommandLine()->FindParm( "+map_background" ) &&
		!CommandLine()->FindParm( "+connect" ) &&
		!CommandLine()->FindParm( "+load" ) &&
		vgui::filesystem()->FileExists( "maps/background01.bsp" ) )
	{
		g_bBackgroundMapPending = true;
		g_bStartupBackgroundLoading = true;
		staticPanel->SetStartupLoadingAlpha( 255 );
		g_pTaskbar->SetStartupMenuAlpha( 0 );
	}
}

bool CGameUI::FindPlatformDirectory(char *platformDir, int bufferSize)
{
	if ( !GetModuleFileNameA( NULL, platformDir, bufferSize ) )
		return false;

	char *lastslash = strrchr( platformDir, '\\' );
	if ( !lastslash )
		return false;

	*lastslash = 0;
	Q_strncat( platformDir, "\\platform\\", bufferSize );
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Called to Shutdown the game UI system
//-----------------------------------------------------------------------------
void CGameUI::Shutdown()
{
	// notify all the modules of Shutdown
	g_VModuleLoader.ShutdownPlatformModules();

	// unload the modules them from memory
	g_VModuleLoader.UnloadPlatformModules();

	// free mod info
	ModInfo().FreeModInfo();

	g_pGameClientExports = NULL;
	m_GameFactory = NULL;

	DisconnectTier3Libraries();
	ConVar_Unregister();
	DisconnectTier2Libraries();
	DisconnectTier1Libraries();
}

//-----------------------------------------------------------------------------
// Purpose: returns true if the game UI is currently visible
//-----------------------------------------------------------------------------
bool CGameUI::IsGameUIActive()
{
	if ( m_bActivatedUI )
	{
		return staticPanel->IsVisible();
	}
	else
		return false;
}

void CGameUI::ActivateGameUI()
{
	engine->ClientCmd("gameui_activate");
}

void CGameUI::HideGameUI()
{
	engine->ClientCmd("gameui_hide");
}

//-----------------------------------------------------------------------------
// Purpose: Activate the game UI
//-----------------------------------------------------------------------------
void CGameUI::OnGameUIActivated()
{
	if (IsGameUIActive())
		return;

	m_bActivatedUI = true;

	// hide/show the main panel to Activate all game ui
	staticPanel->SetVisible(true);
	g_pTaskbar->SetVisible(true);

	// Background levels continue running while the menu is open.
	const ConVar *background = cvar->FindVar( "map_background_active" );
	if ( ( !background || !background->GetBool() ) && engine->GetMaxClients() <= 1 )
		engine->ClientCmd("setpause");

	// notify taskbar
	if (g_pTaskbar)
	{
		g_pTaskbar->OnGameUIActivated();
		if ( g_bStartupBackgroundLoading )
			g_pTaskbar->SetStartupMenuAlpha( 0 );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Hides the game ui, in whatever state it's in
//-----------------------------------------------------------------------------
void CGameUI::OnGameUIHidden()
{
	m_bActivatedUI = false;

	// unpause the game when leaving the UI
	if ( engine->GetMaxClients() <= 1 )
	{
		engine->ClientCmd( "unpause" );
	}

	g_pTaskbar->CloseNewGameDialog();
	staticPanel->SetVisible( false );
	g_pTaskbar->SetVisible( false );
}

//-----------------------------------------------------------------------------
// Purpose: paints all the vgui elements
//-----------------------------------------------------------------------------
void CGameUI::RunFrame()
{
	if ( g_bBackgroundMapPending )
	{
		g_bBackgroundMapPending = false;
		engine->ClientCmd( "map_background background01\n" );
	}

	if ( g_bStartupBackgroundLoading )
	{
		const ConVar *background = cvar->FindVar( "map_background_active" );
		if ( g_flStartupFadeStart < 0 && background && background->GetBool() && engine->IsInGame() && !g_hLoadingDialog.Get() )
			g_flStartupFadeStart = vgui::system()->GetCurrentTime();

		if ( g_flStartupFadeStart >= 0 )
		{
			const double elapsed = vgui::system()->GetCurrentTime() - g_flStartupFadeStart;
			const int alpha = elapsed >= 3.0 ? 255 : static_cast<int>( elapsed * 255.0 / 3.0 );
			staticPanel->SetStartupLoadingAlpha( 255 - alpha );
			g_pTaskbar->SetStartupMenuAlpha( alpha );
			if ( alpha == 255 )
			{
				staticPanel->SetStartupLoadingAlpha( -1 );
				g_bStartupBackgroundLoading = false;
			}
		}
		else
		{
			g_pTaskbar->SetStartupMenuAlpha( 0 );
		}
	}

	// resize the background panel to the screen size
	int wide, tall;
	vgui::surface()->GetScreenSize(wide, tall);
	staticPanel->SetSize(wide,tall);

	// Run frames
	g_VModuleLoader.RunFrame();

	if (g_pTaskbar)
	{
		g_pTaskbar->RunFrame();
	}

	if ( m_bTryingToLoadFriends && m_GameFactory )
	{
		m_bTryingToLoadFriends = false;
		g_VModuleLoader.LoadPlatformModules( &m_GameFactory, 1, false );

		if ( m_iGameIP )
			SendConnectedToGameMessage();
	}

	if( vgui::surface()->GetModalPanel() )
	{
		vgui::surface()->PaintTraverse( staticPanel->GetVPanel());
	}
}

void CGameUI::OLD_OnConnectToServer(const char *game, int IP, int port)
{
	// Nobody should use this anymore because the query port and the connection port can be different.
	// Use OnConnectToServer2 instead.
	Assert( false );
	OnConnectToServer2( game, IP, port, port );
}

//-----------------------------------------------------------------------------
// Purpose: Called when the game connects to a server
//-----------------------------------------------------------------------------
void CGameUI::OnConnectToServer2(const char *game, int IP, int connectionPort, int queryPort)
{
	m_iGameIP = IP;
	m_iGameConnectionPort = connectionPort;
	m_iGameQueryPort = queryPort;

	SendConnectedToGameMessage();
}


void CGameUI::SendConnectedToGameMessage()
{
	KeyValues *kv = new KeyValues( "ConnectedToGame" );
	kv->SetInt( "ip", m_iGameIP );
	kv->SetInt( "connectionport", m_iGameConnectionPort );
	kv->SetInt( "queryport", m_iGameQueryPort );

	g_VModuleLoader.PostMessageToAllModules( kv );
}

//-----------------------------------------------------------------------------
// Purpose: Called when the game disconnects from a server
//-----------------------------------------------------------------------------
void CGameUI::OnDisconnectFromServer( uint8 eSteamLoginFailure )
{
	m_iGameIP = 0;
	m_iGameConnectionPort = 0;
	m_iGameQueryPort = 0;

	g_VModuleLoader.PostMessageToAllModules(new KeyValues("DisconnectedFromGame"));
}

//-----------------------------------------------------------------------------
// Purpose: activates the loading dialog on level load start
//-----------------------------------------------------------------------------
void CGameUI::OnLevelLoadingStarted( bool bShowProgressDialog )
{
	g_VModuleLoader.PostMessageToAllModules( new KeyValues( "LoadingStarted" ) );

	if ( g_pTaskbar )
		g_pTaskbar->CloseNewGameDialog();

	if ( bShowProgressDialog || m_bOpenProgressOnStart )
	{
		ShowLoadingBackgroundDialog();
		StartProgressBar();
		m_bOpenProgressOnStart = false;
	}
}

//-----------------------------------------------------------------------------
// Purpose: closes any level load dialog
//-----------------------------------------------------------------------------
void CGameUI::OnLevelLoadingFinished(bool bError, const char *failureReason, const char *extendedReason)
{
	StopProgressBar( bError, failureReason, extendedReason );

	// notify all the modules
	g_VModuleLoader.PostMessageToAllModules( new KeyValues( "LoadingFinished" ) );

	HideLoadingBackgroundDialog();
	HideGameUI();
}

//-----------------------------------------------------------------------------
// Purpose: Updates progress bar
// Output : Returns true if screen should be redrawn
//-----------------------------------------------------------------------------
bool CGameUI::UpdateProgressBar(float progress, const char *statusText)
{
	// if either the progress bar or the status text changes, redraw the screen
	bool bRedraw = false;

	if ( ContinueProgressBar( progress ) )
	{
		bRedraw = true;
	}

	if ( SetProgressBarStatusText( statusText ) )
	{
		bRedraw = true;
	}

	return bRedraw;
}

void CGameUI::StartProgressBar()
{
	if (!g_hLoadingDialog.Get())
	{
		g_hLoadingDialog = new CLoadingDialog(staticPanel);
	}

	// close the start menu
	staticPanel->SetBackgroundRenderState(CBasePanel::BACKGROUND_LOADING);
	m_szPreviousStatusText[0] = 0;

	// The loading dialog may be shown while the game UI was hidden.
	staticPanel->SetVisible( true );
	// open a loading dialog
	g_hLoadingDialog->SetProgressPoint(0);
	g_hLoadingDialog->DisplayProgressBar("level", "invalid");
}

bool CGameUI::ContinueProgressBar( float progressFraction )
{
	if (!g_hLoadingDialog.Get())
		return false;

	g_hLoadingDialog->Activate();
	return g_hLoadingDialog->SetProgressPoint(progressFraction);
}

void CGameUI::StopProgressBar(bool bError, const char *failureReason, const char *extendedReason)
{
	if ( bError && g_bStartupBackgroundLoading )
	{
		g_bStartupBackgroundLoading = false;
		g_flStartupFadeStart = -1.0;
		staticPanel->SetStartupLoadingAlpha( -1 );
		g_pTaskbar->SetStartupMenuAlpha( 255 );
	}
	if (!g_hLoadingDialog.Get() && bError)
	{
		g_hLoadingDialog = new CLoadingDialog(staticPanel);
	}

	if (!g_hLoadingDialog.Get())
		return;

	if (bError)
	{
		// turn the dialog to error display mode
		g_hLoadingDialog->DisplayError(failureReason,extendedReason);
	}
	else
	{
		// close loading dialog
		g_hLoadingDialog->Close();
		g_hLoadingDialog = NULL;
	}

	// stop drawing loading screen
	staticPanel->SetBackgroundRenderState(CBasePanel::BACKGROUND_DESKTOPIMAGE);
}

bool CGameUI::SetProgressBarStatusText(const char *statusText)
{
	if (!g_hLoadingDialog.Get())
		return false;

	if (!statusText)
		return false;

	if (!stricmp(statusText, m_szPreviousStatusText))
		return false;

	g_hLoadingDialog->SetStatusText(statusText);
	Q_strncpy(m_szPreviousStatusText, statusText, sizeof(m_szPreviousStatusText));
	return true;
}

bool CGameUI::SetShowProgressText( bool show )
{
	if (!g_hLoadingDialog.Get())
		return false;

	return g_hLoadingDialog->SetShowProgressText( show );
}

void CGameUI::SetLoadingBackgroundDialog( vgui::VPANEL panel )
{
	g_hLoadingBackgroundDialog = panel;
}

void CGameUI::ShowLoadingBackgroundDialog()
{
	if ( g_hLoadingBackgroundDialog )
	{
		vgui::ipanel()->SetParent( g_hLoadingBackgroundDialog, staticPanel->GetVPanel() );
		vgui::ipanel()->PerformApplySchemeSettings( g_hLoadingBackgroundDialog );
		vgui::ipanel()->SetVisible( g_hLoadingBackgroundDialog, true );
		vgui::ipanel()->MoveToFront( g_hLoadingBackgroundDialog );
		vgui::ipanel()->SendMessage( g_hLoadingBackgroundDialog, new KeyValues( "activate" ), staticPanel->GetVPanel() );
	}
}

void CGameUI::HideLoadingBackgroundDialog()
{
	if ( g_hLoadingBackgroundDialog )
	{
		vgui::ipanel()->SetParent( g_hLoadingBackgroundDialog, NULL );
		vgui::ipanel()->SetVisible( g_hLoadingBackgroundDialog, false );
		vgui::ipanel()->MoveToBack( g_hLoadingBackgroundDialog );
		vgui::ipanel()->SendMessage( g_hLoadingBackgroundDialog, new KeyValues( "deactivate" ), staticPanel->GetVPanel() );
	}
}

bool CGameUI::HasLoadingBackgroundDialog()
{
	return ( NULL != g_hLoadingBackgroundDialog );
}

void CGameUI::SetProgressOnStart()
{
	m_bOpenProgressOnStart = true;
}

void CGameUI::ShowNewGameDialog( int chapter )
{
	char val[32];
	Q_snprintf( val, sizeof(val), "%d", chapter);
	g_pTaskbar->OnOpenNewGameDialog(val);
}
