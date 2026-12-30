//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//
//===========================================================================//

#ifndef HARDWARECONFIG_H
#define HARDWARECONFIG_H

#ifdef _WIN32
#pragma once
#endif


#include "materialsystem/imaterialsystem.h"
#include "fogcompat.h"


//-----------------------------------------------------------------------------
// Hardware caps structures
//-----------------------------------------------------------------------------
enum CompressedTextureState_t
{
	COMPRESSED_TEXTURES_ON,
	COMPRESSED_TEXTURES_OFF,
	COMPRESSED_TEXTURES_NOT_INITIALIZED
};

struct HardwareCaps_t : public MaterialAdapterInfo_t
{
	// NOTE: The difference between texture units and texture stages
	// is that texture units represents the number of simultaneous textures
	// if there's more stages than units, it usually is because there's
	// some sort of emulation of extra hardware features going on.
	int  m_NumTextureUnits;
	int  m_NumTextureStages;
	bool m_HasSetDeviceGammaRamp;
	bool m_SupportsVertexShaders;
	bool m_SupportsVertexShaders_2_0;
	bool m_SupportsPixelShaders;
	bool m_SupportsPixelShaders_1_4;
	bool m_SupportsPixelShaders_2_0;
	bool m_SupportsPixelShaders_2_b;
	CompressedTextureState_t m_SupportsCompressedTextures;
	bool m_bSupportsAnisotropicFiltering;
	bool m_bSupportsMagAnisotropicFiltering;
	int	 m_nMaxAnisotropy;
	int  m_MaxTextureWidth;
	int  m_MaxTextureHeight;
	int	 m_MaxTextureAspectRatio;
	int  m_MaxPrimitiveCount;
	bool m_ZBiasSupported;
	bool m_SlopeScaledDepthBiasSupported;
	bool m_SupportsMipmapping;
	bool m_SupportsOverbright;
	bool m_SupportsCubeMaps;
	int  m_NumPixelShaderConstants;
	int  m_NumVertexShaderConstants;
	int  m_TextureMemorySize;
	int  m_MaxNumLights;
	bool m_SupportsHardwareLighting;
	int  m_MaxBlendMatrices;
	int  m_MaxBlendMatrixIndices;
	int	 m_MaxVertexShaderBlendMatrices;
	bool m_SupportsMipmappedCubemaps;
	bool m_SupportsNonPow2Textures;
	bool m_PreferDynamicTextures;
	bool m_HasProjectedBumpEnv;
	int m_MaxUserClipPlanes;
	// GR
	bool m_SupportsSRGB;
	FogColorCaps_t m_FogColorCaps;
	bool m_SupportsFatTextures;
	bool m_SupportsHDR;
	bool m_bSupportsSpheremapping;
	char m_pShaderDLL[32];
	bool m_bFastZReject;
	bool m_UseFastClipping : 1;
	bool m_bNeedsATICentroidHack : 1;
	bool m_bDisableShaderOptimizations : 1;
};

#endif // HARDWARECONFIG_H
