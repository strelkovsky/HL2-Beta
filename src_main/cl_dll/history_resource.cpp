//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Item pickup history displayed onscreen when items are picked up.
//
// $NoKeywords: $
//=============================================================================
#include "cbase.h"
#include "history_resource.h"
#include "hud_macros.h"
#include "parsemsg.h"
#include <vgui_controls/Controls.h>
#include <vgui/ISurface.h>
#include "iclientmode.h"
#ifdef HL2_CLIENT_DLL
#include "filesystem.h"
#include <KeyValues.h>
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

extern ConVar hud_drawhistory_time;

#define HISTORY_PICKUP_PICK_HEIGHT		(32 + (m_iHistoryGap * 2))
#define HISTORY_PICKUP_HEIGHT_MAX		(ScreenHeight() - 64)
#define	ITEM_GUTTER_SIZE				48


DECLARE_HUDELEMENT( CHudHistoryResource );
DECLARE_HUD_MESSAGE( CHudHistoryResource, ItemPickup );

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CHudHistoryResource::CHudHistoryResource( const char *pElementName ) :
	CHudElement( pElementName ), BaseClass( NULL, "HudHistoryResource" )
{	vgui::Panel *pParent = g_pClientMode->GetViewport();
	SetParent( pParent );
#ifdef HL2_CLIENT_DLL
	m_pWeaponIcons = new KeyValues( "HudWeaponIcons" );
	m_pWeaponIcons->LoadFromFile( vgui::filesystem(), "resource/HudWeaponIcons.res", "GAME" );
#endif
}

CHudHistoryResource::~CHudHistoryResource()
{
#ifdef HL2_CLIENT_DLL
	m_pWeaponIcons->deleteThis();
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pScheme - 
//-----------------------------------------------------------------------------
void CHudHistoryResource::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	SetPaintBackgroundEnabled( false );
#ifdef HL2_CLIENT_DLL
	m_hWeaponFont = pScheme->GetFont( "WeaponIcons", IsProportional() );
	m_hSmallWeaponFont = pScheme->GetFont( "WeaponIconsSmall", IsProportional() );
	m_hNumberFont = pScheme->GetFont( "HudNumbersSmall", IsProportional() );
#else
	SetBounds( 0, 0, ScreenWidth(), ScreenHeight() );
	m_hNumberFont = pScheme->GetFont( "HudNumbersSmall" );
#endif
}
//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudHistoryResource::Init( void )
{
	HOOK_MESSAGE( ItemPickup );

	m_iHistoryGap = 0;
	Reset();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudHistoryResource::Reset( void )
{
	memset( rgHistory, 0, sizeof rgHistory );
	m_iCurrentHistorySlot = 0;
}

//-----------------------------------------------------------------------------
// Purpose: Set a new minimum size gap between history icons
//-----------------------------------------------------------------------------
void CHudHistoryResource::SetHistoryGap( int iNewHistoryGap )
{
	if ( iNewHistoryGap > m_iHistoryGap )
	{
		m_iHistoryGap = iNewHistoryGap;
	}
}

void CHudHistoryResource::AddToHistory( int iType, C_BaseCombatWeapon *weapon, int iCount /*= 0*/ )
{
#ifdef HL2_CLIENT_DLL
	if ( !weapon || ( weapon->GetWpnData().iFlags & ITEM_FLAG_EXHAUSTIBLE ) )
		return;
	for ( int i = 0; i < MAX_HISTORY; ++i )
	{
		if ( rgHistory[i].type == HISTSLOT_WEAP && rgHistory[i].m_hWeapon.Get() == weapon && rgHistory[i].DisplayTime > gpGlobals->curtime )
			return;
	}
#endif
	// Check to see if the pic would have to be drawn too high. If so, start again from the bottom
	if ( (((m_iHistoryGap * m_iCurrentHistorySlot) + HISTORY_PICKUP_PICK_HEIGHT) > HISTORY_PICKUP_HEIGHT_MAX) || (m_iCurrentHistorySlot >= MAX_HISTORY) )
	{	
		m_iCurrentHistorySlot = 0;
	}
	
	// default to just writing to the first slot
	HIST_ITEM *freeslot = &rgHistory[m_iCurrentHistorySlot++];  
	freeslot->type = iType;
	freeslot->iId = -1;
	freeslot->m_hWeapon = weapon;
	freeslot->iCount = iCount;
	freeslot->DisplayTime = gpGlobals->curtime + hud_drawhistory_time.GetFloat();
}

//-----------------------------------------------------------------------------
// Purpose: Add a new entry to the pickup history
//-----------------------------------------------------------------------------
void CHudHistoryResource::AddToHistory( int iType, int iId, int iCount )
{
	// Ignore adds with no count
	if ( iType == HISTSLOT_AMMO && !iCount )
		return;  

	// Check to see if the pic would have to be drawn too high. If so, start again from the bottom
	if ( (((m_iHistoryGap * m_iCurrentHistorySlot) + HISTORY_PICKUP_PICK_HEIGHT) > HISTORY_PICKUP_HEIGHT_MAX) || (m_iCurrentHistorySlot >= MAX_HISTORY) )
	{	
		m_iCurrentHistorySlot = 0;
	}
	
	// default to just writing to the first slot
	HIST_ITEM *freeslot = &rgHistory[m_iCurrentHistorySlot++];  
	freeslot->type = iType;
	freeslot->iId = iId;
	freeslot->m_hWeapon = NULL;
	freeslot->iCount = iCount;
	freeslot->DisplayTime = gpGlobals->curtime + hud_drawhistory_time.GetFloat();
}

//-----------------------------------------------------------------------------
// Purpose: Add a new entry to the pickup history
//-----------------------------------------------------------------------------
void CHudHistoryResource::AddToHistory( int iType, const char *szName, int iCount )
{
	if ( iType != HISTSLOT_ITEM )
		return;

	// Check to see if the pic would have to be drawn too high. If so, start again from the bottom
	if ( (((m_iHistoryGap * m_iCurrentHistorySlot) + HISTORY_PICKUP_PICK_HEIGHT) > HISTORY_PICKUP_HEIGHT_MAX) || (m_iCurrentHistorySlot >= MAX_HISTORY) )
	{
		m_iCurrentHistorySlot = 0;
	}

	// default to just writing to the first slot
	HIST_ITEM *freeslot = &rgHistory[m_iCurrentHistorySlot++];  

	// Get the item's icon
	CHudTexture *i = gHUD.GetIcon( szName );
	if ( i == NULL )
		return;  

	freeslot->iId = 1;
	freeslot->icon = i;
	freeslot->type = iType;
	freeslot->m_hWeapon  = NULL;
	freeslot->iCount = iCount;
	freeslot->DisplayTime = gpGlobals->curtime + hud_drawhistory_time.GetFloat();
}

//-----------------------------------------------------------------------------
// Purpose: Handle an item pickup event from the server
//-----------------------------------------------------------------------------
void CHudHistoryResource::MsgFunc_ItemPickup( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	const char *szName = READ_STRING();

	// Add the item to the history
	AddToHistory( HISTSLOT_ITEM, szName );
}

//-----------------------------------------------------------------------------
// Purpose: If there aren't any items in the history, clear it out.
//-----------------------------------------------------------------------------
void CHudHistoryResource::CheckClearHistory( void )
{
	for ( int i = 0; i < MAX_HISTORY; i++ )
	{
		if ( rgHistory[i].type )
			return;
	}

	m_iCurrentHistorySlot = 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CHudHistoryResource::ShouldDraw( void )
{
	return ( CHudElement::ShouldDraw() && m_iCurrentHistorySlot );
}

//-----------------------------------------------------------------------------
// Purpose: Draw the pickup history
//-----------------------------------------------------------------------------
void CHudHistoryResource::Paint( void )
{
	for ( int i = 0; i < MAX_HISTORY; i++ )
	{
		if ( rgHistory[i].type )
		{
			rgHistory[i].DisplayTime = min( rgHistory[i].DisplayTime, gpGlobals->curtime + hud_drawhistory_time.GetFloat() );
			if ( rgHistory[i].DisplayTime <= gpGlobals->curtime )
			{  // pic drawing time has expired
				memset( &rgHistory[i], 0, sizeof(HIST_ITEM) );
				CheckClearHistory();
				continue;
			}

#ifdef HL2_CLIENT_DLL
			int panelWide, panelTall;
			GetSize( panelWide, panelTall );
#endif
			float elapsed = rgHistory[i].DisplayTime - gpGlobals->curtime;
			float scale = elapsed * 80;
			Color clr = gHUD.m_clrNormal;
			clr[3] = min( scale, 255 );

			switch ( rgHistory[i].type )
			{
				case HISTSLOT_AMMO:
				{
#ifdef HL2_CLIENT_DLL
					const FileWeaponInfo_t *weaponInfo = gWR.GetWeaponFromAmmo( rgHistory[i].iId );
					KeyValues *iconInfo = weaponInfo ? m_pWeaponIcons->FindKey( weaponInfo->szClassName ) : NULL;
					const char *ammoKey = "ammo";
					C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
					if ( player && weaponInfo )
					{
						for ( int n = 0; n < MAX_WEAPONS; ++n )
						{
							C_BaseCombatWeapon *weapon = player->GetWeapon( n );
							if ( weapon && &weapon->GetWpnData() == weaponInfo )
							{
								if ( weapon->GetPrimaryAmmoType() != rgHistory[i].iId && weapon->GetSecondaryAmmoType() == rgHistory[i].iId ) ammoKey = "ammo2";
								break;
							}
						}
					}
					const char *ammoGlyph = iconInfo ? iconInfo->GetString( ammoKey, "" ) : "";
					if ( ammoGlyph[0] )
					{
						const char *weaponGlyph = iconInfo->GetString( "weapon_small", "" );
						const wchar_t symbol = (unsigned char)( weaponGlyph[0] ? weaponGlyph[0] : ammoGlyph[0] );
						const int y = panelTall - (int)( m_flHistoryGap * (i + 1) ) + surface()->GetFontTall( m_hSmallWeaponFont ) / 2;
						const int x = panelWide - surface()->GetCharacterWidth( m_hSmallWeaponFont, symbol ) - (int)m_flIconInset;
						surface()->DrawSetTextFont( m_hSmallWeaponFont );
						surface()->DrawSetTextColor( clr );
						surface()->DrawSetTextPos( x, y );
						surface()->DrawUnicodeChar( symbol );
						if ( weaponGlyph[0] )
						{
							const wchar_t ammo = (unsigned char)ammoGlyph[0];
							surface()->DrawSetTextPos( x - (int)( surface()->GetCharacterWidth( m_hSmallWeaponFont, ammo ) * 1.25f ), y );
							surface()->DrawUnicodeChar( ammo );
						}
						if ( rgHistory[i].iCount )
						{
							char count[32];
							Q_snprintf( count, sizeof( count ), "%i", rgHistory[i].iCount );
							surface()->DrawSetTextFont( m_hNumberFont );
							surface()->DrawSetTextPos( panelWide - (int)m_flTextInset, y );
							for ( const char *ch = count; *ch; ++ch ) surface()->DrawUnicodeChar( *ch );
						}
						break;
					}
#endif
					CHudTexture *ic = gWR.GetAmmoIconFromWeapon( rgHistory[i].iId );
					int		iWidth	= ic ? ic->Width() : 0;

					// Draw the pic
#ifdef HL2_CLIENT_DLL
					int ypos = panelTall - (int)( m_flHistoryGap * (i + 1) );
					int xpos = panelWide - iWidth - (int)m_flIconInset;
#else
					int ypos = ScreenHeight() - (HISTORY_PICKUP_PICK_HEIGHT + (m_iHistoryGap * i));
					int xpos = ScreenWidth() - ( iWidth + ITEM_GUTTER_SIZE );
#endif

					 // weapon isn't loaded yet so just don't draw the pic
					int iconHeight = 0;
					if ( ic  )   
					{ 
						// the dll has to make sure it has sent info the weapons you need
						ic->DrawSelf( xpos, ypos, clr );
						iconHeight = ic->Height();
					}

					//Offset the number to sit properly next to the icon
					ypos -= ( surface()->GetFontTall( m_hNumberFont ) - iconHeight ) / 2;

					vgui::surface()->DrawSetTextFont( m_hNumberFont );
					vgui::surface()->DrawSetTextColor( clr );
#ifdef HL2_CLIENT_DLL
					vgui::surface()->DrawSetTextPos( panelWide - (int)m_flTextInset, ypos );
#else
					vgui::surface()->DrawSetTextPos( ScreenWidth() - ( ITEM_GUTTER_SIZE * 0.85f ), ypos );
#endif

					if ( rgHistory[i].iCount )
					{
						char sz[ 32 ];
						int len = Q_snprintf( sz, sizeof( sz ), "%i", rgHistory[i].iCount );
					
						for ( int ch = 0; ch < len; ch++ )
						{
							char c = sz[ ch ];
							vgui::surface()->DrawUnicodeChar( c );
						}
					} 
				}
				break;
			case HISTSLOT_WEAP:
				{
					C_BaseCombatWeapon *pWeapon = rgHistory[i].m_hWeapon;
					if ( !pWeapon )
						continue;

					if ( !pWeapon->HasAmmo() )
					{
						// if the weapon doesn't have ammo, display it as red
						clr = gHUD.m_clrCaution;	
						clr[3] = min( scale, 255 );
					}

#ifdef HL2_CLIENT_DLL
					KeyValues *iconInfo = m_pWeaponIcons->FindKey( pWeapon->GetWpnData().szClassName );
					const char *glyph = iconInfo ? iconInfo->GetString( "icon", "" ) : "";
					const int ypos = panelTall - (int)( m_flHistoryGap * (i + 1) );
					if ( glyph[0] )
					{
						const wchar_t symbol = (unsigned char)glyph[0];
						const int xpos = panelWide - surface()->GetCharacterWidth( m_hWeaponFont, symbol ) - (int)m_flIconInset;
						surface()->DrawSetTextFont( m_hWeaponFont );
						surface()->DrawSetTextColor( clr );
						surface()->DrawSetTextPos( xpos, ypos );
						surface()->DrawUnicodeChar( symbol );
					}
					else if ( pWeapon->GetSpriteInactive() )
					{
						const CHudTexture *icon = pWeapon->GetSpriteInactive();
						icon->DrawSelf( panelWide - icon->Width() - (int)m_flIconInset, ypos, clr );
					}
#else
					if ( pWeapon->GetSpriteInactive() )
					{
						int ypos = ScreenHeight() - (HISTORY_PICKUP_PICK_HEIGHT + (m_iHistoryGap * i));
						int xpos = ScreenWidth() - pWeapon->GetSpriteInactive()->Width();
						pWeapon->GetSpriteInactive()->DrawSelf( xpos, ypos, clr );
					}
#endif
				}
				break;
			case HISTSLOT_ITEM:
				{
					if ( !rgHistory[i].iId )
						continue;

					CHudTexture *ic = rgHistory[i].icon;
					if ( !ic )
						continue;
#ifdef HL2_CLIENT_DLL
					const char *iconName = ic->szShortName;
					const wchar_t itemGlyph = !Q_stricmp( iconName, "item_battery" ) ? L'*' :
						!Q_stricmp( iconName, "item_healthkit" ) ? L'+' : 0;
					if ( itemGlyph )
					{
						surface()->DrawSetTextFont( m_hWeaponFont );
						surface()->DrawSetTextColor( clr );
						surface()->DrawSetTextPos( panelWide - surface()->GetCharacterWidth( m_hWeaponFont, itemGlyph ) - (int)m_flIconInset, panelTall - (int)( m_flHistoryGap * (i + 1) ) );
						surface()->DrawUnicodeChar( itemGlyph );
						break;
					}
#endif

#ifdef HL2_CLIENT_DLL
					int ypos = panelTall - (int)( m_flHistoryGap * (i + 1) );
					int xpos = panelWide - ic->Width() - (int)m_flIconInset;
#else
					int ypos = ScreenHeight() - (HISTORY_PICKUP_PICK_HEIGHT + (m_iHistoryGap * i));
					int xpos = ScreenWidth() - ic->Width() - 10;
#endif
					ic->DrawSelf( xpos, ypos, clr );
				}
				break;
			default:
				{
					// Unknown history type???!!!
					Assert( 0 );
				}
				break;
			}
		}
	}
}


