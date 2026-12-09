//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "hud.h"
#include "parsemsg.h"
#include "hud_suitpower.h"
#include "hud_localize.h"
#include "hud_macros.h"
#include "c_basehlplayer.h"
#include "iclientmode.h"
#include <vgui_controls/AnimationController.h>
#include <vgui/ISurface.h>

using namespace vgui;

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

DECLARE_HUDELEMENT( CHudSuitPower );

#define SUITPOWER_INIT -1

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CHudSuitPower::CHudSuitPower( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSuitPower" )
{
	vgui::Panel *pParent = g_pClientMode->GetViewport();
	SetParent( pParent );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudSuitPower::Init( void )
{
	m_flSuitPower = SUITPOWER_INIT;
	m_bSuitPowerLow = false;
	m_iActiveSuitDevices = -1;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudSuitPower::Reset( void )
{
	Init();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudSuitPower::OnThink( void )
{
	C_BaseHLPlayer *local = (C_BaseHLPlayer *)C_BasePlayer::GetLocalPlayer();
	if ( !local ) return;

	const int devices = (int)local->IsSprinting() + (int)local->IsFlashlightActive();
	if ( devices != m_iActiveSuitDevices )
	{
		m_iActiveSuitDevices = devices;
		const char *animation = devices >= 2 ? "SuitAuxPowerTwoItemsActive" :
			devices == 1 ? "SuitAuxPowerOneItemActive" : "SuitAuxPowerNoItemsActive";
		g_pClientMode->GetViewportAnimationController()->StartAnimationSequence( animation );
	}

	const float flCurrentPower = local->m_HL2Local.m_flSuitPower;
	if ( flCurrentPower == m_flSuitPower ) return;
	if ( flCurrentPower >= 100.0f && m_flSuitPower < 100.0f )
		g_pClientMode->GetViewportAnimationController()->StartAnimationSequence("SuitAuxPowerMax");
	else if ( flCurrentPower < 100.0f && (m_flSuitPower >= 100.0f || m_flSuitPower == SUITPOWER_INIT) )
		g_pClientMode->GetViewportAnimationController()->StartAnimationSequence("SuitAuxPowerNotMax");
	m_flSuitPower = flCurrentPower;
}

//-----------------------------------------------------------------------------
// Purpose: draws the power bar
//-----------------------------------------------------------------------------
void CHudSuitPower::Paint()
{
	// get bar chunks
	const float chunkSpacing = m_flBarChunkWidth + m_flBarChunkGap;
	if ( chunkSpacing <= 0 ) return;
	const int chunkCount = max( 0, (int)(m_flBarWidth / chunkSpacing) );
	const int enabledChunks = clamp( (int)(chunkCount * (m_flSuitPower / 100.0f) + 0.5f), 0, chunkCount );

	// see if we've changed power state
	bool lowPower = false;
	if (enabledChunks <= (chunkCount / 4))
	{
		lowPower = true;
	}
	if (m_bSuitPowerLow != lowPower)
	{
		if (lowPower)
		{
			g_pClientMode->GetViewportAnimationController()->StartAnimationSequence("SuitAuxPowerDecreasedBelow25");
		}
		else
		{
			g_pClientMode->GetViewportAnimationController()->StartAnimationSequence("SuitAuxPowerIncreasedAbove25");
		}

		m_bSuitPowerLow = lowPower;
	}

	// draw the suit power bar
	surface()->DrawSetColor( m_AuxPowerColor );
	int xpos = m_flBarInsetX, ypos = m_flBarInsetY;
	{for (int i = 0; i < enabledChunks; i++)
	{
		surface()->DrawFilledRect( xpos, ypos, xpos + m_flBarChunkWidth, ypos + m_flBarHeight );
		xpos += (m_flBarChunkWidth + m_flBarChunkGap);
	}}
	// draw the exhausted portion of the bar.
	surface()->DrawSetColor( Color( m_AuxPowerColor[0], m_AuxPowerColor[1], m_AuxPowerColor[2], m_iAuxPowerDisabledAlpha ) );
	{for (int i = enabledChunks; i < chunkCount; i++)
	{
		surface()->DrawFilledRect( xpos, ypos, xpos + m_flBarChunkWidth, ypos + m_flBarHeight );
		xpos += (m_flBarChunkWidth + m_flBarChunkGap);
	}}

	// draw our name
	surface()->DrawSetTextFont(m_hTextFont);
	surface()->DrawSetTextColor(m_AuxPowerColor);
	surface()->DrawSetTextPos(text_xpos, text_ypos);
	for (const wchar_t *wch = HudLocalize( "#Valve_Hud_AUX_POWER", L"AUX POWER" ); *wch != 0; wch++)
	{
		surface()->DrawUnicodeChar(*wch);
	}

	C_BaseHLPlayer *local = (C_BaseHLPlayer *)C_BasePlayer::GetLocalPlayer();
	if ( !local ) return;
	int deviceY = text2_ypos;
	if ( local->IsFlashlightActive() )
	{
		surface()->DrawSetTextPos( text2_xpos, deviceY );
		for ( const wchar_t *p = HudLocalize( "#Valve_Hud_FLASHLIGHT", L"FLASHLIGHT" ); *p; ++p ) surface()->DrawUnicodeChar( *p );
		deviceY += text2_gap;
	}
	if ( local->IsSprinting() )
	{
		surface()->DrawSetTextPos( text2_xpos, deviceY );
		for ( const wchar_t *p = HudLocalize( "#Valve_Hud_SPRINT", L"SPRINT" ); *p; ++p ) surface()->DrawUnicodeChar( *p );
	}
}


