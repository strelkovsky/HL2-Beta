//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================
#include "cbase.h"
#include "glow_overlay.h"


#include "view.h"

// Local lights have their own dimensions and falloff. The sun overlay
// still supplies the original behaviour for legacy GlowSize entities.
class C_LightGlowOverlay : public CGlowOverlay
{
public:
	bool m_bLegacy;
	bool m_bOneSided = false;
	Vector m_vecForward;
	int m_nMinDist, m_nMaxDist, m_nOuterMaxDist;

	void Draw() override
	{
		if ( engine->IsBoxVisible( m_vPos, m_vPos ) )
			CGlowOverlay::Draw();
	}

	static float DistanceFade( float distance, float start, float end )
	{
		if ( start == end )
			return distance >= end ? 1.0f : 0.0f;
		return clamp( ( distance - start ) / ( end - start ), 0.0f, 1.0f );
	}

	void CalcSpriteColorAndSize( float dot, CGlowSprite *sprite, float *width, float *height, Vector *color ) override
	{
		if ( m_bLegacy )
		{
			CGlowOverlay::CalcSpriteColorAndSize( dot, sprite, width, height, color );
			return;
		}

		*width = sprite->m_flHorzSize;
		*height = sprite->m_flVertSize;
		const Vector toViewer = CurrentViewOrigin() - m_vPos;
		if ( m_bOneSided && DotProduct( toViewer, m_vecForward ) < 0.0f )
		{
			color->Init();
			return;
		}

		const float distance = toViewer.Length();
		float fade;
		if ( m_nOuterMaxDist > m_nMaxDist && distance > m_nMaxDist )
			fade = 1.0f - DistanceFade( distance, m_nMaxDist, m_nOuterMaxDist );
		else
			fade = DistanceFade( distance, m_nMinDist, m_nMaxDist );

		*color = sprite->m_vColor * fade * m_flGlowObstructionScale;
	}
};

class C_LightGlow : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_LightGlow, C_BaseEntity );
	DECLARE_CLIENTCLASS();

	void OnDataChanged( DataUpdateType_t updateType ) override;
	void Simulate() override;

	int m_Size;
	int m_nHorizontalSize, m_nVerticalSize;
	int m_nMinDist, m_nMaxDist, m_nOuterMaxDist;
	int m_nGlowFlags;
	float m_flGlowProxySize;
	C_LightGlowOverlay m_Glow;
};

IMPLEMENT_CLIENTCLASS_DT_NOBASE( C_LightGlow, DT_LightGlow, CLightGlow )
	RecvPropInt( RECVINFO(m_clrRender), 0, RecvProxy_IntToColor32 ),
	RecvPropInt( RECVINFO( m_Size ) ),
	RecvPropInt( RECVINFO( m_nHorizontalSize ) ),
	RecvPropInt( RECVINFO( m_nVerticalSize ) ),
	RecvPropInt( RECVINFO( m_nMinDist ) ),
	RecvPropInt( RECVINFO( m_nMaxDist ) ),
	RecvPropInt( RECVINFO( m_nOuterMaxDist ) ),
	RecvPropFloat( RECVINFO( m_flGlowProxySize ) ),
	RecvPropInt( RECVINFO_NAME( m_nGlowFlags, glowflags ) ),
	RecvPropQAngles( RECVINFO_NAME( m_angNetworkAngles, m_angRotation ) ),
	RecvPropVector( RECVINFO_NAME( m_vecNetworkOrigin, m_vecOrigin ) ),
	RecvPropInt( RECVINFO_NAME(m_hNetworkMoveParent, moveparent), 0, RecvProxy_IntToMoveParent ),
END_RECV_TABLE()

void C_LightGlow::Simulate()
{
	BaseClass::Simulate();
	m_Glow.m_vPos = GetAbsOrigin();
	if ( m_Glow.m_bOneSided )
		AngleVectors( GetAbsAngles(), &m_Glow.m_vecForward );
}

void C_LightGlow::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );
	m_Glow.m_vPos = GetAbsOrigin();
	m_Glow.m_bLegacy = ( m_nHorizontalSize == 0 && m_nVerticalSize == 0 );
	const int SF_LIGHTGLOW_DIRECTIONAL = ( 1 << 0 );
	m_Glow.m_bOneSided = ( m_nGlowFlags & SF_LIGHTGLOW_DIRECTIONAL ) != 0;
	AngleVectors( GetAbsAngles(), &m_Glow.m_vecForward );
	m_Glow.m_nMinDist = m_nMinDist;
	m_Glow.m_nMaxDist = m_nMaxDist;
	m_Glow.m_nOuterMaxDist = m_nOuterMaxDist;
	m_Glow.m_flProxyRadius = m_flGlowProxySize > 0.0f ? m_flGlowProxySize : 2.0f;

	CGlowSprite *sprites = m_Glow.m_Sprites;
	sprites[0].m_vColor.Init( m_clrRender->r / 255.0f, m_clrRender->g / 255.0f, m_clrRender->b / 255.0f );
	if ( m_Glow.m_bLegacy )
	{
		m_Glow.m_nSprites = 2;
		sprites[0].m_flHorzSize = sprites[0].m_flVertSize = m_Size / 100.0f;
		sprites[1].m_flHorzSize = sprites[1].m_flVertSize = m_Size / 200.0f;
		sprites[1].m_vColor = sprites[0].m_vColor;
	}
	else
	{
		m_Glow.m_nSprites = 1;
		sprites[0].m_flHorzSize = (float)m_nHorizontalSize;
		sprites[0].m_flVertSize = (float)m_nVerticalSize;
	}

	if ( updateType == DATA_UPDATE_CREATED )
		m_Glow.Activate();
}
