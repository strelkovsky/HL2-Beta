//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include <stdio.h>

#include "BasePanel.h"
#include "Taskbar.h"
#include "EngineInterface.h"

#include <vgui/IPanel.h>
#include <vgui/ISurface.h>
#include <vgui/ISystem.h>
#include <vgui/IVGui.h>
#include <vgui_controls/PHandle.h>

#include "GameConsole.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

// SE2007 fades a black backdrop in over 0.5 s and out over 2 s.
class CChapterBackdrop : public Panel
{
public:
 CChapterBackdrop( VPANEL parent ) : Panel( NULL, "ChapterBackdrop" ), m_alpha( 0.0 ), m_startAlpha( 0.0 ), m_targetAlpha( 0.0 ), m_startTime( 0.0 ), m_duration( 0.0 )
 {
  SetParent( parent );
  MakePopup( false );
  SetMouseInputEnabled( false );
  SetKeyBoardInputEnabled( false );
  SetPaintBackgroundEnabled( true );
  SetPaintEnabled( false );
  SetPaintBorderEnabled( false );
  SetVisible( true );
 }
 void FadeTo( double target, double duration, bool bringToFront = true )
 {
  UpdateAlpha();
  m_startAlpha = m_alpha;
  m_targetAlpha = target;
  m_startTime = vgui::system()->GetCurrentTime();
  m_duration = duration;
  if ( target > 0.0 && bringToFront ) MoveToFront();
 }
 virtual void OnThink()
 {
  Panel::OnThink();
  int wide, tall; surface()->GetScreenSize( wide, tall );
  SetBounds( 0, 0, wide, tall );
  UpdateAlpha();
  Repaint();
  if ( m_targetAlpha == 0.0 && m_alpha <= 0.0 ) MarkForDeletion();
 }
 virtual void PaintBackground()
 {
  int wide, tall; GetSize( wide, tall );
  surface()->DrawSetColor( 0, 0, 0, static_cast<int>( m_alpha ) );
  surface()->DrawFilledRect( 0, 0, wide, tall );
 }
private:
 void UpdateAlpha()
 {
  if ( m_duration <= 0.0 ) return;
  double t = (vgui::system()->GetCurrentTime() - m_startTime) / m_duration;
  if ( t < 0.0 ) t = 0.0;
  if ( t > 1.0 ) t = 1.0;
  m_alpha = m_startAlpha + (m_targetAlpha - m_startAlpha) * t;
 }
 double m_alpha, m_startAlpha, m_targetAlpha, m_startTime, m_duration;
};
static vgui::DHANDLE<CChapterBackdrop> g_hChapterBackdrop;
static int g_nMenuBackdropUsers = 0;

bool ShowMenuDialogBackdrop( Panel *dialog )
{
 const char *level = engine->GetLevelName();
 const ConVar *background = cvar->FindVar( "map_background_active" );
 if ( level && *level && !( background && background->GetBool() ) ) return false;
 if ( !g_hChapterBackdrop.Get() )
  g_hChapterBackdrop = new CChapterBackdrop( dialog->GetParent()->GetParent()->GetVPanel() );
 ++g_nMenuBackdropUsers;
 g_hChapterBackdrop->FadeTo( 128.0, 0.5, g_nMenuBackdropUsers == 1 );
 return true;
}

void HideMenuDialogBackdrop()
{
 if ( g_nMenuBackdropUsers <= 0 ) return;
 if ( --g_nMenuBackdropUsers == 0 && g_hChapterBackdrop.Get() )
  g_hChapterBackdrop->FadeTo( 0.0, 2.0 );
}

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CBasePanel::CBasePanel() : Panel(NULL, "BasePanel")
{
	m_eBackgroundState = BACKGROUND_NONE;
	m_nStartupLoadingAlpha = -1;
	m_nStartupLoadingTexture = -1;
	m_nStartupBackgroundTexture = -1;
}

//-----------------------------------------------------------------------------
// Purpose: Notifies the task bar that a new top-level panel has been created
//-----------------------------------------------------------------------------
void CBasePanel::OnChildAdded(VPANEL child)
{
	if (g_pTaskbar)
	{
		g_pTaskbar->AddTask(child);
	}
}

//-----------------------------------------------------------------------------
// Purpose: paints the main background image
//-----------------------------------------------------------------------------
void CBasePanel::PaintBackground()
{
	if ( m_nStartupLoadingAlpha >= 0 && m_nStartupLoadingTexture >= 0 )
	{
		int wide, tall;
		GetSize( wide, tall );
		surface()->DrawSetColor( 255, 255, 255, m_nStartupLoadingAlpha );
		surface()->DrawSetTexture( m_nStartupBackgroundTexture );
		surface()->DrawTexturedRect( 0, 0, wide, tall );

		int textureWide, textureTall;
		surface()->DrawGetTextureSize( m_nStartupLoadingTexture, textureWide, textureTall );
		surface()->DrawSetColor( 255, 255, 255, m_nStartupLoadingAlpha );
		surface()->DrawSetTexture( m_nStartupLoadingTexture );
		surface()->DrawTexturedRect( wide - textureWide, tall - textureTall, wide, tall );
		return;
	}

	const char *levelName = engine->GetLevelName();
	if (levelName && levelName[0])
	{
		const ConVar *background = cvar->FindVar( "map_background_active" );
		if ( background && background->GetBool() )
			return;
		// render filled background in game
		int swide, stall;
		surface()->GetScreenSize(swide, stall);
		surface()->DrawSetColor(0, 0, 0, 128);
		surface()->DrawFilledRect(0, 0, swide, stall);		
		return;	
	}

	switch (m_eBackgroundState)
	{
	case BACKGROUND_BLACK:
		{
			// if the loading dialog is visible, draw the background black
			int swide, stall;
			surface()->GetScreenSize(swide, stall);
			surface()->DrawSetColor(0, 0, 0, 255);
			surface()->DrawFilledRect(0, 0, swide, stall);		
		}
		break;

	case BACKGROUND_LOADING:
		DrawBackgroundImage();
		break;

	case BACKGROUND_DESKTOPIMAGE:
		DrawBackgroundImage();
		break;
		
	case BACKGROUND_LOADINGTRANSITION:
		{
		}
		break;

	case BACKGROUND_NONE:
	default:
		break;
	}
}

//-----------------------------------------------------------------------------
// Purpose: loads background texture
//-----------------------------------------------------------------------------
void CBasePanel::ApplySchemeSettings(IScheme *pScheme)
{
	BaseClass::ApplySchemeSettings(pScheme);
	// turn on hardware filtering if we're scaling the images
	int wide, tall;
	surface()->GetScreenSize(wide, tall);
	bool hardwareFilter = false; //(wide != 800);

	bimage_t &bimage = m_ImageID[0][0];
	bimage.imageID = surface()->CreateNewTextureID();

	char filename[512];
	sprintf(filename, "console/background01" );
	surface()->DrawSetTextureFile(bimage.imageID, filename, hardwareFilter, false);
	surface()->DrawGetTextureSize(bimage.imageID, bimage.width, bimage.height);

/*
	for (int y = 0; y < BACKGROUND_ROWS; y++)
	{
		for (int x = 0; x < BACKGROUND_COLUMNS; x++)
		{
			bimage_t &bimage = m_ImageID[y][x];
			bimage.imageID = surface()->CreateNewTextureID();

			char filename[512];
			sprintf(filename, "resource/background/800_%d_%c_loading", y + 1, 'a' + x);
			surface()->DrawSetTextureFile(bimage.imageID, filename, hardwareFilter, false);
			surface()->DrawGetTextureSize(bimage.imageID, bimage.width, bimage.height);
		}
	}
	*/
}

//-----------------------------------------------------------------------------
// Purpose: sets how the game background should render
//-----------------------------------------------------------------------------
void CBasePanel::SetStartupLoadingAlpha( int alpha )
{
	if ( alpha >= 0 && m_nStartupLoadingTexture < 0 )
	{
		int wide, tall;
		surface()->GetScreenSize( wide, tall );
		m_nStartupLoadingTexture = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( m_nStartupLoadingTexture, "console/startup_loading", false, false );
		m_nStartupBackgroundTexture = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( m_nStartupBackgroundTexture,
			wide * 10 >= tall * 16 ? "console/background01_widescreen" : "console/background01", false, false );
	}
	m_nStartupLoadingAlpha = alpha;
	Repaint();
}

void CBasePanel::SetBackgroundRenderState(EBackgroundState state)
{
	m_eBackgroundState = state;
}

//-----------------------------------------------------------------------------
// Purpose: draws the background desktop image
//-----------------------------------------------------------------------------
void CBasePanel::DrawBackgroundImage()
{
//	int xpos, ypos;
	int wide, tall;
	GetSize(wide, tall);

	// work out scaling factors
	int swide, stall;
	surface()->GetScreenSize(swide, stall);
	float xScale, yScale;
//	xScale = swide / 800.0f;
//	yScale = stall / 600.0f;
	xScale = 1.0f;
	yScale = 1.0f;
/*
	// iterate and draw all the background pieces
	ypos = 0;
	for (int y = 0; y < BACKGROUND_ROWS; y++)
	{
		xpos = 0;
		for (int x = 0; x < BACKGROUND_COLUMNS; x++)
		{
			bimage_t &bimage = m_ImageID[y][x];

			int dx = (int)ceil(xpos * xScale);
			int dy = (int)ceil(ypos * yScale);
			int dw = (int)ceil((xpos + bimage.width) * xScale);
			int dt = (int)ceil((ypos + bimage.height) * yScale);

			if (x == 0)
			{
				dx = 0;
			}
			if (y == 0)
			{
				dy = 0;
			}

  */
			bimage_t &bimage = m_ImageID[0][0];
			// draw the color image only if the mono image isn't yet fully opaque
			surface()->DrawSetColor(255, 255, 255, 255);
			surface()->DrawSetTexture(bimage.imageID);
			surface()->DrawTexturedRect(0, 0, wide, tall);

		/*	xpos += bimage.width;
		}
		ypos += m_ImageID[y][0].height;
	}
	*/
}
