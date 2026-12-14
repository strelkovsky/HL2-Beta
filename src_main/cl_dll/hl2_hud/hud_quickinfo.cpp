/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "c_basehlplayer.h"
#include "engine/IEngineSound.h"
#include <vgui_controls/Controls.h>
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>

#define HEALTH_WARNING_THRESHOLD 25
#define QUICKINFO_EVENT_DURATION 1.0f
#define QUICKINFO_DIM_ALPHA (64.0f / 255.0f)

static ConVar hud_quickinfo( "hud_quickinfo", "1", FCVAR_ARCHIVE );
extern ConVar crosshair;

using namespace vgui;

class CHUDQuickInfo : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHUDQuickInfo, vgui::Panel );
public:
	CHUDQuickInfo( const char *pElementName );
	void Init();
	void VidInit();
	bool ShouldDraw();
	void Paint();
	void ApplySchemeSettings( IScheme *scheme );
private:
	void DrawGlyphSegment( wchar_t glyph, int x, int y, float top, float bottom, Color color );
	void DrawBracket( wchar_t full, wchar_t empty, int x, int y, float missing, Color color );
	float WarningAlpha( float &time );

	vgui::HFont m_hQuickInfoFont;
	int m_lastAmmo, m_lastHealth;
	float m_ammoFade, m_healthFade, m_lastEventTime, m_alpha;
	bool m_warnAmmo, m_warnHealth;
};

DECLARE_HUDELEMENT( CHUDQuickInfo );

CHUDQuickInfo::CHUDQuickInfo( const char *pElementName ) :
	CHudElement( pElementName ), BaseClass( NULL, "HUDQuickInfo" )
{
	SetParent( g_pClientMode->GetViewport() );
	m_hQuickInfoFont = 0;
}

void CHUDQuickInfo::ApplySchemeSettings( IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );
	SetPaintBackgroundEnabled( false );
	int wide, tall;
	surface()->GetScreenSize( wide, tall );
	SetBounds( 0, 0, wide, tall );
	m_hQuickInfoFont = scheme->GetFont( "QuickInfo", IsProportional() );
}

void CHUDQuickInfo::Init()
{
	m_ammoFade = m_healthFade = 0.0f;
	m_lastAmmo = 0;
	m_lastHealth = 100;
	m_warnAmmo = m_warnHealth = false;
	m_lastEventTime = 0.0f;
	m_alpha = 1.0f;
}

void CHUDQuickInfo::VidInit()
{
	Init();
}

bool CHUDQuickInfo::ShouldDraw()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	return player && player->IsAlive() && crosshair.GetBool() &&
		g_pClientMode->ShouldDrawCrosshair() && !engine->IsDrawingLoadingImage() &&
		CHudElement::ShouldDraw();
}

// Draw the requested part of a font glyph, using the same atlas and clipping
// path as SE2007's font-backed CHudTexture::DrawSelfCropped.
void CHUDQuickInfo::DrawGlyphSegment( wchar_t glyph, int x, int y, float top, float bottom, Color color )
{
	top = clamp( top, 0.0f, 1.0f );
	bottom = clamp( bottom, 0.0f, 1.0f );
	if ( bottom <= top || color[3] == 0 ) return;
	surface()->DrawSetTextFont( m_hQuickInfoFont );
	surface()->DrawSetTextColor( color );
	surface()->DrawSetTextPos( x, y );
	vgui::CharRenderInfo info = {};
	info.drawType = vgui::FONT_DRAW_DEFAULT;
	if ( !surface()->DrawGetUnicodeCharRenderInfo( glyph, info ) ) return;
	const float y0 = info.verts[0].m_Position.y, y1 = info.verts[1].m_Position.y;
	const float v0 = info.verts[0].m_TexCoord.y, v1 = info.verts[1].m_TexCoord.y;
	info.verts[0].m_Position.y = y0 + ( y1 - y0 ) * top;
	info.verts[1].m_Position.y = y0 + ( y1 - y0 ) * bottom;
	info.verts[0].m_TexCoord.y = v0 + ( v1 - v0 ) * top;
	info.verts[1].m_TexCoord.y = v0 + ( v1 - v0 ) * bottom;
	surface()->DrawRenderCharFromInfo( info );
}

void CHUDQuickInfo::DrawBracket( wchar_t full, wchar_t empty, int x, int y, float missing, Color color )
{
	missing = clamp( missing, 0.0f, 1.0f );
	// Use a pixel-aligned boundary, as CHud::DrawIconProgressBar does.
	const int height = surface()->GetFontTall( m_hQuickInfoFont );
	if ( height <= 0 ) return;
	const float split = (float)(int)( height * missing ) / height;
	DrawGlyphSegment( empty, x, y, 0.0f, split, color );
	DrawGlyphSegment( full, x, y, split, 1.0f, color );
}

float CHUDQuickInfo::WarningAlpha( float &time )
{
	float pulse = fabs( sin( gpGlobals->curtime * 8.0f ) ) * 128.0f;
	if ( time <= gpGlobals->frametime * 200.0f )
	{
		if ( pulse < 40.0f ) { time = 0.0f; return 0.0f; }
		time += gpGlobals->frametime * 200.0f;
	}
	time -= gpGlobals->frametime * 200.0f;
	return pulse;
}

void CHUDQuickInfo::Paint()
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	C_BaseCombatWeapon *weapon = GetActiveWeapon();
	CHudTexture *center = gHUD.GetIcon( "crosshair" );
	C_BaseHLPlayer *hlPlayer = dynamic_cast<C_BaseHLPlayer *>( player );
	if ( hlPlayer && hlPlayer->m_HL2Local.m_bControllingTank )
	{
		// Use a fixed pair of HL2 crosshair brackets. The holstered item's
		// ammo and the optional quick-info fade do not describe the mount.
		const int x = ScreenWidth() / 2;
		Color color = gHUD.m_clrNormal;
		color[3] = 230;
		if ( center )
			center->DrawSelf( x - center->Width() / 2, (ScreenHeight() - center->Height()) / 2, color );
		if ( m_hQuickInfoFont )
		{
			const int y = ( ScreenHeight() - surface()->GetFontTall( m_hQuickInfoFont ) ) / 2;
			const int gap = surface()->GetCharacterWidth( m_hQuickInfoFont, L']' );
			DrawGlyphSegment( L'[', x - gap - surface()->GetCharacterWidth( m_hQuickInfoFont, L'[' ), y, 0, 1, color );
			DrawGlyphSegment( L']', x + gap, y, 0, 1, color );
		}
		return;
	}
	if ( !player || !weapon || !center || !m_hQuickInfoFont ) return;

	const int health = player->GetHealth(), ammo = weapon->Clip1();
	const int maxClip = weapon->GetMaxClip1();
	if ( health != m_lastHealth )
	{
		m_lastEventTime = gpGlobals->curtime;
		m_lastHealth = health;
		const bool low = health <= HEALTH_WARNING_THRESHOLD;
		if ( low && !m_warnHealth )
		{
			m_healthFade = 255.0f;
			CLocalPlayerFilter filter;
			C_BaseEntity::EmitSound( filter, SOUND_FROM_LOCAL_PLAYER, "HUDQuickInfo.LowHealth" );
		}
		m_warnHealth = low;
	}
	if ( ammo != m_lastAmmo )
	{
		m_lastEventTime = gpGlobals->curtime;
		m_lastAmmo = ammo;
		const bool low = maxClip > 1 && (float)ammo / maxClip <= ( 1.0f - CLIP_PERC_THRESHOLD );
		if ( low && !m_warnAmmo )
		{
			m_ammoFade = 255.0f;
			CLocalPlayerFilter filter;
			C_BaseEntity::EmitSound( filter, SOUND_FROM_LOCAL_PLAYER, "HUDQuickInfo.LowAmmo" );
		}
		m_warnAmmo = low;
	}

	const bool zoomed = hlPlayer && hlPlayer->GetZoom() < 0.0f;
	const bool recentlyActive = gpGlobals->curtime - m_lastEventTime <= QUICKINFO_EVENT_DURATION;
	const float target = zoomed ? 0.0f : ( recentlyActive ? 1.0f : QUICKINFO_DIM_ALPHA );
	const float duration = zoomed ? 0.25f : ( recentlyActive ? 0.5f : 2.0f );
	const float step = gpGlobals->frametime / duration;
	if ( m_alpha < target ) m_alpha = min( target, m_alpha + step );
	else m_alpha = max( target, m_alpha - step );

	Color centerColor = gHUD.m_clrNormal;
	centerColor[3] = (int)( 138.0f * m_alpha );
	center->DrawSelf( ( ScreenWidth() - center->Width() ) / 2, ( ScreenHeight() - center->Height() ) / 2, centerColor );
	if ( !hud_quickinfo.GetBool() ) return;

	const int leftWidth = surface()->GetCharacterWidth( m_hQuickInfoFont, L'[' );
	const int rightWidth = surface()->GetCharacterWidth( m_hQuickInfoFont, L']' );
	const int xCenter = ScreenWidth() / 2;
	const int y = ( ScreenHeight() - surface()->GetFontTall( m_hQuickInfoFont ) ) / 2;
	Color healthColor = m_warnHealth ? gHUD.m_clrCaution : gHUD.m_clrNormal;
	Color ammoColor = m_warnAmmo ? gHUD.m_clrCaution : gHUD.m_clrNormal;
	const int pulse = (int)( fabs( sin( gpGlobals->curtime * 8.0f ) ) * 128.0f );
	healthColor[3] = (int)( ( m_warnHealth ? pulse : 138 ) * m_alpha );
	ammoColor[3] = (int)( ( m_warnAmmo ? pulse : 138 ) * m_alpha );
	if ( m_healthFade > 0.0f )
	{
		healthColor = gHUD.m_clrCaution;
		healthColor[3] = (int)( WarningAlpha( m_healthFade ) * m_alpha );
		DrawGlyphSegment( L'[', xCenter - leftWidth * 2, y, 0.0f, 1.0f, healthColor );
	}
	else
		DrawBracket( L'[', L'{', xCenter - leftWidth * 2, y, 1.0f - clamp( health / 100.0f, 0.0f, 1.0f ), healthColor );
	if ( m_ammoFade > 0.0f )
	{
		ammoColor = gHUD.m_clrCaution;
		ammoColor[3] = (int)( WarningAlpha( m_ammoFade ) * m_alpha );
		DrawGlyphSegment( L']', xCenter + rightWidth, y, 0.0f, 1.0f, ammoColor );
	}
	else
		DrawBracket( L']', L'}', xCenter + rightWidth, y, maxClip > 0 ? 1.0f - clamp( (float)ammo / maxClip, 0.0f, 1.0f ) : 0.0f, ammoColor );
}
