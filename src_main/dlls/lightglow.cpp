//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "baseentity.h"
#include "sendproxy.h"


class CLightGlow : public CBaseEntity
{
public:
	DECLARE_CLASS( CLightGlow, CBaseEntity );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

					CLightGlow();
					
	virtual void	Activate();
	// Like Orange Box, transmit model-less lights independently of the
	// player's PVS. The client culls the overlay at its current position.
	bool ShouldTransmit( const edict_t *, const void *, int ) override { return true; }


public:
	CNetworkVar( int, m_Size ); // Legacy maps and saved games.
	CNetworkVar( int, m_nHorizontalSize );
	CNetworkVar( int, m_nVerticalSize );
	CNetworkVar( int, m_nMinDist );
	CNetworkVar( int, m_nMaxDist );
	CNetworkVar( int, m_nOuterMaxDist );
	CNetworkVar( float, m_flGlowProxySize );
};


LINK_ENTITY_TO_CLASS( env_lightglow, CLightGlow );

IMPLEMENT_SERVERCLASS_ST_NOBASE( CLightGlow, DT_LightGlow )
	SendPropInt( SENDINFO(m_clrRender), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt ),
	SendPropInt( SENDINFO(m_Size), 9, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_nHorizontalSize), 16, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_nVerticalSize), 16, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_nMinDist), 16, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_nMaxDist), 16, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO(m_nOuterMaxDist), 16, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO(m_flGlowProxySize), 6, SPROP_ROUNDUP, 0.0f, 64.0f ),
	SendPropInt( SENDINFO_NAME(m_spawnflags, glowflags), 8, SPROP_UNSIGNED ),
	SendPropQAngles( SENDINFO(m_angRotation), 13, 0 ),
	SendPropVector(SENDINFO(m_vecOrigin), -1,  SPROP_COORD ),
	SendPropEHandle (SENDINFO_NAME(m_hMoveParent, moveparent)),
END_SEND_TABLE()


BEGIN_DATADESC( CLightGlow )

	DEFINE_KEYFIELD( CLightGlow, m_Size,		FIELD_INTEGER,	"GlowSize" ),

	DEFINE_KEYFIELD( CLightGlow, m_nHorizontalSize, FIELD_INTEGER, "HorizontalGlowSize" ),
	DEFINE_KEYFIELD( CLightGlow, m_nVerticalSize, FIELD_INTEGER, "VerticalGlowSize" ),
	DEFINE_KEYFIELD( CLightGlow, m_nMinDist, FIELD_INTEGER, "MinDist" ),
	DEFINE_KEYFIELD( CLightGlow, m_nMaxDist, FIELD_INTEGER, "MaxDist" ),
	DEFINE_KEYFIELD( CLightGlow, m_nOuterMaxDist, FIELD_INTEGER, "OuterMaxDist" ),
	DEFINE_KEYFIELD( CLightGlow, m_flGlowProxySize, FIELD_FLOAT, "GlowProxySize" ),

END_DATADESC()


CLightGlow::CLightGlow()
{
	m_Size = 10;
	m_flGlowProxySize = 2.0f;
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
}


void CLightGlow::Activate()
{
	BaseClass::Activate();
	
	NetworkStateChanged();
}
