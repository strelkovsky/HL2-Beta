//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "SpriteTrail.h"

#define	MAX_SPRITE_TRAIL_POINTS	32

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CSpriteTrail::CSpriteTrail( void )
{
	m_vecSkyboxOrigin.Init();
	m_flSkyboxScale = 1.0f;
	m_flStartWidth = m_flEndWidth = m_flStartWidthVariance = 0.0f;
	m_flTextureResolution = m_flMinFadeLength = 0.0f;
#if defined( CLIENT_DLL )
	m_vecSteps.EnsureCapacity( MAX_SPRITE_TRAIL_POINTS );
#endif
}

#if defined( CLIENT_DLL )

#include "clientsideeffects.h"
#include "materialsystem/IMaterialSystem.h"
#include "materialsystem/IMesh.h"
#include "VMatrix.h"
#include "view.h"
#include "beamdraw.h"
#include "enginesprite.h"

// Keep points in world units so crossing the 3D sky boundary does not
// connect two incompatible coordinate spaces with a streak.
void CSpriteTrail::UpdateTrail()
{
	while ( m_vecSteps.Count() && m_vecSteps[0].dieTime <= gpGlobals->curtime )
		m_vecSteps.Remove( 0 );

	if ( m_flUpdateTime > gpGlobals->curtime || m_flLifeTime <= 0.0f )
		return;

	const float scale = m_flSkyboxScale > 0.0f ? m_flSkyboxScale : 1.0f;
	trailPoint_t point;
	point.screenPos = ( GetRenderOrigin() - m_vecSkyboxOrigin.Get() ) * scale;
	point.dieTime = gpGlobals->curtime + m_flLifeTime;
	point.texCoord = 0;
	if ( m_vecSteps.Count() )
	{
		const trailPoint_t &last = m_vecSteps[m_vecSteps.Count()-1];
		float distance = (point.screenPos - last.screenPos).Length();
		if ( distance < 2.0f * scale )
			return;
		point.texCoord = last.texCoord + distance * m_flTextureResolution;
	}
	point.variance = m_flStartWidthVariance > 0.0f ?
		random->RandomFloat( -m_flStartWidthVariance, m_flStartWidthVariance ) : 0.0f;
	if ( m_vecSteps.Count() >= MAX_SPRITE_TRAIL_POINTS )
		m_vecSteps.Remove( 0 );
	m_vecSteps.AddToTail( point );
	m_flUpdateTime = gpGlobals->curtime + m_flLifeTime / MAX_SPRITE_TRAIL_POINTS;
}

extern CEngineSprite *Draw_SetSpriteTexture( const model_t *pSpriteModel, int frame, int rendermode );

int CSpriteTrail::DrawModel( int flags )
{
	UpdateTrail();
	if ( m_vecSteps.Count() < 2 || m_flLifeTime <= 0.0f )
		return 1;

	CEngineSprite *sprite = Draw_SetSpriteTexture( GetModel(), m_flFrame, m_nRenderMode );
	if ( !sprite )
		return 0;

	const float scale = m_flSkyboxScale > 0.0f ? m_flSkyboxScale : 1.0f;
	const float width = m_flStartWidth > 0.0f ? m_flStartWidth.Get() : GetRenderScale();
	const Vector head = ( GetRenderOrigin() - m_vecSkyboxOrigin.Get() ) * scale;
	const float gap = (head - m_vecSteps[m_vecSteps.Count()-1].screenPos).Length();
	const int count = m_vecSteps.Count() + (gap > 0.01f ? 1 : 0);
	CBeamSegDraw draw;
	draw.Start( count, sprite->GetMaterial() );
	float distance = 0;
	for ( int i = 0; i < count; ++i )
	{
		trailPoint_t point;
		if ( i < m_vecSteps.Count() )
			point = m_vecSteps[i];
		else
		{
			point.screenPos = head;
			point.variance = 0.0f;
			point.texCoord = m_vecSteps[m_vecSteps.Count()-1].texCoord + gap * m_flTextureResolution;
			point.dieTime = gpGlobals->curtime + m_flLifeTime;
		}
		if ( i )
			distance += ( point.screenPos - m_vecSteps[i-1].screenPos ).Length();
		const float life = clamp( (point.dieTime - gpGlobals->curtime) / m_flLifeTime, 0.0f, 1.0f );
		float fade = m_flMinFadeLength > 0 ? min( distance / m_flMinFadeLength, 1.0f ) : 1.0f;
		CBeamSeg seg;
		seg.m_vPos = point.screenPos / scale + m_vecSkyboxOrigin.Get();
		seg.m_vColor.Init( m_clrRender->r / 255.0f, m_clrRender->g / 255.0f, m_clrRender->b / 255.0f );
		seg.m_flAlpha = (m_clrRender->a / 255.0f) * life * fade;
		seg.m_flWidth = max( 0.0f, width * life + m_flEndWidth * (1.0f - life) + point.variance ) / scale;
		seg.m_flTexCoord = point.texCoord;
		draw.NextSeg( &seg );
	}
	draw.End();
	return 1;
}

Vector const &CSpriteTrail::GetRenderOrigin( void )
{
	static Vector vOrigin;
	vOrigin = GetAbsOrigin();

	if ( m_hAttachedToEntity )
	{
		C_BaseEntity *ent = m_hAttachedToEntity->GetBaseEntity();
		if ( ent )
		{
			QAngle dummyAngles;
			if ( !m_nAttachment || !ent->GetAttachment( m_nAttachment, vOrigin, dummyAngles ) )
				vOrigin = ent->GetAbsOrigin();
		}
	}

	return vOrigin;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CSpriteTrail::ShouldDraw( void )
{
	return true;
}

#endif	//CLIENT_DLL

LINK_ENTITY_TO_CLASS( env_spritetrail, CSpriteTrail );

IMPLEMENT_NETWORKCLASS_ALIASED( SpriteTrail, DT_SpriteTrail );

#ifndef CLIENT_DLL
BEGIN_DATADESC( CSpriteTrail )
	DEFINE_FIELD( CSpriteTrail, m_vecSkyboxOrigin, FIELD_VECTOR ),
	DEFINE_FIELD( CSpriteTrail, m_flStartWidth, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flEndWidth, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flStartWidthVariance, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flTextureResolution, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flMinFadeLength, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flSkyboxScale, FIELD_FLOAT ),
	DEFINE_FIELD( CSpriteTrail, m_flLifeTime, FIELD_FLOAT ),
END_DATADESC()
#endif

BEGIN_NETWORK_TABLE( CSpriteTrail, DT_SpriteTrail )
#ifdef CLIENT_DLL
	RecvPropVector( RECVINFO(m_vecSkyboxOrigin) ),
	RecvPropFloat( RECVINFO(m_flStartWidth) ),
	RecvPropFloat( RECVINFO(m_flEndWidth) ),
	RecvPropFloat( RECVINFO(m_flStartWidthVariance) ),
	RecvPropFloat( RECVINFO(m_flTextureResolution) ),
	RecvPropFloat( RECVINFO(m_flMinFadeLength) ),
	RecvPropFloat( RECVINFO(m_flSkyboxScale) ),
#else
	SendPropVector( SENDINFO(m_vecSkyboxOrigin), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flStartWidth), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flEndWidth), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flStartWidthVariance), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flTextureResolution), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flMinFadeLength), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO(m_flSkyboxScale), 0, SPROP_NOSCALE ),
#endif
#if !defined( CLIENT_DLL )
	SendPropFloat( SENDINFO(m_flLifeTime),		0,	SPROP_NOSCALE ),
#else
	RecvPropFloat( RECVINFO(m_flLifeTime)),
#endif
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CSpriteTrail )
END_PREDICTION_DATA()

#if !defined( CLIENT_DLL )

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pSpriteName - 
//			&origin - 
//			animate - 
// Output : CSpriteTrail
//-----------------------------------------------------------------------------
CSpriteTrail *CSpriteTrail::SpriteTrailCreate( const char *pSpriteName, const Vector &origin, bool animate )
{
	CSpriteTrail *pSprite = CREATE_ENTITY( CSpriteTrail, "env_spritetrail" );

	pSprite->SpriteInit( pSpriteName, origin );
	pSprite->SetSolid( SOLID_NONE );
	pSprite->SetMoveType( MOVETYPE_NOCLIP );
	
	UTIL_SetSize( pSprite, vec3_origin, vec3_origin );

	if ( animate )
		pSprite->TurnOn();

	return pSprite;
}

#endif	//CLIENT_DLL == false
