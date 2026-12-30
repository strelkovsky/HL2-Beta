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
#include "gl_matsysiface.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialsystem.h"
#include "tier1/strtools.h"
#include "materialsystem/materialsystem_config.h"
#include "vmodes.h"
#include "modes.h"
#include "ivideomode.h"
#include "igame.h"
#include "iengine.h"
#include "engine_launcher_api.h"
#include "dll_state.h"
#include "iregistry.h"
#include "common.h"
#include "sys_dll.h"
#include "filesystem_engine.h"
#include "vstdlib/icommandline.h"


// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


void CL_GetBackgroundLevelName( char *pszBackgroundName, int bufSize, bool bMapName );
void VID_UpdateWindowVars(void *prc, int x, int y);

extern viddef_t	vid;  		// global video state

//-----------------------------------------------------------------------------
// Purpose: Functionality shared by all video modes
//-----------------------------------------------------------------------------
class CVideoMode_Common : public IVideoMode
{
public:
						CVideoMode_Common( void );
	virtual 			~CVideoMode_Common( void );

public:
	virtual bool		Init( );
	virtual void		Shutdown( void );
	virtual bool		CreateGameWindow( int nWidth, int nHeight, bool bWindowed );

	virtual vmode_t		*AddMode( void );
	virtual vmode_t		*GetMode( int num );
	virtual int			GetModeCount( void );

	virtual bool		IsWindowedMode( void ) const;

	virtual bool		GetInitialized( void ) const;
	virtual void		SetInitialized( bool init );

	virtual void		UpdateWindowPosition( void );

	virtual void		FlipScreen();

	virtual void		RestoreVideo( void );
	virtual void		ReleaseVideo( void );

private:
	void				CenterEngineWindow(HWND hWndCenter, int width, int height);
	void				DrawStartupVideo();
	void				ComputeStartupGraphicName( char *pBuf, int nBufLen );
	void				SetupStartupGraphic();
	void				DrawStartupGraphic();

	bool				m_bPlayedStartupVideo;
	ITexture			*m_pBackgroundTexture;
	ITexture			*m_pLoadingTexture;

	virtual void		ReleaseFullScreen( void );
	virtual void		ChangeDisplaySettingsToFullscreen( int nWidth, int nHeight, int nBPP );

protected:
	vmode_t				*GetCurrentMode( void );
	int					GetModeWidth() { return GetCurrentMode()->width; }
	int					GetModeHeight() { return GetCurrentMode()->height; }
	int					GetModeBPP() { return GetCurrentMode()->bpp; }
	vmode_t&			DefaultVideoMode();
	vmode_t&			RequestedWindowVideoMode();
	int					FindVideoMode( int nDesiredWidth, int nDesiredHeight, bool bWindowed );
	int					GetRefreshRateForMode( const vmode_t *pMode );
	void				ResetCurrentModeForNewResolution( int nWidth, int nHeight, bool bWindowed );
	void				AdjustWindow( int nWidth, int nHeight, int nBPP, bool bWindowed );

	enum
	{
		MAX_MODE_LIST = 512
	};

	enum
	{
		VIDEO_MODE_DEFAULT = -1,
		VIDEO_MODE_REQUESTED_WINDOW_SIZE = -2,
		CUSTOM_VIDEO_MODES = 2
	};

	// Master mode list
	int					m_nNumModes;
	vmode_t				m_rgModeList[MAX_MODE_LIST];
	vmode_t				m_nCustomModeList[CUSTOM_VIDEO_MODES];
	bool				m_bInitialized;
	int					m_nGameMode;
	bool				m_bWindowed;
	bool				m_bSetModeOnce;
};

inline vmode_t& CVideoMode_Common::DefaultVideoMode()
{
	return m_nCustomModeList[ - VIDEO_MODE_DEFAULT - 1 ];
}

inline vmode_t& CVideoMode_Common::RequestedWindowVideoMode()
{
	return m_nCustomModeList[ - VIDEO_MODE_REQUESTED_WINDOW_SIZE - 1 ];
}


//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
CVideoMode_Common::CVideoMode_Common( void )
{
	m_nNumModes    = 0;
	m_bInitialized = false;
	m_bPlayedStartupVideo = false;
	m_pBackgroundTexture = NULL;
	m_pLoadingTexture = NULL;

	DefaultVideoMode().width  = 640;
	DefaultVideoMode().height = 480;
	DefaultVideoMode().bpp    = 32;
	DefaultVideoMode().refreshRate = 0;

	RequestedWindowVideoMode().width  = -1;
	RequestedWindowVideoMode().height = -1;
	RequestedWindowVideoMode().bpp    = 32;
	RequestedWindowVideoMode().refreshRate = 0;
	m_bWindowed = false;
	m_nGameMode = VIDEO_MODE_DEFAULT;
}

CVideoMode_Common::~CVideoMode_Common( void )
{
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CVideoMode_Common::GetInitialized( void ) const
{
	return m_bInitialized;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : init - 
//-----------------------------------------------------------------------------
void CVideoMode_Common::SetInitialized( bool init )
{
	m_bInitialized = init;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CVideoMode_Common::IsWindowedMode( void ) const
{
	return m_bWindowed;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : vmode_t
//-----------------------------------------------------------------------------
vmode_t *CVideoMode_Common::AddMode( void )
{
	if ( m_nNumModes >= MAX_MODE_LIST )
	{
		return NULL;
	}

	return &m_rgModeList[ m_nNumModes++ ];
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : num - 
//-----------------------------------------------------------------------------
vmode_t	*CVideoMode_Common::GetMode( int num )
{
	if ( num < 0 && num >= -CUSTOM_VIDEO_MODES )
		return &m_nCustomModeList[-num - 1];

	if ( num < 0 || num >= m_nNumModes )
		return &DefaultVideoMode();

	return &m_rgModeList[num];
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : int
//-----------------------------------------------------------------------------
int CVideoMode_Common::GetModeCount( void )
{
	return m_nNumModes;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : modenum - 
// Output : vmode_t
//-----------------------------------------------------------------------------
vmode_t *CVideoMode_Common::GetCurrentMode( void )
{
	return GetMode( m_nGameMode );
}

//-----------------------------------------------------------------------------
// Purpose: Compares video modes so we can sort the list
// Input  : *arg1 - 
//			*arg2 - 
// Output : static int
//-----------------------------------------------------------------------------
static int VideoModeCompare( const void *arg1, const void *arg2 )
{
	vmode_t *m1, *m2;

	m1 = (vmode_t *)arg1;
	m2 = (vmode_t *)arg2;

	if ( m1->width < m2->width )
	{
		return -1;
	}

	if ( m1->width == m2->width )
	{
		if ( m1->height < m2->height )
		{
			return -1;
		}

		if ( m1->height > m2->height )
		{
			return 1;
		}

		return 0;
	}

	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CVideoMode_Common::Init( )
{
	return true;
}


//-----------------------------------------------------------------------------
// Finds the video mode in the list of video modes
//-----------------------------------------------------------------------------
int CVideoMode_Common::FindVideoMode( int nDesiredWidth, int nDesiredHeight, bool bWindowed )
{
	// Check the default window size..
	if ( ( nDesiredWidth == DefaultVideoMode().width) && (nDesiredHeight == DefaultVideoMode().height) )
		return VIDEO_MODE_DEFAULT;

	// Check the requested window size, but only if we're running windowed
	if ( bWindowed )
	{
		if ( ( nDesiredWidth == RequestedWindowVideoMode().width) && (nDesiredHeight == RequestedWindowVideoMode().height) )
			return VIDEO_MODE_REQUESTED_WINDOW_SIZE;
	}

	int i;
	int iOK = VIDEO_MODE_DEFAULT;
	for ( i = 0; i < m_nNumModes; i++)
	{
		// Match width first
		if ( m_rgModeList[i].width != nDesiredWidth )
			continue;

		iOK = i;

		if ( m_rgModeList[i].height != nDesiredHeight )
			continue;

		// Found a decent match
		break;
	}

	// No match, use mode 0
	if ( i >= m_nNumModes )
	{
		if ( iOK != VIDEO_MODE_DEFAULT )
		{
			i = iOK;
		}
		else
		{
			i = 0;
		}
	}

	return i;
}


//-----------------------------------------------------------------------------
// Choose the actual video mode based on the available modes
//-----------------------------------------------------------------------------
void CVideoMode_Common::ResetCurrentModeForNewResolution( int nWidth, int nHeight, bool bWindowed )
{
	// Fill in vid structure for the mode
	m_nGameMode = FindVideoMode( nWidth, nHeight, bWindowed );
	vmode_t *pMode = GetMode( m_nGameMode );
	m_bWindowed = bWindowed;
	vid.bits = pMode->bpp;
	vid.width = pMode->width;
	vid.height = pMode->height;
}


//-----------------------------------------------------------------------------
// Creates the game window, plays the startup movie
//-----------------------------------------------------------------------------
bool CVideoMode_Common::CreateGameWindow( int nWidth, int nHeight, bool bWindowed )
{
	COM_TimestampedLog( "CVideoMode_Common::Init  CreateGameWindow" );

	// This allows you to have a window of any size.
	// Requires you to set both width and height for the window and
	// that you start in windowed mode
	if ( bWindowed && nWidth > 0 && nHeight > 0 )
	{
		// FIXME: There's some ordering issues related to the config record
		// and reading the command-line. Would be nice for just one place where this is done.
		RequestedWindowVideoMode().width = nWidth;
		RequestedWindowVideoMode().height = nHeight;
	}

	// Beta also needs a device window when Hammer owns the view.
	ResetCurrentModeForNewResolution( nWidth, nHeight, bWindowed );
	registry->WriteInt( "ScreenBPP", GetModeBPP() );
	if ( !game->CreateGameWindow() )
		return false;

	AdjustWindow( GetModeWidth(), GetModeHeight(), GetModeBPP(), IsWindowedMode() );
	DrawStartupVideo();
	if ( eng->GetQuitting() != IEngine::QUIT_NOTQUITTING )
		return false;

	if ( !SetMode( GetModeWidth(), GetModeHeight(), IsWindowedMode() ) )
		return false;

	DrawStartupGraphic();
	return true;
}

void CVideoMode_Common::ComputeStartupGraphicName( char *pBuf, int nBufLen )
{
	char szBackgroundName[_MAX_PATH];
	CL_GetBackgroundLevelName( szBackgroundName, sizeof(szBackgroundName), false );

	float aspectRatio = (float)GetModeWidth() / GetModeHeight();
	if ( aspectRatio >= 1.6f )
	{
		// use the widescreen version
		Q_snprintf( pBuf, nBufLen, "materials/console/%s_widescreen.vtf", szBackgroundName );
	}
	else
	{
		Q_snprintf( pBuf, nBufLen, "materials/console/%s.vtf", szBackgroundName );
	}

	if ( !g_pFileSystem->FileExists( pBuf, "GAME" ) )
	{
		Q_strncpy( pBuf, ( aspectRatio >= 1.6f ) ? "materials/console/background01_widescreen.vtf" : "materials/console/background01.vtf", nBufLen );
	}
}

void CVideoMode_Common::SetupStartupGraphic()
{
	char pStartupGraphicName[MAX_PATH];
	ComputeStartupGraphicName( pStartupGraphicName, sizeof( pStartupGraphicName ) );
	COM_TimestampedLog( "CVideoMode_Common::Init SetupStartupGraphic %s", pStartupGraphicName );

	V_StripExtension( pStartupGraphicName, pStartupGraphicName, sizeof( pStartupGraphicName ) );
	bool bFound;
	m_pBackgroundTexture = materialSystemInterface->FindTexture( pStartupGraphicName + 10, &bFound, false );
	if ( !bFound )
		m_pBackgroundTexture = NULL;

	m_pLoadingTexture = materialSystemInterface->FindTexture( "console/startup_loading", &bFound, false );
	if ( !bFound )
		m_pLoadingTexture = NULL;
}

void CVideoMode_Common::DrawStartupVideo()
{

	// render an avi, if we have one
	if ( !m_bPlayedStartupVideo && !InEditMode() )
	{
		game->PlayStartupVideos();
		m_bPlayedStartupVideo = true;
	}
}

void CVideoMode_Common::DrawStartupGraphic()
{
	if ( g_bTextMode || InEditMode() || CommandLine()->FindParm( "-noshaderapi" ) )
		return;

	SetupStartupGraphic();
	if ( !m_pBackgroundTexture || !m_pLoadingTexture )
		return;

	IMaterial *pMaterial = materialSystemInterface->CreateMaterial();
	pMaterial->SetShader( "UnlitGeneric" );
	pMaterial->FindVar( "$basetexture", NULL, false )->SetTextureValue( m_pBackgroundTexture );
	pMaterial->SetMaterialVarFlag( MATERIAL_VAR_IGNOREZ, true );
	pMaterial->SetMaterialVarFlag( MATERIAL_VAR_NOFOG, true );
	pMaterial->SetMaterialVarFlag( MATERIAL_VAR_NOCULL, true );
	pMaterial->Refresh();

	IMaterial *pLoadingMaterial = materialSystemInterface->CreateMaterial();
	pLoadingMaterial->SetShader( "UnlitGeneric" );
	pLoadingMaterial->FindVar( "$basetexture", NULL, false )->SetTextureValue( m_pLoadingTexture );
	pLoadingMaterial->SetMaterialVarFlag( MATERIAL_VAR_TRANSLUCENT, true );
	pLoadingMaterial->SetMaterialVarFlag( MATERIAL_VAR_IGNOREZ, true );
	pLoadingMaterial->SetMaterialVarFlag( MATERIAL_VAR_NOFOG, true );
	pLoadingMaterial->SetMaterialVarFlag( MATERIAL_VAR_NOCULL, true );
	pLoadingMaterial->Refresh();

	int w = GetModeWidth();
	int h = GetModeHeight();
	IMaterialSystem *pRenderContext = materialSystemInterface;
	pRenderContext->BeginFrame();
	pRenderContext->Viewport( 0, 0, w, h );
	pRenderContext->DepthRange( 0, 1 );
	pRenderContext->ClearColor3ub( 0, 0, 0 );
	pRenderContext->ClearBuffers( true, true );

	pRenderContext->MatrixMode( MATERIAL_PROJECTION );
	pRenderContext->LoadIdentity();
	pRenderContext->MatrixMode( MATERIAL_VIEW );
	pRenderContext->LoadIdentity();
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->LoadIdentity();
	pRenderContext->DrawScreenSpaceQuad( pMaterial );
	int lw = m_pLoadingTexture->GetMappingWidth();
	int lh = m_pLoadingTexture->GetMappingHeight();
	pRenderContext->Viewport( w-lw, h-lh, lw, lh );
	pRenderContext->DrawScreenSpaceQuad( pLoadingMaterial );
	pRenderContext->Viewport( 0, 0, w, h );
	pRenderContext->EndFrame();
	pRenderContext->SwapBuffers();

	pMaterial->DecrementReferenceCount();
	pLoadingMaterial->DecrementReferenceCount();
	m_pBackgroundTexture = NULL;
	m_pLoadingTexture = NULL;
}

void CVideoMode_Common::UpdateWindowPosition( void )
{
	RECT	window_rect;
	int		x, y, w, h;

	// Get the window from the game ( right place for it? )
	game->GetWindowRect( &x, &y, &w, &h );

	window_rect.left = x;
	window_rect.right = x + w;
	window_rect.top = y;
	window_rect.bottom = y + h;

	int cx =  x + w / 2;
	int cy =  y + h / 2;

	// Tell the engine
	VID_UpdateWindowVars( &window_rect, cx, cy );
}

void CVideoMode_Common::ChangeDisplaySettingsToFullscreen( int nWidth, int nHeight, int nBPP )
{
}

void CVideoMode_Common::ReleaseFullScreen( void )
{
}

//-----------------------------------------------------------------------------
// Purpose: Returns the optimal refresh rate for the specified mode
//-----------------------------------------------------------------------------
int CVideoMode_Common::GetRefreshRateForMode( const vmode_t *pMode )
{
	int nRefreshRate = pMode->refreshRate;

	// FIXME: We should only read this once, at the beginning
	// override the refresh rate from the command-line maybe
	nRefreshRate = CommandLine()->ParmValue( "-freq", nRefreshRate );
	nRefreshRate = CommandLine()->ParmValue( "-refresh", nRefreshRate );
	nRefreshRate = CommandLine()->ParmValue( "-refreshrate", nRefreshRate );

	return nRefreshRate;
}

void CVideoMode_Common::AdjustWindow( int nWidth, int nHeight, int nBPP, bool bWindowed )
{
	if ( g_bTextMode )
		return;

	// Use Change Display Settings to go full screen
	ChangeDisplaySettingsToFullscreen( nWidth, nHeight, nBPP );

	RECT WindowRect;
	WindowRect.top		= 0;
	WindowRect.left		= 0;
	WindowRect.right	= nWidth;
	WindowRect.bottom	= nHeight;

	// Get window style
	DWORD style = GetWindowLong( (HWND)game->GetMainWindow(), GWL_STYLE );
	DWORD exStyle = GetWindowLong( (HWND)game->GetMainWindow(), GWL_EXSTYLE );

	if ( bWindowed )
	{
		// Give it a frame (pretty much WS_OVERLAPPEDWINDOW except for we do not modify the
		// flags corresponding to resizing-frame and maximize-box)
		style |= WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
		SetWindowLong( (HWND)game->GetMainWindow(), GWL_STYLE, style );

		// remove topmost flag
		exStyle &= ~WS_EX_TOPMOST;
		SetWindowLong( (HWND)game->GetMainWindow(), GWL_EXSTYLE, exStyle );
	}
	else
	{
		style &= ~( WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX );
		SetWindowLong( game->GetMainWindow(), GWL_STYLE, style );
	}

	// Compute rect needed for that size client area based on window style
	AdjustWindowRectEx( &WindowRect, style, FALSE, exStyle );

	// Prepare to set window pos, which is required when toggling between topmost and not window flags
	const bool backgroundTest = ( exStyle & WS_EX_NOACTIVATE ) != 0;
	HWND hWndAfter = bWindowed ? HWND_NOTOPMOST : HWND_TOPMOST;
	DWORD dwSwpFlags = SWP_FRAMECHANGED;
	if ( backgroundTest )
		dwSwpFlags |= SWP_NOZORDER | SWP_NOACTIVATE;

	// Move the window to 0, 0 and the new true size
	SetWindowPos( (HWND)game->GetMainWindow(),
				 hWndAfter,
				 0, 0, WindowRect.right - WindowRect.left,
				 WindowRect.bottom - WindowRect.top,
				 SWP_NOREDRAW | dwSwpFlags );

	// Now center
	if ( !backgroundTest )
	{
		CenterEngineWindow( (HWND)game->GetMainWindow(),
			WindowRect.right - WindowRect.left,
			WindowRect.bottom - WindowRect.top );
	}
	game->SetWindowSize( nWidth, nHeight );

	// Make sure we have updated window information
	UpdateWindowPosition();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CVideoMode_Common::Shutdown( void )
{
	ReleaseFullScreen();

	if ( !GetInitialized() )
		return;

	SetInitialized( false );

	m_nGameMode = VIDEO_MODE_DEFAULT;
}

void CVideoMode_Common::FlipScreen( void )
{
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : hWndCenter - 
//			width - 
//			height - 
// Output : static void
//-----------------------------------------------------------------------------
void CVideoMode_Common::CenterEngineWindow(HWND hWndCenter, int width, int height)
{
    int     CenterX, CenterY;

	CenterX = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
	CenterY = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
	CenterX = (CenterX < 0) ? 0: CenterX;
	CenterY = (CenterY < 0) ? 0: CenterY;

	game->SetWindowXY( CenterX, CenterY );

	SetWindowPos (hWndCenter, NULL, CenterX, CenterY, 0, 0,
				  SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW | SWP_DRAWFRAME);
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CVideoMode_Common::RestoreVideo( void )
{
}

void CVideoMode_Common::ReleaseVideo( void )
{
}

class CVideoMode_MaterialSystem: public CVideoMode_Common
{
public:
	typedef CVideoMode_Common BaseClass;
	
	CVideoMode_MaterialSystem( );

	virtual char const	*GetName() { return "gl"; };

	virtual bool		Init( );
	virtual void		Shutdown();
	virtual bool		SetMode( int nWidth, int nHeight, bool bWindowed );
	virtual void		AdjustForModeChange();

	virtual void		SetGameWindow( void *hWnd );
	virtual void		ReleaseVideo( void );
	virtual void		RestoreVideo( void );

private:
	virtual void		ReleaseFullScreen( void );
	virtual void		ChangeDisplaySettingsToFullscreen( int nWidth, int nHeight, int nBPP );
};


static void VideoMode_AdjustForModeChange( void )
{
	( ( CVideoMode_MaterialSystem * )videomode )->AdjustForModeChange();
}


//-----------------------------------------------------------------------------
// Constructor, destructor
//-----------------------------------------------------------------------------
CVideoMode_MaterialSystem::CVideoMode_MaterialSystem( )
{
}


//-----------------------------------------------------------------------------
// Initialization
//-----------------------------------------------------------------------------
bool CVideoMode_MaterialSystem::Init( )
{
	m_bSetModeOnce = false;

	int bitsperpixel = registry->ReadInt( "ScreenBPP", 32 );
	if ( CommandLine()->FindParm( "-16bpp" ) )
		bitsperpixel = 16;
	if ( CommandLine()->FindParm( "-24bpp" ) )
		bitsperpixel = 24;
	if ( CommandLine()->FindParm( "-32bpp" ) )
		bitsperpixel = 32;
	DefaultVideoMode().bpp = RequestedWindowVideoMode().bpp = bitsperpixel;

	bool bAllowSmallModes = false;
	if ( CommandLine()->FindParm( "-small" ) )
	{
		bAllowSmallModes = true;
	}

	int nAdapter = materialSystemInterface->GetCurrentAdapter();
	int nModeCount = materialSystemInterface->GetModeCount( nAdapter );

	int nDesktopWidth, nDesktopHeight, nDesktopRefresh;
	game->GetDesktopInfo( nDesktopWidth, nDesktopHeight, nDesktopRefresh );

	for ( int i = 0; i < nModeCount; i++ )
	{
		MaterialVideoMode_t info;
		materialSystemInterface->GetModeInfo( nAdapter, i, info );

		if ( info.m_Width < 640 || info.m_Height < 480 )
		{
			if ( !bAllowSmallModes )
				continue;
		}

		// make sure we don't already have this mode listed
		bool bAlreadyInList = false;
		for ( int j = 0; j < m_nNumModes; j++ )
		{
			if ( info.m_Width == m_rgModeList[ j ].width && info.m_Height == m_rgModeList[ j ].height )
			{
				// choose the highest refresh rate available for each mode up to the desktop rate

				// if the new mode is valid and current is invalid or not as high, choose the new one
				if ( info.m_RefreshRate <= nDesktopRefresh && (m_rgModeList[j].refreshRate > nDesktopRefresh || m_rgModeList[j].refreshRate < info.m_RefreshRate) )
				{
					m_rgModeList[j].refreshRate = info.m_RefreshRate;
				}
				bAlreadyInList = true;
				break;
			}
		}

		if ( bAlreadyInList )
			continue;

		m_rgModeList[ m_nNumModes ].width = info.m_Width;
		m_rgModeList[ m_nNumModes ].height = info.m_Height;
		m_rgModeList[ m_nNumModes ].bpp = bitsperpixel;
		// NOTE: Don't clamp this to the desktop rate because we want to be sure we've only added
		// modes that the adapter can do and maybe the desktop rate isn't available in this mode
		m_rgModeList[ m_nNumModes ].refreshRate = info.m_RefreshRate;

		if ( ++m_nNumModes >= MAX_MODE_LIST )
			break;
	}

	// Sort modes for easy searching later
	if ( m_nNumModes > 1 )
	{
		qsort( (void *)&m_rgModeList[0], m_nNumModes, sizeof(vmode_t), VideoModeCompare );
	}

	materialSystemInterface->AddModeChangeCallBack( &VideoMode_AdjustForModeChange );
	SetInitialized( true );
	return true;
}


void CVideoMode_MaterialSystem::Shutdown()
{
	materialSystemInterface->RemoveModeChangeCallBack( &VideoMode_AdjustForModeChange );
	BaseClass::Shutdown();
}


//-----------------------------------------------------------------------------
// Sets the video mode
//-----------------------------------------------------------------------------
bool CVideoMode_MaterialSystem::SetMode( int nWidth, int nHeight, bool bWindowed )
{
	if ( nWidth <= 0 || nHeight <= 0 )
		return false;

	// Necessary for mode selection to work
	int nFoundMode = FindVideoMode( nWidth, nHeight, bWindowed );
	vmode_t *pMode = GetMode( nFoundMode );

	// update current video state
	MaterialSystem_Config_t config = *g_pMaterialSystemConfig;
	config.m_VideoMode.m_Width = pMode->width;
	config.m_VideoMode.m_Height = pMode->height;

#ifdef SWDS
	config.m_VideoMode.m_RefreshRate = 60;
#else
	config.m_VideoMode.m_RefreshRate = GetRefreshRateForMode( pMode );
#endif

	config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, bWindowed );

	// FIXME: This is trash. We have to do *different* things depending on how we're setting the mode!
	if ( !m_bSetModeOnce )
	{
		MaterialVideoMode_t displayMode;
		materialSystemInterface->GetDisplayMode( displayMode );
		config.m_VideoMode.m_Format = displayMode.m_Format;
		if ( !materialSystemInterface->SetMode( (void*)game->GetMainWindow(), config ) )
			return false;

		m_bSetModeOnce = true;
		return true;
	}

	// update the config
	OverrideMaterialSystemConfig( config );
	return true;
}


//-----------------------------------------------------------------------------
// Called by the material system when mode changes after a call to OverrideConfig
//-----------------------------------------------------------------------------
void CVideoMode_MaterialSystem::AdjustForModeChange( void )
{
	if ( InEditMode() )
		return;

	// Get the new mode info from the config record
	int nNewWidth = g_pMaterialSystemConfig->m_VideoMode.m_Width;
	int nNewHeight = g_pMaterialSystemConfig->m_VideoMode.m_Height;
	bool bWindowed = g_pMaterialSystemConfig->Windowed();

	// reset the window size
	if ( !IsWindowedMode() && bWindowed )
		ChangeDisplaySettings( NULL, 0 );

	ResetCurrentModeForNewResolution( nNewWidth, nNewHeight, bWindowed );
	AdjustWindow( GetModeWidth(), GetModeHeight(), GetModeBPP(), IsWindowedMode() );
	// Beta's SCR_CalcRefdef updates scr_vrect on the next frame.
	vid.recalc_refdef = 1;
	materialSystemInterface->Viewport( 0, 0, GetModeWidth(), GetModeHeight() );
}

void CVideoMode_MaterialSystem::SetGameWindow( void *hWnd )
{
	if ( hWnd == NULL )
	{
		// No longer confine rendering into this view
		game->SetGameWindow( NULL );
		materialSystemInterface->SetView( game->GetMainWindow() );
		return;
	}

	// When running in edit mode, just use hammer's window
	game->SetGameWindow( (HWND)hWnd );

	RECT rect;
	if ( GetClientRect( (HWND)hWnd, &rect ) )
		game->SetWindowSize( rect.right, rect.bottom );
	m_bWindowed = true;

	materialSystemInterface->SetView( game->GetMainWindow() );
}

void CVideoMode_MaterialSystem::ReleaseVideo( void )
{
	if ( IsWindowedMode() )
		return;

	ReleaseFullScreen();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CVideoMode_MaterialSystem::RestoreVideo( void )
{
	if ( IsWindowedMode() )
		return;

	ShowWindow( (HWND)game->GetMainWindow(), SW_SHOWNORMAL );
	AdjustWindow( GetModeWidth(), GetModeHeight(), GetModeBPP(), IsWindowedMode() );
}


//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CVideoMode_MaterialSystem::ReleaseFullScreen( void )
{
	if ( IsWindowedMode() || !game->GetMainWindow() )
		return;

	// Hide the main window
	ChangeDisplaySettings( NULL, 0 );
	ShowWindow( (HWND)game->GetMainWindow(), SW_MINIMIZE );
}


//-----------------------------------------------------------------------------
// Purpose: Use Change Display Settings to go Full Screen
//-----------------------------------------------------------------------------
void CVideoMode_MaterialSystem::ChangeDisplaySettingsToFullscreen( int nWidth, int nHeight, int nBPP )
{
	if ( IsWindowedMode() )
		return;

	DEVMODE dm;
	memset(&dm, 0, sizeof(dm));

	dm.dmSize		= sizeof( dm );
	dm.dmPelsWidth  = nWidth;
	dm.dmPelsHeight = nHeight;
	dm.dmFields     = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
	dm.dmBitsPerPel = nBPP;

	// FIXME: Fix direct reference of refresh rate from config record
	int freq = g_pMaterialSystemConfig->m_VideoMode.m_RefreshRate;
	if ( freq >= 60 )
	{
		dm.dmDisplayFrequency = freq;
		dm.dmFields |= DM_DISPLAYFREQUENCY;
	}

	ChangeDisplaySettings( &dm, CDS_FULLSCREEN );
}

IVideoMode *videomode = ( IVideoMode * )NULL;

void VideoMode_Create( )
{
	videomode = new CVideoMode_MaterialSystem;
	Assert( videomode );
}

void VideoMode_Destroy()
{
	if ( videomode )
	{
		CVideoMode_MaterialSystem *pVideoMode_MS = static_cast<CVideoMode_MaterialSystem*>(videomode);
		delete pVideoMode_MS;
		videomode = NULL;
	}
}

void VideoMode_SwitchMode( int windowed )
{
	registry->WriteInt( "ScreenWindowed", windowed );

}

void VideoMode_SetVideoMode( int width, int height, int bpp )
{
	registry->WriteInt( "ScreenWidth", width );
	registry->WriteInt( "ScreenHeight", height );
	registry->WriteInt( "ScreenBPP", bpp );

}

void VideoMode_GetVideoModes( struct vmode_s **liststart, int *count )
{
	*count = videomode->GetModeCount();
	*liststart = videomode->GetMode( 0 );
}

void VideoMode_GetCurrentVideoMode( int *wide, int *tall, int *bpp )
{
	vmode_t *mode = videomode->GetCurrentMode();
	if ( !mode )
		return;

	if ( wide )
	{
		*wide = mode->width;
	}
	if ( tall )
	{
		*tall = mode->height;
	}
	if ( bpp )
	{
		*bpp  = mode->bpp;
	}
}

void VideoMode_GetCurrentRenderer( char *name, int namelen, int *windowed )
{
	Q_strncpy( name, videomode->GetName(), namelen );
	if ( windowed )
	{
		*windowed = videomode->IsWindowedMode() ? 1 : 0;
	}
}

void VideoMode_ChangeFullscreenMode( bool fullscreen )
{
	registry->WriteInt( "ScreenWindowed", !fullscreen ? 1 : 0 );
}

