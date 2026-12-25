//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#ifndef SPRITETRAIL_H
#define SPRITETRAIL_H
#ifdef _WIN32
#pragma once
#endif

#include "Sprite.h"

#if defined( CLIENT_DLL )
#define CSpriteTrail C_SpriteTrail

typedef	struct
{
	Vector	screenPos;
	float dieTime, variance, texCoord;
} trailPoint_t;

#endif

class CSpriteTrail : public CSprite
{
	DECLARE_CLASS( CSpriteTrail, CSprite );

public:

	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

// Client only code
#if defined( CLIENT_DLL )

	void	UpdateTrail( void );
	int		DrawModel( int flags );
	
	Vector const &GetRenderOrigin( void );
	bool		ShouldDraw( void );

	CUtlVector< trailPoint_t >	m_vecSteps;
	float						m_flUpdateTime;

#endif	//CLIENT_DLL

// Server only code
#if !defined( CLIENT_DLL )

	static CSpriteTrail *SpriteTrailCreate( const char *pSpriteName, const Vector &origin, bool animate );

#endif	//CLIENT_DLL == false

	CSpriteTrail( void );

	void SetLifeTime( float time ) { m_flLifeTime = time; }

	void SetSkybox( const Vector &origin, float scale )
	{
		m_vecSkyboxOrigin = origin;
		m_flSkyboxScale = scale > 0.0f ? scale : 1.0f;
	}
#ifndef CLIENT_DLL
	DECLARE_DATADESC();
#endif
	void SetStartWidth( float value ) { m_flStartWidth = value; }
	void SetEndWidth( float value ) { m_flEndWidth = value; }
	void SetStartWidthVariance( float value ) { m_flStartWidthVariance = value; }
	void SetTextureResolution( float value ) { m_flTextureResolution = value; }
	void SetMinFadeLength( float value ) { m_flMinFadeLength = value; }
protected:
	CNetworkVector( m_vecSkyboxOrigin );
	CNetworkVar( float, m_flStartWidth );
	CNetworkVar( float, m_flEndWidth );
	CNetworkVar( float, m_flStartWidthVariance );
	CNetworkVar( float, m_flTextureResolution );
	CNetworkVar( float, m_flMinFadeLength );
	CNetworkVar( float, m_flSkyboxScale );


	CNetworkVar( float, m_flLifeTime );	// Amount of time before a new trail segment fades away
};

#endif // SPRITETRAIL_H
