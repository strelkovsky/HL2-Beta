//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Game-specific impact effect hooks
//
//=============================================================================
#include "cbase.h"
#include "fx_impact.h"
#include "fx.h"
#include "clientsideeffects.h"
#include "fx_quad.h"

static void AirboatGunImpactCallback( const CEffectData &data )
{
	trace_t tr;
	Vector origin, start, dir;
	int material, damage, hitbox, index;
	ParseImpactData( data, &origin, &start, &dir, &material, &damage, &hitbox, &index );
	if ( !ClientEntityList().GetEnt( index ) ||
		!Impact( origin, start, material, damage, hitbox, index, tr, false ) )
		return;
	FX_MetalSpark( origin, tr.plane.normal, 2 );
	FX_AddQuad( origin, tr.plane.normal, random->RandomFloat( 16, 32 ), random->RandomFloat( 32, 48 ),
		0.75f, 1, 0, 0.4f, random->RandomInt( 0, 360 ), 0, Vector( 1, 1, 1 ), 0.05f,
		"effects/combinemuzzle2_nocull", FXQUAD_BIAS_SCALE | FXQUAD_BIAS_ALPHA );
}
DECLARE_CLIENT_EFFECT( "AirboatGunImpact", AirboatGunImpactCallback );


//-----------------------------------------------------------------------------
// Purpose: Handle jeep impacts
//-----------------------------------------------------------------------------
void ImpactJeepCallback( const CEffectData &data )
{
	trace_t tr;
	Vector vecOrigin, vecStart, vecShotDir;
	int iMaterial, iDamageType, iHitbox, iEntIndex;
	ParseImpactData( data, &vecOrigin, &vecStart, &vecShotDir, &iMaterial, &iDamageType, &iHitbox, &iEntIndex );

	// If we hit, perform our custom effects and play the sound
	if ( Impact( vecOrigin, vecStart, iMaterial, iDamageType, iHitbox, iEntIndex, tr ) )
	{
		// Check for custom effects based on the Decal index
		PerformCustomEffects( vecOrigin, tr, vecShotDir, iMaterial, 2 );
		PlayImpactSound( tr );
	}
}

DECLARE_CLIENT_EFFECT( "ImpactJeep", ImpactJeepCallback );


//-----------------------------------------------------------------------------
// Purpose: Handle gauss impacts
//-----------------------------------------------------------------------------
void ImpactGaussCallback( const CEffectData &data )
{
	trace_t tr;
	Vector vecOrigin, vecStart, vecShotDir;
	int iMaterial, iDamageType, iHitbox, iEntIndex;
	ParseImpactData( data, &vecOrigin, &vecStart, &vecShotDir, &iMaterial, &iDamageType, &iHitbox, &iEntIndex );

	// If we hit, perform our custom effects and play the sound
	if ( Impact( vecOrigin, vecStart, iMaterial, iDamageType, iHitbox, iEntIndex, tr ) )
	{
		// Check for custom effects based on the Decal index
		PerformCustomEffects( vecOrigin, tr, vecShotDir, iMaterial, 2 );
		PlayImpactSound( tr );
	}
}

DECLARE_CLIENT_EFFECT( "ImpactGauss", ImpactGaussCallback );

//-----------------------------------------------------------------------------
// Purpose: Handle weapon impacts
//-----------------------------------------------------------------------------
void ImpactCallback( const CEffectData &data )
{
	trace_t tr;
	Vector vecOrigin, vecStart, vecShotDir;
	int iMaterial, iDamageType, iHitbox, iEntIndex;
	ParseImpactData( data, &vecOrigin, &vecStart, &vecShotDir, &iMaterial, &iDamageType, &iHitbox, &iEntIndex );

	// If we hit, perform our custom effects and play the sound
	if ( Impact( vecOrigin, vecStart, iMaterial, iDamageType, iHitbox, iEntIndex, tr ) )
	{
		// Check for custom effects based on the Decal index
		PerformCustomEffects( vecOrigin, tr, vecShotDir, iMaterial, 1.0 );
		PlayImpactSound( tr );
	}
}

DECLARE_CLIENT_EFFECT( "Impact", ImpactCallback );
