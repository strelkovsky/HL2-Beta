//======== (C) Copyright 1999, 2000 Valve, L.L.C. All rights reserved. ========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// Purpose: 
//
// $Workfile:     $
// $Date:         $
// $NoKeywords: $
//=============================================================================
#include "winquake.h"
#include "sys.h"
#include "iengine.h"
#include <stdlib.h>
#include "tier2/tier2.h"
#include "inputsystem/iinputsystem.h"
#include "sys_dll.h"
#include "keys.h"
#include "engine_launcher_api.h"
#include "dll_state.h"
#include "ivideomode.h"
#include "vstdlib/icommandline.h"
#include "sys_mainwind.h"
#include "igame.h"
#include "cd.h"
#include "cd_internal.h"
#include "cdll_engine_int.h"
#include "ithread.h"
#include "host.h"
#include "profile.h"
#include "cdll_int.h"
#include "tier3/tier3.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "sound.h"
#include "conprint.h"
#include "tier0/vcrmode.h"
#include "gl_matsysiface.h"
#include "filesystem_engine.h"
#include <KeyValues.h>
#include <float.h>
#include <vfw.h>
#include "common.h"
#include "bink/bink.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


void S_BlockSound (void);
void S_UnblockSound (void);
void ClearIOStates( void );


//-----------------------------------------------------------------------------
// Game input events
//-----------------------------------------------------------------------------
enum GameInputEventType_t
{
	IE_Close = IE_FirstAppEvent,
	IE_WindowMove,
	IE_AppActivated,
	IE_RecordGameMessage,
};

//-----------------------------------------------------------------------------
// Purpose: Main game interface, including message pump and window creation
//-----------------------------------------------------------------------------
class CGame : public IGame
{
public:
					CGame( void );
	virtual			~CGame( void );

	bool			Init( void *pvInstance );
	bool			Shutdown( void );

	bool			CreateGameWindow( void );
	void			PlayStartupVideos( void );
	void			GetDesktopInfo( int &width, int &height, int &refreshrate );
	void			SetGameWindow( void *hWnd );
	bool			InputAttachToGameWindow();
	void			InputDetachFromGameWindow();

	HWND			GetMainWindow( void );
	HWND			*GetMainWindowAddress( void );

	void			SetWindowXY( int x, int y );
	void			SetWindowSize( int w, int h );
	void			GetWindowRect( int *x, int *y, int *w, int *h );

	bool			IsActiveApp( void );
	bool			IsMultiplayer( void );

public:
	void			SetMainWindow( HWND window );
	void			SetActiveApp( bool active );
	LRESULT				WindowProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam );


// Message handlers.
public:
	void	HandleMsg_WindowMove( const InputEvent_t &event );
	void	HandleMsg_ActivateApp( const InputEvent_t &event );
	void	HandleMsg_Close( const InputEvent_t &event );

	// Call the appropriate HandleMsg_ function.
	void	DispatchInputEvent( const InputEvent_t &event );

	// Dispatch all the queued up messages.
	virtual void	DispatchAllStoredGameMessages();
private:
	void			AppActivate( bool fActive );
	bool			PlayVideoAndWait( const char *filename );

private:
	bool AttachToWindow();
	void DetachFromWindow();

	static const wchar_t CLASSNAME[];

	HWND			m_hWindow;
	HWND			m_hGameWindow;
	WNDPROC			m_ChainedWindowProc;
	RECT			m_LastRestoredClientRect;
	HINSTANCE		m_hInstance;

	int				m_x;
	int				m_y;
	int				m_width;
	int				m_height;
	bool			m_bActiveApp;
	bool			m_bMultiplayer;
};


static CGame g_Game;
IGame *game = ( IGame * )&g_Game;

const wchar_t CGame::CLASSNAME[] = L"Valve001";


// These are all the windows messages that can change game state.
// See CGame::WindowProc for a description of how they work.
struct GameMessageHandler_t
{
	int	m_nEventType;
	void (CGame::*pFn)( const InputEvent_t &event );
};

GameMessageHandler_t g_GameMessageHandlers[] =
{
	{ IE_AppActivated,			&CGame::HandleMsg_ActivateApp },
	{ IE_WindowMove,			&CGame::HandleMsg_WindowMove },
	{ IE_Close,					&CGame::HandleMsg_Close },
	{ IE_Quit,					&CGame::HandleMsg_Close },
};


void CGame::AppActivate( bool fActive )
{
	// If text mode, force it to be active.
	if ( g_bTextMode )
	{
		fActive = true;
	}

	if ( IsActiveApp() == fActive )
		return;

#ifndef SWDS
	if ( host_initialized )
	{
		if ( fActive )
		{
			videomode->RestoreVideo();

			ClearIOStates();
			UpdateMaterialSystemConfig();

			cdaudio->Resume();
		}
		else
		{
			ClearIOStates();
			if ( g_ClientDLL )
				g_ClientDLL->IN_DeactivateMouse();

			cdaudio->Pause();

			videomode->ReleaseVideo();
		}
	}
#endif

	SetActiveApp( fActive );
}

void CGame::HandleMsg_WindowMove( const InputEvent_t &event )
{
	game->SetWindowXY( event.m_nData, event.m_nData2 );
#ifndef SWDS
	videomode->UpdateWindowPosition();
#endif
}

void CGame::HandleMsg_ActivateApp( const InputEvent_t &event )
{
	AppActivate( event.m_nData ? true : false );
}

void CGame::HandleMsg_Close( const InputEvent_t &event )
{
	if ( eng->GetState() == DLL_ACTIVE )
	{
		eng->SetQuitting( IEngine::QUIT_TODESKTOP );
	}
}

void CGame::DispatchInputEvent( const InputEvent_t &event )
{
	switch( event.m_nType )
	{
	// Handle button events specially,
	// since we have all manner of crazy filtering going on	when dealing with them
	case IE_ButtonPressed:
	case IE_ButtonDoubleClicked:
	case IE_ButtonReleased:
		Key_Event( event );
		break;

	default:
		// Let vgui have the first whack at events
		if ( g_pMatSystemSurface && g_pMatSystemSurface->HandleInputEvent( event ) )
			break;

		for ( int i=0; i < ARRAYSIZE( g_GameMessageHandlers ); i++ )
		{
			if ( g_GameMessageHandlers[i].m_nEventType == event.m_nType )
			{
				(this->*g_GameMessageHandlers[i].pFn)( event );
				break;
			}
		}
		break;
	}
}


void CGame::DispatchAllStoredGameMessages()
{
	// The beta VCR stream stores Win32 messages. Translate them only during playback.
	if ( g_pVCR->GetMode() == VCR_Playback )
	{
		UINT msg;
		WPARAM wParam;
		LPARAM lParam;
		while ( g_pVCR->Hook_PlaybackGameMsg( msg, wParam, lParam ) )
		{
			InputEvent_t event = {};
			event.m_nTick = g_pInputSystem->GetPollTick();
			switch ( msg )
			{
			case WM_CHAR:
			case WM_SYSCHAR:
				event.m_nType = IE_KeyTyped;
				event.m_nData = wParam;
				break;
			case WM_SETCURSOR:
				event.m_nType = IE_SetCursor;
				break;
			case WM_MOUSEMOVE:
				event.m_nType = IE_AnalogValueChanged;
				event.m_nData = MOUSE_XY;
				event.m_nData2 = (short)LOWORD( lParam );
				event.m_nData3 = (short)HIWORD( lParam );
				break;
			case WM_ACTIVATEAPP:
				event.m_nType = IE_AppActivated;
				event.m_nData = wParam;
				break;
			case WM_MOVE:
				event.m_nType = IE_WindowMove;
				event.m_nData = (short)LOWORD( lParam );
				event.m_nData2 = (short)HIWORD( lParam );
				break;
			case WM_CLOSE:
			case WM_QUIT:
				event.m_nType = IE_Close;
				break;
			case WM_KEYDOWN:
			case WM_SYSKEYDOWN:
			case WM_KEYUP:
			case WM_SYSKEYUP:
				event.m_nType = ( msg == WM_KEYUP || msg == WM_SYSKEYUP ) ? IE_ButtonReleased : IE_ButtonPressed;
				event.m_nData = g_pInputSystem->ScanCodeToButtonCode( lParam );
				event.m_nData2 = g_pInputSystem->VirtualKeyToButtonCode( wParam );
				if ( event.m_nType == IE_ButtonPressed )
				{
					if ( !( lParam & ( 1 << 30 ) ) )
						DispatchInputEvent( event );
					event.m_nType = IE_KeyCodeTyped;
					event.m_nData = event.m_nData2;
					for ( int i = 0; i < LOWORD( lParam ); ++i )
						DispatchInputEvent( event );
					continue;
				}
				break;
			case WM_MOUSEWHEEL:
				event.m_nType = IE_ButtonPressed;
				event.m_nData = (short)HIWORD( wParam ) > 0 ? MOUSE_WHEEL_UP : MOUSE_WHEEL_DOWN;
				event.m_nData2 = event.m_nData;
				DispatchInputEvent( event );
				event.m_nType = IE_ButtonReleased;
				DispatchInputEvent( event );
				event.m_nType = IE_AnalogValueChanged;
				event.m_nData = MOUSE_WHEEL;
				event.m_nData3 = (short)HIWORD( wParam ) / WHEEL_DELTA;
				break;
			default:
				if ( msg < WM_LBUTTONDOWN || msg > MS_WM_XBUTTONDBLCLK )
					continue;
				event.m_nType = IE_LocateMouseClick;
				event.m_nData = (short)LOWORD( lParam );
				event.m_nData2 = (short)HIWORD( lParam );
				DispatchInputEvent( event );
				event.m_nType = ( msg == WM_LBUTTONUP || msg == WM_RBUTTONUP || msg == WM_MBUTTONUP || msg == MS_WM_XBUTTONUP ) ? IE_ButtonReleased : IE_ButtonPressed;
				event.m_nData = msg >= MS_WM_XBUTTONDOWN ? ( HIWORD( wParam ) == 1 ? MOUSE_4 : MOUSE_5 ) : MOUSE_LEFT + ( msg - WM_LBUTTONDOWN ) / 3;
				event.m_nData2 = event.m_nData;
				if ( msg == WM_LBUTTONDBLCLK || msg == WM_RBUTTONDBLCLK || msg == WM_MBUTTONDBLCLK || msg == MS_WM_XBUTTONDBLCLK )
					event.m_nType = IE_ButtonDoubleClicked;
				break;
			}
			DispatchInputEvent( event );
		}
	}
	else
	{
		int nEventCount = g_pInputSystem->GetEventCount();
		const InputEvent_t *pEvents = g_pInputSystem->GetEventData();
		for ( int i = 0; i < nEventCount; ++i )
		{
			const InputEvent_t &event = pEvents[i];
			switch ( event.m_nType )
			{
			case IE_RecordGameMessage:
				g_pVCR->Hook_RecordGameMsg( event.m_nData, event.m_nData2, event.m_nData3 );
				continue;
			case IE_WindowMove:
				g_pVCR->Hook_RecordGameMsg( WM_MOVE, 0, MAKELPARAM( event.m_nData, event.m_nData2 ) );
				break;
			case IE_AppActivated:
				g_pVCR->Hook_RecordGameMsg( WM_ACTIVATEAPP, event.m_nData, 0 );
				break;
			case IE_Close:
				g_pVCR->Hook_RecordGameMsg( WM_CLOSE, 0, 0 );
				break;
			}
			DispatchInputEvent( event );
		}
		g_pVCR->Hook_RecordEndGameMsg();
	}
}


LRESULT CGame::WindowProc (
    HWND    hWnd,
    UINT    uMsg,
    WPARAM  wParam,
    LPARAM  lParam)

{
	LRESULT			lRet = 0;
	HDC				hdc;
	PAINTSTRUCT		ps;

	
	//
	// NOTE: the way this function works is to handle all messages that just call through to
	// Windows or provide data to it.
	//
	// Any messages that change the engine's internal state (like key events) are stored in a list
	// and processed at the end of the frame. This is necessary for VCR mode to work correctly because
	// Windows likes to pump messages during some of its API calls like SetWindowPos, and unless we add
	// custom code around every Windows API call so VCR mode can trap the wndproc calls, VCR mode can't 
	// reproduce the calls to the wndproc.
	//


	// The editor still owns non-input messages, including painting and close.
	const bool bEditorWindow = m_hGameWindow && m_ChainedWindowProc && hWnd == m_hWindow;
	if ( bEditorWindow && !( uMsg >= WM_KEYFIRST && uMsg <= WM_KEYLAST ) &&
		 !( uMsg >= WM_MOUSEFIRST && uMsg <= MS_WM_XBUTTONDBLCLK ) )
		return CallWindowProcW( m_ChainedWindowProc, hWnd, uMsg, wParam, lParam );

	if ( eng->GetQuitting() != IEngine::QUIT_NOTQUITTING )
	{
		return DefWindowProcW( hWnd, uMsg, wParam, lParam );
	}

	InputEvent_t event = {};
	event.m_nTick = g_pInputSystem->GetPollTick();
	if ( g_pVCR->GetMode() == VCR_Record && ( ( uMsg >= WM_KEYFIRST && uMsg <= WM_KEYLAST ) ||
		 ( uMsg >= WM_MOUSEFIRST && uMsg <= MS_WM_XBUTTONDBLCLK ) ||
		 uMsg == WM_SETFOCUS || uMsg == WM_SETCURSOR ) )
	{
		event.m_nType = IE_RecordGameMessage;
		event.m_nData = uMsg;
		event.m_nData2 = wParam;
		event.m_nData3 = lParam;
		g_pInputSystem->PostUserEvent( event );
	}

	if ( bEditorWindow )
		return 0;

	switch ( uMsg )
	{
		case WM_WINDOWPOSCHANGING:
			if ( GetWindowLong( hWnd, GWL_EXSTYLE ) & WS_EX_NOACTIVATE )
			{
				WINDOWPOS *pos = reinterpret_cast<WINDOWPOS *>( lParam );
				pos->flags |= SWP_NOACTIVATE | SWP_NOZORDER;
				pos->flags &= ~SWP_SHOWWINDOW;
			}
			break;

		case WM_ACTIVATEAPP:
			{
				bool bActivated = ( wParam == 1 );
				event.m_nType = IE_AppActivated;
				event.m_nData = bActivated;
				g_pInputSystem->PostUserEvent( event );
			}
			break;

		case WM_SYSCOMMAND:

	        if (wParam == SC_SCREENSAVE ) 
			{
			    return lRet;
			}
        
			if ( wParam == SC_KEYMENU )
			{
				return lRet;
			}


#ifndef SWDS
			if ( g_pVCR->GetMode() == VCR_Disabled )
			{
				S_BlockSound();
				S_ClearBuffer();
			}
#endif

			lRet = DefWindowProcW (hWnd, uMsg, wParam, lParam);

#ifndef SWDS
			if ( g_pVCR->GetMode() == VCR_Disabled )
			{
				S_UnblockSound();
			}
#endif
			break;

		case WM_CLOSE:
			// Handle close messages
			event.m_nType = IE_Close;
			g_pInputSystem->PostUserEvent( event );
			return 0;

		case WM_MOVE:
			event.m_nType = IE_WindowMove;
			event.m_nData = (short)LOWORD(lParam);
			event.m_nData2 = (short)HIWORD(lParam);
			g_pInputSystem->PostUserEvent( event );
			break;

		case WM_SIZE:
			if ( wParam != SIZE_MINIMIZED )
			{
				GetClientRect( hWnd, &m_LastRestoredClientRect );
			}
			else if ( m_LastRestoredClientRect.right > 0 && m_LastRestoredClientRect.bottom > 0 )
			{
				// Match SE2007: retain the restored client size while minimized.
				RECT windowRect;
				::GetWindowRect( hWnd, &windowRect );
				windowRect.right = windowRect.left + m_LastRestoredClientRect.right;
				windowRect.bottom = windowRect.top + m_LastRestoredClientRect.bottom;
				AdjustWindowRect( &windowRect, GetWindowLong( hWnd, GWL_STYLE ), FALSE );
				MoveWindow( hWnd, windowRect.left, windowRect.top,
					windowRect.right - windowRect.left, windowRect.bottom - windowRect.top, FALSE );
			}
			break;
			
		case WM_SYSCHAR:
			// keep Alt-Space from happening
			break;

		case WM_PAINT:
			hdc = BeginPaint(hWnd, &ps);
			EndPaint(hWnd, &ps);
			break;

		default:
            /* pass all unhandled messages to DefWindowProc */
            lRet = DefWindowProcW (hWnd, uMsg, wParam, lParam);
	        break;
    }

    /* return 0 if handled message, 1 if not */
    return lRet;

}

static LRESULT CALLBACK HLEngineWindowProc (
    HWND    hWnd,
    UINT    uMsg,
    WPARAM  wParam,
    LPARAM  lParam)
{
	return g_Game.WindowProc( hWnd, uMsg, wParam, lParam );
}

#define DEFAULT_EXE_ICON		101

bool IsBackgroundTestRequested()
{
	return CommandLine()->FindParm( "-backgroundtest" ) &&
		CommandLine()->ParmValue( "-TestScript" ) && CommandLine()->FindParm( "-nomouse" ) &&
		CommandLine()->FindParm( "-novid" );
}

void CGame::GetDesktopInfo( int &width, int &height, int &refreshrate )
{
	HDC dc = ::GetDC( NULL );
	width = ::GetDeviceCaps(dc, HORZRES);
	height = ::GetDeviceCaps(dc, VERTRES);
	refreshrate = ::GetDeviceCaps(dc, VREFRESH);
	::ReleaseDC( NULL, dc );
}

bool CGame::CreateGameWindow( void )
{
#ifndef SWDS
	WNDCLASSW		wc;
	
	memset( &wc, 0, sizeof( wc ) );

    wc.style         = CS_OWNDC | CS_DBLCLKS;
    wc.lpfnWndProc   = DefWindowProcW;
    wc.hInstance     = m_hInstance;
    wc.lpszClassName = CLASSNAME;

	// find the icon file in the filesystem
	char localPath[ MAX_PATH ];
	if ( g_pFileSystem->GetLocalPath( "resource/game.ico", localPath ) )
	{
		g_pFileSystem->GetLocalCopy( localPath );
		wc.hIcon = (HICON)::LoadImage(NULL, localPath, IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
	}
	else
	{
		wc.hIcon = (HICON)LoadIcon( GetModuleHandle( 0 ), MAKEINTRESOURCE( DEFAULT_EXE_ICON ) );
	}

	// Oops, we didn't clean up the class registration from last cycle which
	//  might mean that the wndproc pointer is bogus
	UnregisterClassW( CLASSNAME, m_hInstance );

	// Register it again
    RegisterClassW( &wc );

	DWORD			style;
	// Note, it's hidden
	style = WS_POPUP | WS_CLIPSIBLINGS;
	
	if ( videomode->IsWindowedMode() )
	{
		// Give it a frame
		style |= WS_OVERLAPPEDWINDOW;
		style &= ~WS_THICKFRAME;
	}

	// Never a max box
	style &= ~WS_MAXIMIZEBOX;

	int w, h;

	// Create a full screen size window by default, it'll get resized later anyway
	w = GetSystemMetrics( SM_CXSCREEN );
	h = GetSystemMetrics( SM_CYSCREEN );

	// SE2007 takes the title from the current mod's gameinfo and creates a
	// Unicode window. Older mods without gameinfo retain the familiar fallback.
	char windowName[256] = "Half-Life 2";
	KeyValues *modInfo = new KeyValues( "GameInfo" );
	if ( modInfo->LoadFromFile( g_pFileSystem, "gameinfo.txt", "MOD" ) )
	{
		const char *name = modInfo->GetString( "game", "" );
		if ( name && *name )
		{
			strncpy( windowName, name, sizeof(windowName) - 1 );
			windowName[sizeof(windowName) - 1] = 0;
		}
	}
	modInfo->deleteThis();
	wchar_t title[512] = L"Half-Life 2";
	if ( !MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, windowName, -1, title, ARRAYSIZE(title) ) )
		MultiByteToWideChar( CP_ACP, 0, windowName, -1, title, ARRAYSIZE(title) );

	// Preserve the engine's floating point state across window creation.
	unsigned int fpControl = 0;
	_controlfp_s( &fpControl, 0, 0 );
	// Keep scripted rendering off the desktop without affecting interactive launches.
	const bool backgroundTest = g_bTextMode || ( videomode->IsWindowedMode() && IsBackgroundTestRequested() );
	// A hidden render target must also refuse keyboard focus during level loads.
	if ( backgroundTest )
	{
		style &= ~WS_VISIBLE;
		style |= WS_DISABLED;
	}
	HWND hwnd = CreateWindowExW( backgroundTest ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : 0, CLASSNAME, title, style,
		0, 0, w, h, NULL, NULL, m_hInstance, NULL );
	unsigned int ignored = 0;
	_controlfp_s( &ignored, fpControl, _MCW_DN | _MCW_EM | _MCW_IC | _MCW_RC | _MCW_PC );

	if ( !hwnd )
		return false;

	SetMainWindow( hwnd );
	g_pInputSystem->EnableMessagePump( false );
	if ( !InEditMode() && !AttachToWindow() )
		return false;

	if ( !backgroundTest && !InEditMode() )
		::SetForegroundWindow( hwnd );

#endif
	return true;
}

static bool ProcessVideoMessages( HWND gameWindow )
{
	MSG message;
	while ( PeekMessageW( &message, nullptr, 0, 0, PM_REMOVE ) )
	{
		if ( message.message == WM_QUIT ||
			 ( message.hwnd == gameWindow &&
			   ( message.message == WM_CLOSE ||
				 ( message.message == WM_SYSCOMMAND && ( message.wParam & 0xfff0 ) == SC_CLOSE ) ) ) )
		{
			eng->SetQuitting( IEngine::QUIT_TODESKTOP );
			return false;
		}

		if ( ( message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN ) &&
			 ( message.wParam == VK_ESCAPE || message.wParam == VK_SPACE || message.wParam == VK_RETURN ) )
			return false;

		TranslateMessage( &message );
		DispatchMessageW( &message );
	}
	return IsWindow( gameWindow ) != FALSE;
}

static bool PlayAVIAndWait( HWND gameWindow, const char *path )
{
	const DWORD style = WS_CHILD | MCIWNDF_NOPLAYBAR | MCIWNDF_NOMENU |
						MCIWNDF_NOAUTOSIZEWINDOW | MCIWNDF_NOERRORDLG;
	HWND video = MCIWndCreateA( gameWindow, GetModuleHandle( nullptr ), style, nullptr );
	if ( !video )
	{
		Warning( "Unable to create the startup video window.\n" );
		return false;
	}

	// The AVIVideo MCI driver limits file names to 127 characters.
	char shortPath[MAX_PATH];
	if ( strlen( path ) > 127 )
	{
		DWORD length = GetShortPathNameA( path, shortPath, sizeof( shortPath ) );
		if ( length && length < sizeof( shortPath ) )
			path = shortPath;
	}

	LONG error = MCIWndOpen( video, path, 0 );
	if ( error )
	{
		Warning( "Unable to open startup video '%s' (MCI error %ld).\n", path, error );
		MCIWndDestroy( video );
		return true;
	}

	RECT client = {};
	RECT source = {};
	GetClientRect( gameWindow, &client );
	MCIWndGetSource( video, &source );
	const int sourceWidth = source.right - source.left;
	const int sourceHeight = source.bottom - source.top;
	if ( client.right <= 0 || client.bottom <= 0 || sourceWidth <= 0 || sourceHeight <= 0 )
	{
		MCIWndDestroy( video );
		return true;
	}

	int width = client.right;
	int height = MulDiv( width, sourceHeight, sourceWidth );
	if ( height > client.bottom )
	{
		height = client.bottom;
		width = MulDiv( height, sourceWidth, sourceHeight );
	}

	if ( !IsBackgroundTestRequested() )
		ShowWindow( gameWindow, SW_SHOW );
	if ( HDC dc = GetDC( gameWindow ) )
	{
		FillRect( dc, &client, static_cast<HBRUSH>( GetStockObject( BLACK_BRUSH ) ) );
		ReleaseDC( gameWindow, dc );
	}
	SetWindowPos( video, HWND_TOP, (client.right - width) / 2, (client.bottom - height) / 2,
				  width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW );

	bool result = true;
	error = MCIWndPlay( video );
	if ( error )
		Warning( "Unable to play startup video '%s' (MCI error %ld).\n", path, error );
	else
		while ( IsWindow( video ) && MCIWndGetMode( video, nullptr, 0 ) == MCI_MODE_PLAY )
		{
			if ( !ProcessVideoMessages( gameWindow ) )
			{
				result = false;
				break;
			}
			MsgWaitForMultipleObjectsEx( 0, nullptr, 25, QS_ALLINPUT, MWMO_INPUTAVAILABLE );
		}

	if ( IsWindow( video ) )
		MCIWndDestroy( video );
	return result;
}

void CGame::PlayStartupVideos( void )
{
	if ( g_bTextMode )
		return;

	// Wait for the mode to change and stabilized
	// FIXME: There's really no way to know when this is completed, so we have to guess a time that will mostly be correct
	if ( videomode->IsWindowedMode() == false )
	{
		Sleep( 1000 );
	}

	bool bEndGame = CommandLine()->CheckParm("-endgamevid");
	bool bRecap = CommandLine()->CheckParm("-recapvid");	// FIXME: This is a temp addition until the movie playback is centralized -- jdw

	if (!bEndGame && !bRecap && (CommandLine()->CheckParm("-dev") || CommandLine()->CheckParm("-novid") || CommandLine()->CheckParm("-allowdebug")))
		return;

	const char *pszFile = "media/StartupVids.txt";
	if ( bEndGame )
	{
		// Don't go back into the map that triggered this.
		CommandLine()->RemoveParm( "+map" );
		CommandLine()->RemoveParm( "+load" );

		pszFile = "media/EndGameVids.txt";
	}
	else if ( bRecap )
	{
		pszFile = "media/RecapVids.txt";
	}

	int vidFileLength;

	// have to use the malloc memory allocation option in COM_LoadFile since the memory system isn't set up at this point.
	char *buffer = (char *)COM_LoadFile(pszFile, 5, &vidFileLength);

	if ( !buffer )
	{
		return;
	}

	// hide cursor while playing videos
	::ShowCursor(FALSE);

	char *start = buffer;
	if ( vidFileLength >= 3 && !memcmp( start, "\xEF\xBB\xBF", 3 ) )
		start += 3;

	while (1)
	{
		start = COM_Parse(start);
		if (Q_strlen(com_token) <= 0)
		{
			break;
		}

		// get the path to the video file and play it.
		char localPath[MAX_PATH];
		if ( !g_pFileSystem->GetLocalPath( com_token, localPath, sizeof( localPath ) ) )
		{
			Warning( "Startup video '%s' is unavailable.\n", com_token );
			continue;
		}
		if ( !PlayVideoAndWait( localPath ) )
			break;
	}

	// show cursor again
	::ShowCursor(TRUE);

	// call free on the buffer since the buffer was malloc'd in COM_LoadFile
	free( buffer );
}

bool CGame::PlayVideoAndWait( const char *filename )
{
	const char *extension = V_GetFileExtension( filename );
	if ( !extension )
		return true;

	COM_TimestampedLog( "CGame::PlayVideoAndWait %s", filename );
	if ( !Q_stricmp( extension, "avi" ) )
		return PlayAVIAndWait( m_hWindow, filename );
	if ( Q_stricmp( extension, "bik" ) )
		return true;

	// Black out the back of the screen once at the beginning of each video (since we're not scaling to fit)
	HDC dc = ::GetDC( m_hWindow );

	RECT rect;
	rect.top = 0;
	rect.bottom = m_height;
	rect.left = 0;
	rect.right = m_width;

	HBRUSH hBlackBrush = (HBRUSH) ::GetStockObject( BLACK_BRUSH );
	::SetViewportOrgEx( dc, 0, 0, NULL );
	::FillRect( dc, &rect, hBlackBrush );
	::ReleaseDC( (HWND) GetMainWindow(), dc );

	// Supplying a NULL context will cause Bink to allocate its own
	if ( !CommandLine()->CheckParm( "-nosound" ) )
		BinkSoundUseDirectSound( NULL );

	// Open the bink file with audio
	HBINK hBINK = BinkOpen( filename, BINKSNDTRACK );
	if ( !hBINK )
	{
		Warning( "Unable to open startup video '%s': %s\n", filename, BinkGetError() );
		return true;
	}

	// Create a buffer to decompress to
	// NOTE: The DIB version is the only one we can call on without DirectDraw
	HBINKBUFFER hBINKBuffer = BinkBufferOpen( GetMainWindow(), hBINK->Width, hBINK->Height, BINKBUFFERDIBSECTION | BINKBUFFERSTRETCHXINT | BINKBUFFERSTRETCHYINT | BINKBUFFERSHRINKXINT | BINKBUFFERSHRINKYINT );
	if ( hBINKBuffer == 0 )
	{
		BinkClose( hBINK );
		return true;
	}

	// Integral scaling is much faster, so always scale the video as such
	int	nNewWidth = (int) hBINK->Width;
	int nNewHeight = (int) hBINK->Height;

	// Find if we need to scale up or down
	if ( (int) hBINK->Width < m_width && (int) hBINK->Height < m_height )
	{
		// Scaling up by powers of two
		int nScale = 0;
		while ( ( (int) hBINK->Width << (nScale+1) ) <= m_width && ( (int) hBINK->Height << (nScale+1) ) <= m_height )
			nScale++;

		nNewWidth = (int) hBINK->Width << nScale;
		nNewHeight = (int) hBINK->Height << nScale;
	}
	else if ( (int) hBINK->Width > m_width && (int) hBINK->Height > m_height )
	{
		// Scaling down by powers of two
		int nScale = 1;
		while ( ( (int) hBINK->Width >> nScale ) > m_width && ( (int) hBINK->Height >> nScale ) > m_height )
			nScale++;

		nNewWidth = (int) hBINK->Width >> nScale;
		nNewHeight = (int) hBINK->Height >> nScale;
	}

	// Scale if we need to
	BinkBufferSetScale( hBINKBuffer, nNewWidth, nNewHeight );
	int nXPos = ( m_width - nNewWidth ) / 2;
	int nYPos = ( m_height - nNewHeight ) / 2;

	// Offset to the middle of the screen
	BinkBufferSetOffset( hBINKBuffer, nXPos, nYPos );

	bool bContinue = true;
	while ( ( bContinue = ProcessVideoMessages( m_hWindow ) ) )
	{

		// Decompress this frame
		BinkDoFrame( hBINK );

		// Lock the buffer for writing
		if ( BinkBufferLock( hBINKBuffer ) )
		{
			// Copy the decompressed frame into the BinkBuffer
			BinkCopyToBuffer( hBINK,
				hBINKBuffer->Buffer,
				hBINKBuffer->BufferPitch,
				hBINKBuffer->Height,
				0, 0,
				hBINKBuffer->SurfaceType );

			// Unlock the buffer
			BinkBufferUnlock( hBINKBuffer );
		}

		// Blit the pixels to the screen
		BinkBufferBlit( hBINKBuffer, hBINK->FrameRects, BinkGetRects( hBINK, hBINKBuffer->SurfaceType ) );

		// Wait until the next frame is ready
		while ( BinkWait( hBINK ) )
		{
			// FIXME: Bink recommends a higher precision than this
			Sleep( 1 );
		}

		// Check for video being complete
		if ( hBINK->FrameNum == hBINK->Frames )
			break;

		// Move on
		BinkNextFrame( hBINK );
	}

	BinkBufferClose( hBINKBuffer );
	BinkClose( hBINK );
	return bContinue;
}

CGame::CGame( void )
{
	m_hWindow = 0;
	m_hGameWindow = NULL;
	m_ChainedWindowProc = NULL;
	SetRectEmpty( &m_LastRestoredClientRect );
	m_x = m_y = 0;
	m_width = m_height = 0;
	m_bActiveApp = true;
	m_bMultiplayer = false;
	m_hInstance = 0;
}

CGame::~CGame( void )
{
}

bool CGame::Init( void *pvInstance )
{
	m_hInstance = (HINSTANCE)pvInstance;

#ifndef SWDS
	thread->Init();
#endif
	// Create engine window, etc.
	return true;
}

bool CGame::Shutdown( void )
{
#ifndef SWDS
	thread->Shutdown();
#endif

	DetachFromWindow();
	SetGameWindow( NULL );

	if ( m_hWindow )
	{
		DestroyWindow( m_hWindow );
		m_hWindow = (HWND)0;
	}

	UnregisterClassW( CLASSNAME, m_hInstance );
	m_hInstance = 0;
	return true;
}

//-----------------------------------------------------------------------------
// Hammer owns the editor window. Keep the beta's device window for shutdown.
//-----------------------------------------------------------------------------
void CGame::SetGameWindow( void *hWnd )
{
	if ( hWnd )
	{
		if ( !m_hGameWindow )
			m_hGameWindow = m_hWindow;
		SetMainWindow( (HWND)hWnd );
	}
	else if ( m_hGameWindow )
	{
		SetMainWindow( m_hGameWindow );
		m_hGameWindow = NULL;
	}
}

bool CGame::AttachToWindow()
{
	if ( !m_hWindow )
		return false;

	m_ChainedWindowProc = (WNDPROC)SetWindowLongPtrW( m_hWindow, GWLP_WNDPROC, (LONG_PTR)HLEngineWindowProc );
	if ( !m_ChainedWindowProc )
		return false;

	g_pInputSystem->AttachToWindow( m_hWindow );
	g_pInputSystem->EnableInput( true );
	g_pMatSystemSurface->AttachToWindow( m_hWindow, true );
	g_pMatSystemSurface->EnableWindowsMessages( true );
	return true;
}

void CGame::DetachFromWindow()
{
	if ( !m_hWindow || !m_ChainedWindowProc )
		return;

	g_pMatSystemSurface->EnableWindowsMessages( false );
	g_pMatSystemSurface->AttachToWindow( NULL );
	g_pInputSystem->EnableInput( false );
	g_pInputSystem->DetachFromWindow();

	Assert( (WNDPROC)GetWindowLongPtrW( m_hWindow, GWLP_WNDPROC ) == HLEngineWindowProc );
	SetWindowLongPtrW( m_hWindow, GWLP_WNDPROC, (LONG_PTR)m_ChainedWindowProc );
	m_ChainedWindowProc = NULL;
}

bool CGame::InputAttachToGameWindow()
{
	if ( !m_hGameWindow || m_ChainedWindowProc )
		return true;

	if ( !AttachToWindow() )
		return false;

	AppActivate( true );
	SetCapture( m_hWindow );
	return true;
}

void CGame::InputDetachFromGameWindow()
{
	if ( !m_hGameWindow || !m_ChainedWindowProc )
		return;

	if ( GetCapture() == m_hWindow )
		ReleaseCapture();
	AppActivate( false );
	DetachFromWindow();
}

HWND CGame::GetMainWindow( void )
{
	return m_hWindow;
}

HWND *CGame::GetMainWindowAddress( void )
{
	return &m_hWindow;
}

void CGame::SetMainWindow( HWND window )
{
	m_hWindow = window;
}

void CGame::SetWindowXY( int x, int y )
{
	m_x = x;
	m_y = y;
}

void CGame::SetWindowSize( int w, int h )
{
	m_width = w;
	m_height = h;
}

void CGame::GetWindowRect( int *x, int *y, int *w, int *h )
{
	if ( x )
	{
		*x = m_x;
	}
	if ( y )
	{
		*y = m_y;
	}
	if ( w )
	{
		*w = m_width;
	}
	if ( h )
	{
		*h = m_height;
	}
}

bool CGame::IsActiveApp( void )
{
	return m_bActiveApp;
}

void CGame::SetActiveApp( bool active )
{
	m_bActiveApp = active;
}

bool CGame::IsMultiplayer( void )
{
	return m_bMultiplayer;
}
