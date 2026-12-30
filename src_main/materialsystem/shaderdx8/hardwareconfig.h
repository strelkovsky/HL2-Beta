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
#include "IHardwareConfigInternal.h"


struct ShaderDeviceInfo_t;

enum
{
	MAXUSERCLIPPLANES = 6,
	MAX_NUM_LIGHTS = 2,
	VERTEX_SHADER_MODEL = 42,
};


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
	bool m_bDeviceOk;
	int m_DeviceSupportsCreateQuery;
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

//-----------------------------------------------------------------------------
// Implementation of IMaterialSystemHardwareConfig
//-----------------------------------------------------------------------------
class CHardwareConfig : public IHardwareConfigInternal
{
public:
	CHardwareConfig();

	// Methods of IMaterialSystemHardwareConfig
	virtual bool HasAlphaBuffer() const;
	virtual bool HasStencilBuffer() const;
	virtual bool HasARBMultitexture() const;
	virtual bool HasNVRegisterCombiners() const;
	virtual bool HasTextureEnvCombine() const;
	virtual int	 GetFrameBufferColorDepth() const;
	virtual int  GetNumTextureUnits() const;
	virtual bool HasIteratorsPerTextureUnit() const;
	virtual bool HasSetDeviceGammaRamp() const;
	virtual bool SupportsCompressedTextures() const;
	virtual bool SupportsVertexAndPixelShaders() const;
	virtual bool SupportsPixelShaders_1_4() const;
	virtual bool SupportsPixelShaders_2_0() const;
	virtual bool SupportsVertexShaders_2_0() const;
	virtual bool SupportsPartialTextureDownload() const;
	virtual bool SupportsStateSnapshotting() const;
	virtual int MaximumAnisotropicLevel() const;
	virtual int  MaxTextureWidth() const;
	virtual int  MaxTextureHeight() const;
	virtual int	 TextureMemorySize() const;
	virtual bool SupportsOverbright() const;
	virtual bool SupportsCubeMaps() const;
	virtual bool SupportsMipmappedCubemaps() const;
	virtual bool SupportsNonPow2Textures() const;
	virtual int  GetNumTextureStages() const;
	virtual int	 NumVertexShaderConstants() const;
	virtual int	 NumPixelShaderConstants() const;
	virtual int	MaxNumLights() const;
	virtual bool SupportsHardwareLighting() const;
	virtual int	 MaxBlendMatrices() const;
	virtual int	 MaxBlendMatrixIndices() const;
	virtual int	 MaxTextureAspectRatio() const;
	virtual int	 MaxVertexShaderBlendMatrices() const;
	virtual int MaxUserClipPlanes() const;
	virtual bool UseFastClipping() const;
	virtual bool UseFastZReject() const;
	virtual int	 GetDXSupportLevel() const;
	virtual const char *GetShaderDLLName() const;
	virtual bool ReadPixelsFromFrontBuffer() const;
	virtual bool PreferDynamicTextures() const;
	virtual bool SupportsHDR() const;
	virtual bool HasProjectedBumpEnv() const;
	virtual bool SupportsSpheremapping() const;
	virtual bool NeedsAAClamp() const;
	virtual bool HasFastZReject() const;
	virtual bool NeedsATICentroidHack() const;
	virtual bool SupportsPixelShaders_2_b() const;
	virtual const char *GetHWSpecificShaderDLLName() const;

	void SetupHardwareCaps( const ShaderDeviceInfo_t& mode, const HardwareCaps_t &actualCaps );
	void SetupHardwareCaps( int nDXLevel, const HardwareCaps_t &actualCaps );
	HardwareCaps_t& ActualCapsForEdit() { return m_ActualCaps; }
	HardwareCaps_t& CapsForEdit() { return m_Caps; }
	const HardwareCaps_t& ActualCaps() const { return m_ActualCaps; }
	const HardwareCaps_t& Caps() const { return m_Caps; }

private:
	void ForceCapsToDXLevel( HardwareCaps_t *pCaps, int nDxLevel, const HardwareCaps_t &actualCaps );

	HardwareCaps_t m_Caps;
	HardwareCaps_t m_ActualCaps;
};

extern CHardwareConfig *g_pHardwareConfig;

#endif // HARDWARECONFIG_H
