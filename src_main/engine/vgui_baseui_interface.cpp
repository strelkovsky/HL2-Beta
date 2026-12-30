//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Implements all the functions exported by the GameUI dll
//
// $NoKeywords: $
//=============================================================================
#include <windows.h>

#include "FileSystem.h"
#include "string.h"
#include <io.h>
#include "tier0/dbg.h"
#include "winquake.h"
#include "vgui_int.h"
#include "sys_mainwind.h"
#include "vid.h"
#include "dll_state.h"
#include "keys.h"
#include "console.h"
#include "gl_matsysiface.h"
#include "cdll_engine_int.h"
#include "EngineStats.h"
#include "demo.h"
#include "sys_dll.h"
#include "sound.h"
#include "soundflags.h"
#include "filesystem_engine.h"
#include "igame.h"
#include "tier0/vcrmode.h"
#include "con_nprint.h"
#include "vgui_DebugSystemPanel.h"
#include "tier0/vprof.h"
#include "cl_demoactionmanager.h"
#include "cl_demouipanel.h"
#include "enginebugreporter.h"
#include "vstdlib/icommandline.h"

#include <vgui/VGUI.h>

// interface to gameui dll
#include <GameUI/IGameUI.h>
#include <GameUI/IGameConsole.h>

// interface to expose vgui root panels
#include "cmd.h"
#include "inputsystem/iinputsystem.h"
#include "vgui/IInputInternal.h"
#include "vguimatsurface/IMatSystemSurface.h"

#include <common.h> // COM_*
#include "sysexternal.h" // Sys_Error
#include "enginestats.h" // IClientStats

// vgui2 interface
// note that GameUI project uses ..\public\vgui and ..\public\vgui_controls, not ..\utils\vgui\include
#include <vgui/VGUI.h>
#include <vgui/Cursor.h>
#include <KeyValues.h>
#include <vgui/ILocalize.h>
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui/IVGui.h>
#include <vgui/ISystem.h>
#include <vgui/ISurface.h>
#include <vgui_controls/EditablePanel.h>

#include <vgui_controls/MenuButton.h>
#include <vgui_controls/Menu.h>
#include <vgui_controls/PHandle.h>

#include "IVGuiModule.h"
#include "vgui_BaseUI_Interface.h"
//#include "BasePanel.h"
#include "vgui_DebugSystemPanel.h"

// top level VGUI2 panel
CStaticPanel *staticPanel = NULL;

// base level panels for other subsystems, rooted on staticPanel
CEnginePanel *staticClientDLLPanel = NULL;
CEnginePanel *staticGameUIPanel = NULL;

// Want engine tools to be on top of other engine panels
CEnginePanel		*staticEngineToolsPanel = NULL;
CDebugSystemPanel *staticDebugSystemPanel = NULL;
extern CFocusOverlayPanel *staticFocusOverlayPanel; // in vgui_int.cpp

extern HWND* pmainwindow;
extern IVEngineClient *engineClient;

extern CreateInterfaceFn g_AppSystemFactory;

// functions to reference GameUI and GameConsole functions, from GameUI.dll
IGameUI *staticGameUIFuncs = NULL;
IGameConsole *staticGameConsole = NULL;

void SCR_CreateDisplayStatsPanel( vgui::Panel *parent );
void Con_CreateConsolePanel( vgui::Panel *parent );
void CL_CreateEntityReportPanel( vgui::Panel *parent );
void SetEngineVisible( bool state );
void ClearIOStates( void );

extern IMatSystemSurface *g_pMatSystemSurface;

//-----------------------------------------------------------------------------
// Purpose: Console command to hide the gameUI, most commonly called from gameUI.dll
//-----------------------------------------------------------------------------
CON_COMMAND( gameui_hide, "Hides the game UI" )
{
	EngineVGui()->HideGameUI();
}

//-----------------------------------------------------------------------------
// Purpose: Console command to activate the gameUI, most commonly called from gameUI.dll
//-----------------------------------------------------------------------------
CON_COMMAND( gameui_activate, "Shows the game UI" )
{
	EngineVGui()->ActivateGameUI();
}

//-----------------------------------------------------------------------------
// Purpose: Console command to enable progress bar for next load
//-----------------------------------------------------------------------------
void BaseUI_ProgressEnabled_f()
{
	EngineVGui()->EnabledProgressBarForNextLoad();
}
static ConCommand progress_enable("progress_enable", &BaseUI_ProgressEnabled_f );


class CEngineVGui : public IEngineVGuiInternal
{
public:
	CEngineVGui();
	virtual vgui::VPANEL GetPanel( VGuiPanel_t type );
	virtual void Init();
	virtual void Connect();
	virtual void Shutdown();
	virtual bool IsInitialized() const;
	virtual void PostInit();
	CreateInterfaceFn GetGameUIFactory()
	{
		return m_GameUIFactory;
	}

	virtual bool Key_Event( const InputEvent_t &event );
	virtual void UpdateButtonState( const InputEvent_t &event );
	virtual void Paint( PaintMode_t mode );
	virtual void ActivateGameUI();
	virtual bool HideGameUI();
	virtual bool IsGameUIVisible();
	virtual void ShowConsole();
	virtual void HideConsole();
	virtual void Simulate();

	virtual void OnLevelLoadingStarted();
	virtual void OnLevelLoadingFinished();
	virtual void NotifyOfServerConnect(const char *game, int IP, int connectionPort, int queryPort);
	virtual void NotifyOfServerDisconnect();
	virtual void UpdateProgressBar(LevelLoadingProgress_e progress);
	virtual void UpdateCustomProgressBar( float progress, const wchar_t *desc );
	virtual void StartCustomProgress();
	virtual void FinishCustomProgress();

	virtual void EnabledProgressBarForNextLoad()
	{
		m_bShowProgressDialog = true;
	}
	virtual void ShowErrorMessage();
	virtual void SetProgressBias( float bias );
	virtual void UpdateProgressBar( float progress );

private:
	bool IsShiftKeyDown();
	CON_COMMAND_MEMBER_F( CEngineVGui, "debugsystemui", ToggleDebugSystemUI, "Show/hide the debug system UI.", FCVAR_CHEAT );
	bool IsAltKeyDown();
	bool IsCtrlKeyDown();

	CSysModule *m_hStaticGameUIModule;
	CreateInterfaceFn m_GameUIFactory;
	vgui::IInputInternal *m_pInputInternal;
	bool m_bNoShaderAPI;

	// progress bar
	bool m_bShowProgressDialog;
	LevelLoadingProgress_e m_eLastProgressPoint;

	int m_nLastProgressPointRepeatCount;
	bool					m_bSaveProgress : 1;
	float					m_ProgressBias;
};

//-----------------------------------------------------------------------------
// Purpose: singleton accessor
//-----------------------------------------------------------------------------
static CEngineVGui g_EngineVGuiImp;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CEngineVGui, IEngineVGui, VENGINE_VGUI_VERSION, g_EngineVGuiImp );

IEngineVGuiInternal *EngineVGui()
{
	return &g_EngineVGuiImp;
}

CEngineVGui::CEngineVGui()
{
	m_hStaticGameUIModule = NULL;
	m_GameUIFactory = NULL;
	m_pInputInternal = NULL;
	m_bNoShaderAPI = false;
	m_bShowProgressDialog = false;
	m_bSaveProgress = false;
	m_ProgressBias = 0;
}

//-----------------------------------------------------------------------------
// A helper to play sounds through vgui
//-----------------------------------------------------------------------------
static void VGui_PlaySound(const char *pFileName)
{
	// Point at origin if they didn't specify a sound source.
	Vector vDummyOrigin;
	vDummyOrigin.Init();

	CSfxTable *pSound = (CSfxTable*)S_PrecacheSound(pFileName);
	if ( pSound )
	{
		S_StartDynamicSound(cl.viewentity, CHAN_AUTO, pSound, vDummyOrigin, 1.0, SNDLVL_IDLE, 0, PITCH_NORM);
	}
}

static void VGui_SetMousePos( int x, int y )
{
	if ( g_pVCR->GetMode() != VCR_Playback && !IsBackgroundTestRequested() )
		SetCursorPos( x, y );
}

void CEngineVGui::Init()
{
	if ( IsInitialized() )
		return;

	vgui::VGui_InitInterfacesList( "BaseUI", &g_AppSystemFactory, 1 );

	// load the GameUI dll
	char szDllName[512];
	_snprintf(szDllName, sizeof(szDllName), "bin\\gameui.dll" );
	COM_ExpandFilename(szDllName);
	COM_FixSlashes(szDllName);
	g_pFileSystem->GetLocalCopy(szDllName);

	m_hStaticGameUIModule = Sys_LoadModule(szDllName);
	m_GameUIFactory = Sys_GetFactory(m_hStaticGameUIModule);

	if( !m_GameUIFactory )
	{
		Sys_Error( "Could not load: %s\n", szDllName );
	}

	// get the initialization func
	staticGameUIFuncs = (IGameUI *)m_GameUIFactory(GAMEUI_INTERFACE_VERSION, NULL);
	staticGameConsole = (IGameConsole *)m_GameUIFactory(GAMECONSOLE_INTERFACE_VERSION, NULL);

	// Check for failure...
	if (!staticGameUIFuncs )
	{
		Sys_Error( "Could not get IGameUI interface %s from %s\n", GAMEUI_INTERFACE_VERSION, szDllName );
	}
	if (!staticGameConsole )
	{
		Sys_Error( "Could not get IGameConsole interface %s from %s\n", GAMECONSOLE_INTERFACE_VERSION, szDllName );
	}

	IClientStats* pVGuiMatSurfaceStats = ( IClientStats * )g_AppSystemFactory( INTERFACEVERSION_CLIENTSTATS, NULL );
	if (!pVGuiMatSurfaceStats)
	{
		Con_Printf( "Unable to init vgui materialsystem surface  stats version %s\n", INTERFACEVERSION_CLIENTSTATS );
	}
	else
	{
		g_EngineStats.InstallClientStats( pVGuiMatSurfaceStats );
	}

	m_bNoShaderAPI = CommandLine()->FindParm( "-noshaderapi" ) != 0;
	// The surface already uses the VCR hook for GetCursorPos.
	g_pMatSystemSurface->SetMouseCallbacks( NULL, &VGui_SetMousePos );

	// Need to be able to play sounds through vgui
	g_pMatSystemSurface->InstallPlaySoundFunc( VGui_PlaySound );

		// load scheme
	if (!vgui::scheme()->LoadSchemeFromFile("Resource/TrackerScheme.res", "Tracker"))
	{
		Con_Printf("Error loading '%s'\n", "Resource/TrackerScheme.res");
	}

	// Start the App running
	vgui::ivgui()->Start();
	vgui::ivgui()->SetSleep(false);

	// setup base panel for the whole VGUI System
	// The root panel for everything ( NULL parent makes it a child of the embedded panel )

	// Ideal hierarchy:

	// Root -- staticPanel
	//		staticBackgroundImagePanel (from gamui) zpos == 0
	//      staticClientDLLPanel ( zpos == 25 )
	//		staticEngineToolsPanel ( zpos == 75 )
	//		staticGameUIPanel ( GameUI stuff ) ( zpos == 100 )
	//		staticDebugSystemPanel ( Engine debug stuff ) zpos == 125 )
	staticPanel = new CStaticPanel( NULL, "staticPanel" );

	staticPanel->SetBounds( 0,0,vid.width,vid.height);
	staticPanel->SetPaintBorderEnabled(false);
	staticPanel->SetPaintBackgroundEnabled(false);
	staticPanel->SetPaintEnabled(false);
	staticPanel->SetVisible(true);
	staticPanel->SetCursor( vgui::dc_none );
	staticPanel->SetZPos(0);
	staticPanel->SetVisible(true);
	staticPanel->SetParent( vgui::surface()->GetEmbeddedPanel() );

	staticClientDLLPanel = new CEnginePanel( staticPanel, "staticClientDLLPanel" );
	staticClientDLLPanel->SetBounds( 0, 0, vid.width, vid.height );
	staticClientDLLPanel->SetPaintBorderEnabled(false);
	staticClientDLLPanel->SetPaintBackgroundEnabled(false);
	staticClientDLLPanel->SetKeyBoardInputEnabled( false );	// popups in the client DLL can enable this.
	staticClientDLLPanel->SetPaintEnabled(false);
	staticClientDLLPanel->SetVisible( false );
	staticClientDLLPanel->SetCursor( vgui::dc_none );
	staticClientDLLPanel->SetZPos( 25 );

	staticEngineToolsPanel = new CEnginePanel( staticPanel, "Engine Tools" );
	staticEngineToolsPanel->SetBounds( 0, 0, vid.width, vid.height );
	staticEngineToolsPanel->SetPaintBorderEnabled(false);
	staticEngineToolsPanel->SetPaintBackgroundEnabled(false);
	staticEngineToolsPanel->SetPaintEnabled(false);
	staticEngineToolsPanel->SetVisible( true );
	staticEngineToolsPanel->SetCursor( vgui::dc_none );
	staticEngineToolsPanel->SetZPos( 75 );

	staticGameUIPanel = new CEnginePanel( staticPanel, "GameUI Panel" );
	staticGameUIPanel->SetBounds( 0, 0, vid.width, vid.height );
	staticGameUIPanel->SetPaintBorderEnabled(false);
	staticGameUIPanel->SetPaintBackgroundEnabled(false);
	staticGameUIPanel->SetPaintEnabled(false);
	staticGameUIPanel->SetVisible( true );
	staticGameUIPanel->SetCursor( vgui::dc_none );
	staticGameUIPanel->SetZPos( 100 );

	staticDebugSystemPanel = new CDebugSystemPanel( staticPanel, "Engine Debug System" );
	staticDebugSystemPanel->SetZPos( 125 );

	// Install demo playback/editing UI
	CDemoUIPanel::InstallDemoUI( staticEngineToolsPanel );

	// Create an initialize bug reporting system
	bugreporter->InstallBugReportingUI( staticEngineToolsPanel );
	bugreporter->Init();

	// Make sure this is on top of everything
	staticFocusOverlayPanel = new CFocusOverlayPanel( staticPanel, "FocusOverlayPanel" );
	staticFocusOverlayPanel->SetBounds( 0,0,vid.width,vid.height );
	staticFocusOverlayPanel->SetZPos( 150 );
	staticFocusOverlayPanel->MoveToFront();

	// Create engine vgui panels
	Con_CreateConsolePanel( staticEngineToolsPanel );
	CL_CreateEntityReportPanel( staticEngineToolsPanel );
	SCR_CreateDisplayStatsPanel( staticEngineToolsPanel );

	// Make sure that these materials are in the materials cache
	materialSystemInterface->CacheUsedMaterials();

	// load the base localization file
	vgui::localize()->AddFile( vgui::filesystem(), "Resource/valve_%language%.txt" );

	// don't need to load the "valve" localization file twice
	// Each mod acn have its own language.txt in addition to the valve_%%langauge%%.txt file under defaultgamedir.
	vgui::localize()->AddFile( vgui::filesystem(), "Resource/%language%.txt" );

	COM_TimestampedLog( "staticGameUIFuncs->Initialize" );

	staticGameUIFuncs->Initialize( g_AppSystemFactory );

	COM_TimestampedLog( "staticGameUIFuncs->Start" );
	staticGameUIFuncs->Start();

	// setup console
	if ( staticGameConsole )
	{
		staticGameConsole->Initialize();
		staticGameConsole->SetParent(staticGameUIPanel->GetVPanel());
	}

	// show the game UI
	COM_TimestampedLog( "ActivateGameUI()" );
	ActivateGameUI();

	if ( staticGameConsole &&
		!CommandLine()->CheckParm( "-forcestartupmenu" ) &&
		!CommandLine()->CheckParm( "-hideconsole" ) &&
		( CommandLine()->FindParm( "-toconsole" ) || CommandLine()->FindParm( "-console" ) || CommandLine()->FindParm( "-rpt" ) || CommandLine()->FindParm( "-allowdebug" ) ) )
	{
		// activate the console
		staticGameConsole->Activate();
	}

	extern CUtlVector<char> g_TempConsoleBuffer;
	// write contents of temp buffer into console
	g_TempConsoleBuffer.AddToTail('\0');
	VGui_ConPrintf( (const char *)g_TempConsoleBuffer.Base() );
	g_TempConsoleBuffer.Purge();
	Con_FlushEarlyCapture();

}

void CEngineVGui::PostInit()
{
	staticGameUIFuncs->PostInit();
}

//-----------------------------------------------------------------------------
// Purpose: connects interfaces in gameui
//-----------------------------------------------------------------------------
void CEngineVGui::Connect()
{
	m_pInputInternal = (vgui::IInputInternal *)g_GameSystemFactory( VGUI_INPUTINTERNAL_INTERFACE_VERSION,  NULL );
	staticGameUIFuncs->Connect( g_GameSystemFactory );
}

//-----------------------------------------------------------------------------
// Are we initialized?
//-----------------------------------------------------------------------------
bool CEngineVGui::IsInitialized() const
{
	return staticPanel != NULL;
}

//-----------------------------------------------------------------------------
// Purpose: Called to Shutdown the game UI system
//-----------------------------------------------------------------------------
void CEngineVGui::Shutdown()
{
	bugreporter->Shutdown();

	// This will delete the engine subpanel since it's a child
	delete staticPanel;
	staticPanel = NULL;
	staticGameUIPanel = NULL;
	staticClientDLLPanel	= NULL;
	staticEngineToolsPanel = NULL;
	staticDebugSystemPanel = NULL;
	staticFocusOverlayPanel = NULL;

	// Give panels a chance to settle so things
	//  Marked for deletion will actually get deleted
	vgui::ivgui()->RunFrame();

	// unload the gameUI
	staticGameUIFuncs->Shutdown();
	Sys_UnloadModule(m_hStaticGameUIModule);
	m_hStaticGameUIModule = NULL;
	m_GameUIFactory = NULL;

	staticGameUIFuncs = NULL;
	staticGameConsole = NULL;
	m_pInputInternal = NULL;
	vgui::ivgui()->Stop();
}

//-----------------------------------------------------------------------------
// Purpose: Hides an Game UI related features (not client UI stuff tho!)
//-----------------------------------------------------------------------------
bool CEngineVGui::HideGameUI()
{
	extern ConVar map_background_active;
	if ( !staticGameUIFuncs || map_background_active.GetBool() )
		return false;

	const char *levelName = engineClient->GetLevelName();

	if (levelName && levelName[0])
	{
		staticGameUIPanel->SetVisible(false);
		staticGameUIPanel->SetPaintBackgroundEnabled(false);

		staticClientDLLPanel->SetVisible(true);
		staticClientDLLPanel->SetMouseInputEnabled(true);
		SetEngineVisible( true );
		staticGameUIFuncs->OnGameUIHidden();
	}
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Shows any GameUI related panels
//-----------------------------------------------------------------------------
void CEngineVGui::ActivateGameUI()
{
	if ( !staticGameUIFuncs )
		return;

	ClearIOStates();

	staticGameUIPanel->SetVisible(true);
	staticGameUIPanel->MoveToFront();
	staticClientDLLPanel->SetVisible(false);
	staticClientDLLPanel->SetMouseInputEnabled(false);
	vgui::surface()->SetCursor( vgui::dc_arrow );
	SetEngineVisible( false );
	staticGameUIFuncs->OnGameUIActivated();
}

//-----------------------------------------------------------------------------
// Purpose: Hides the game console (but not the complete GameUI!)
//-----------------------------------------------------------------------------
void CEngineVGui::HideConsole()
{
	staticGameConsole->Hide();
}

void CEngineVGui::ShowConsole()
{
	staticGameConsole->Activate();

	staticClientDLLPanel->SetVisible(false);
	staticClientDLLPanel->SetMouseInputEnabled(false);

}

bool CEngineVGui::IsGameUIVisible()
{
	return staticGameUIPanel && staticGameUIPanel->IsVisible();
}

void CEngineVGui::UpdateButtonState( const InputEvent_t &event )
{
	if ( m_pInputInternal )
		m_pInputInternal->UpdateButtonState( event );
}

bool CEngineVGui::Key_Event( const InputEvent_t &event )
{
	bool bDown = event.m_nType != IE_ButtonReleased;
	ButtonCode_t code = (ButtonCode_t)event.m_nData;

	if ( IsShiftKeyDown() )
	{
		switch( code )
		{
		case KEY_F1:
			if ( bDown )
			{
				Cbuf_AddText( "debugsystemui\n" );
			}
			return true;

		case KEY_F2:
			if ( bDown )
			{
				Cbuf_AddText( "demoui\n" );
			}
			return true;
		}
	}

	if ( code == KEY_BACKQUOTE && ( IsAltKeyDown() || IsCtrlKeyDown() ) )
		return true;

	if ( bDown && code == KEY_ESCAPE )
	{
		if ( IsGameUIVisible()  )
		{
			// Don't allow hiding of the game ui if there's no level
			const char *pLevelName = engineClient->GetLevelName();
			if ( pLevelName && pLevelName[0] )
			{
				Cbuf_AddText( "gameui_hide\n" );
				if ( VGui_IsDebugSystemVisible() )
				{
					Cbuf_AddText( "debugsystemui 0\n" );
				}
			}
		}
		else
		{
			Cbuf_AddText( "gameui_activate\n" );
		}
		return true;
	}

	if ( g_pMatSystemSurface && g_pMatSystemSurface->HandleInputEvent( event ) )
	{
		if ( code == KEY_BACKQUOTE )
			return false;
		return true;
	}

	return false;
}

void CEngineVGui::ToggleDebugSystemUI( const CCommand &args )
{
	if ( !staticDebugSystemPanel )
		return;

	bool bVisible;
	if ( args.ArgC() == 1 )
	{
		// toggle the game UI
		bVisible = !VGui_IsDebugSystemVisible();
	}
	else
	{
		bVisible = atoi( args[1] ) != 0;
	}

	if ( !bVisible )
	{
		staticDebugSystemPanel->SetVisible( false );
		SetEngineVisible( true );
	}
	else
	{
		// clear any keys that might be stuck down
		ClearIOStates();
		staticDebugSystemPanel->SetVisible( true );
		SetEngineVisible( false );
	}
}

bool CEngineVGui::IsShiftKeyDown( void )
{
	if ( !vgui::input() )
		return false;

	return vgui::input()->IsKeyDown( vgui::KEY_LSHIFT ) || vgui::input()->IsKeyDown( vgui::KEY_RSHIFT );
}

bool CEngineVGui::IsAltKeyDown( void )
{
	if ( !vgui::input() )
		return false;

	return vgui::input()->IsKeyDown( vgui::KEY_LALT ) || vgui::input()->IsKeyDown( vgui::KEY_RALT );
}

bool CEngineVGui::IsCtrlKeyDown( void )
{
	if ( !vgui::input() )
		return false;

	return vgui::input()->IsKeyDown( vgui::KEY_LCONTROL ) || vgui::input()->IsKeyDown( vgui::KEY_RCONTROL );
}

void CEngineVGui::Simulate()
{
	staticGameUIFuncs->RunFrame();
	vgui::ivgui()->RunFrame();
}

void CEngineVGui::Paint( PaintMode_t mode )
{
	VPROF( "CEngineVGui::Paint" );
	if ( m_bNoShaderAPI || !( mode & PAINT_UIPANELS ) )
		return;

	vgui::VPANEL pVPanel = vgui::surface()->GetEmbeddedPanel();
	if ( !pVPanel )
		return;

	RECT rect;
	GetClientRect( *pmainwindow, &rect );
	int right = rect.right, bottom = rect.bottom;
	vgui::Panel *panel = staticPanel;
	if ( panel->GetWide() != right || panel->GetTall() != bottom )
	{
		// The beta surface has no OnScreenSizeChanged notification.
		panel->SetBounds( 0, 0, right, bottom );
		staticClientDLLPanel->SetSize( right, bottom );
		staticEngineToolsPanel->SetSize( right, bottom );
		staticGameUIPanel->SetSize( right, bottom );
		staticFocusOverlayPanel->SetSize( right, bottom );
	}
	panel->Repaint();

	vgui::surface()->PaintTraverse( pVPanel );
}

//-----------------------------------------------------------------------------
// Purpose: Retrieve specified root panel
// Input  : type -
// Output : vgui::Panel
//-----------------------------------------------------------------------------
vgui::VPANEL CEngineVGui::GetPanel( VGuiPanel_t type )
{
	switch ( type )
	{
	default:
	case PANEL_ROOT:
		return staticPanel->GetVPanel();
	case PANEL_GAMEDLL:
	case PANEL_CLIENTDLL_TOOLS:
	case PANEL_CLIENTDLL:
		return staticClientDLLPanel->GetVPanel();
	case PANEL_GAMEUIDLL:
		return staticGameUIPanel->GetVPanel();
	case PANEL_TOOLS:
		return staticEngineToolsPanel->GetVPanel();
	}
}

// list of progress bar strings
struct LoadingProgressDescription_t
{
	LevelLoadingProgress_e eProgress;	// current progress
	int nPercent;						// % of the total time this is at
	int nRepeat;						// number of times this is expected to repeat (usually 0)
	const char *pszDesc;				// user description of progress
};

LoadingProgressDescription_t g_ListenServerLoadingProgressDescriptions[] =
{
	{ PROGRESS_NONE,						0,		0,		NULL },
	{ PROGRESS_SPAWNSERVER,					2,		0,		"#LoadingProgress_SpawningServer" },
	{ PROGRESS_LOADWORLDMODEL,				4,		7,		"#LoadingProgress_LoadMap" },
	{ PROGRESS_CREATENETWORKSTRINGTABLES,	23,		0,		NULL },
	{ PROGRESS_PRECACHEWORLD,				23,		0,		"#LoadingProgress_PrecacheWorld" },
	{ PROGRESS_CLEARWORLD,					23,		0,		NULL },
	{ PROGRESS_LEVELINIT,					34,		0,		"#LoadingProgress_LoadResources" },
	{ PROGRESS_PRECACHE,					35,		239,	NULL },
	{ PROGRESS_ACTIVATESERVER,				68,		0,		NULL },
	{ PROGRESS_SIGNONCHALLENGE,				68,		0,		NULL },
	{ PROGRESS_SIGNONCONNECT,				70,		0,		NULL },
	{ PROGRESS_SIGNONCONNECTED,				73,		0,		"#LoadingProgress_SignonLocal" },
	{ PROGRESS_PROCESSSERVERINFO,			75,		0,		NULL },
	{ PROGRESS_PROCESSSTRINGTABLE,			77,		12,		NULL },	// 16
	{ PROGRESS_SIGNONNEW,					84,		0,		NULL },
	{ PROGRESS_SENDCLIENTINFO,				88,		0,		NULL },
	{ PROGRESS_SENDSIGNONDATA,				91,		0,		"#LoadingProgress_SignonDataLocal" },
	{ PROGRESS_SIGNONSPAWN,					94,		0,		NULL },
	{ PROGRESS_FULLYCONNECTED,				97,		0,		NULL },
	{ PROGRESS_READYTOPLAY,					99,		0,		NULL },
	{ PROGRESS_HIGHESTITEM,					100,	0,		NULL },
};

LoadingProgressDescription_t g_RemoteConnectLoadingProgressDescriptions[] =
{
	{ PROGRESS_NONE,						0,		0,		NULL },
	{ PROGRESS_CHANGELEVEL,					1,		0,		"#LoadingProgress_Changelevel" },
	{ PROGRESS_BEGINCONNECT,				5,		0,		"#LoadingProgress_BeginConnect" },
	{ PROGRESS_SIGNONCHALLENGE,				10,		0,		"#LoadingProgress_Connecting" },
	{ PROGRESS_SIGNONCONNECTED,				15,		0,		NULL },
	{ PROGRESS_PROCESSSERVERINFO,			20,		0,		"#LoadingProgress_ProcessServerInfo" },
	{ PROGRESS_PROCESSSTRINGTABLE,			25,		11,		NULL },
	{ PROGRESS_LOADWORLDMODEL,				45,		7,		"#LoadingProgress_LoadMap" },
	{ PROGRESS_SIGNONNEW,					75,		0,		NULL },
	{ PROGRESS_SENDCLIENTINFO,				80,		0,		"#LoadingProgress_SendClientInfo" },
	{ PROGRESS_SENDSIGNONDATA,				85,		0,		"#LoadingProgress_SignonData" },
	{ PROGRESS_SIGNONSPAWN,					90,		0,		NULL },
	{ PROGRESS_FULLYCONNECTED,				95,		0,		NULL },
	{ PROGRESS_READYTOPLAY,					99,		0,		NULL },
	{ PROGRESS_HIGHESTITEM,					100,	0,		NULL },
};

static LoadingProgressDescription_t *g_pLoadingProgressDescriptions = NULL;

//-----------------------------------------------------------------------------
// Purpose: returns current progress point description
//-----------------------------------------------------------------------------
LoadingProgressDescription_t &GetProgressDescription(int eProgress)
{
	// search for the item in the current list
	int i = 0;
	while (g_pLoadingProgressDescriptions[i].eProgress != PROGRESS_HIGHESTITEM)
	{
		// find the closest match
		if (g_pLoadingProgressDescriptions[i].eProgress >= eProgress)
			return g_pLoadingProgressDescriptions[i];

		++i;
	}

	// not found
	return g_pLoadingProgressDescriptions[0];
}

extern int NET_IsConfigured( void );

//-----------------------------------------------------------------------------
// Purpose: transition handler
//-----------------------------------------------------------------------------
void CEngineVGui::OnLevelLoadingStarted()
{
	if (!staticGameUIFuncs)
		return;

	// we've starting loading a level/connecting to a server
	staticGameUIFuncs->OnLevelLoadingStarted( m_bShowProgressDialog );

	m_eLastProgressPoint = PROGRESS_NONE;
	m_nLastProgressPointRepeatCount = 0;
	m_ProgressBias = 0;

	// choose which progress bar to use
	if (NET_IsConfigured())
	{
		// we're connecting
		g_pLoadingProgressDescriptions = g_RemoteConnectLoadingProgressDescriptions;
	}
	else
	{
		g_pLoadingProgressDescriptions = g_ListenServerLoadingProgressDescriptions;
	}

	if ( m_bShowProgressDialog )
	{
		ActivateGameUI();
	}

	m_bShowProgressDialog = false;
}

//-----------------------------------------------------------------------------
// Purpose: transition handler
//-----------------------------------------------------------------------------
void CEngineVGui::OnLevelLoadingFinished()
{
	if (!staticGameUIFuncs)
		return;

	staticGameUIFuncs->OnLevelLoadingFinished( gfExtendedError, gszDisconnectReason, NULL );
	m_eLastProgressPoint = PROGRESS_NONE;

	// clear any error message
	gfExtendedError = false;
	gszDisconnectReason[0] = 0;

	g_pLoadingProgressDescriptions = NULL;
	HideGameUI();
}

//-----------------------------------------------------------------------------
// Purpose: transition handler
//-----------------------------------------------------------------------------
void CEngineVGui::ShowErrorMessage()
{
	if (!staticGameUIFuncs || !gfExtendedError)
		return;

	staticGameUIFuncs->OnLevelLoadingFinished( gfExtendedError, gszDisconnectReason, NULL );
	m_eLastProgressPoint = PROGRESS_NONE;

	// clear any error message
	gfExtendedError = false;
	gszDisconnectReason[0] = 0;

	HideGameUI();
}


//-----------------------------------------------------------------------------
// Purpose: Updates progress
//-----------------------------------------------------------------------------
void CEngineVGui::UpdateProgressBar(LevelLoadingProgress_e progress)
{
	if (!staticGameUIFuncs)
		return;

	if (!g_pLoadingProgressDescriptions)
		return;

	// don't go backwards
	if (progress < m_eLastProgressPoint)
		return;

	// count progress repeats
	if (progress == m_eLastProgressPoint)
	{
		++m_nLastProgressPointRepeatCount;
	}
	else
	{
		m_nLastProgressPointRepeatCount = 0;
	}

	// construct a string describing it
	LoadingProgressDescription_t &desc = GetProgressDescription(progress);

	// calculate partial progress
	float flPerc = desc.nPercent / 100.0f;
	if ( desc.nRepeat > 1 && m_nLastProgressPointRepeatCount )
	{
		// cap the repeat count
		m_nLastProgressPointRepeatCount = min(m_nLastProgressPointRepeatCount, desc.nRepeat);

		// next progress point
		float flNextPerc = GetProgressDescription(progress + 1).nPercent / 100.0f;

		// move along partially towards the next tick
		flPerc += (flNextPerc - flPerc) * ((float)m_nLastProgressPointRepeatCount / desc.nRepeat);
	}

	// the bias allows the loading bar to have an optional reserved initial band
	// isolated from the normal progress descriptions
	flPerc = flPerc * ( 1.0f - m_ProgressBias ) + m_ProgressBias;

	if ( staticGameUIFuncs->UpdateProgressBar( flPerc, desc.pszDesc ) )
	{
		// re-render vgui on screen
		extern void V_RenderVGuiOnly();
		V_RenderVGuiOnly();
	}

	m_eLastProgressPoint = progress;
}

//-----------------------------------------------------------------------------
// Purpose: Updates progress
//-----------------------------------------------------------------------------
void CEngineVGui::UpdateCustomProgressBar( float progress, const wchar_t *desc )
{
	if (!staticGameUIFuncs)
		return;

	char ansi[1024];
	vgui::localize()->ConvertUnicodeToANSI( desc, ansi, sizeof( ansi ) );

	if ( staticGameUIFuncs->UpdateProgressBar( progress, ansi ) )
	{
		// re-render vgui on screen
		extern void V_RenderVGuiOnly();
		V_RenderVGuiOnly();
	}
}

void CEngineVGui::StartCustomProgress()
{
	if (!staticGameUIFuncs)
		return;

	// we've starting loading a level/connecting to a server
	staticGameUIFuncs->OnLevelLoadingStarted(true);
	m_bSaveProgress = staticGameUIFuncs->SetShowProgressText( true );
}

void CEngineVGui::FinishCustomProgress()
{
	if (!staticGameUIFuncs)
		return;

	staticGameUIFuncs->SetShowProgressText( m_bSaveProgress );
	staticGameUIFuncs->OnLevelLoadingFinished( false, "", "" );
}

void CEngineVGui::SetProgressBias( float bias )
{
	m_ProgressBias = bias;
}

void CEngineVGui::UpdateProgressBar( float progress )
{
	if ( !staticGameUIFuncs )
		return;

	if ( staticGameUIFuncs->UpdateProgressBar( progress, "" ) )
	{
		// re-render vgui on screen
		extern void V_RenderVGuiOnly();
		V_RenderVGuiOnly();
	}
}

//-----------------------------------------------------------------------------
// Purpose: notification
//-----------------------------------------------------------------------------
void CEngineVGui::NotifyOfServerConnect(const char *game, int IP, int connectionPort, int queryPort)
{
	if (!staticGameUIFuncs)
		return;

	staticGameUIFuncs->OnConnectToServer2(game, IP, connectionPort, queryPort);
}

//-----------------------------------------------------------------------------
// Purpose: notification
//-----------------------------------------------------------------------------
void CEngineVGui::NotifyOfServerDisconnect()
{
	if (!staticGameUIFuncs)
		return;

	staticGameUIFuncs->OnDisconnectFromServer( STEAMLOGINFAILURE_NONE );
	ActivateGameUI();
}
