//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//
//===========================================================================//

#include <windows.h>
#include "shaderdevicedx8.h"
#include "wmi.h"
#include "shadershadowdx8.h"
#include "vstdlib/icommandline.h"
#include "KeyValues.h"
#include "shaderapidx8_global.h"
#include "shaderapidx8.h"
#include "colorformatdx8.h"
#include "imeshdx8.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "vstdlib/strtools.h"

static CShaderDeviceMgrDx8 g_ShaderDeviceMgrDx8;
CShaderDeviceMgrDx8 *g_pShaderDeviceMgrDx8 = &g_ShaderDeviceMgrDx8;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderDeviceMgrDx8, IShaderDeviceMgr,
	SHADER_DEVICE_MGR_INTERFACE_VERSION, g_ShaderDeviceMgrDx8 )

CShaderDeviceMgrDx8::CShaderDeviceMgrDx8()
{
	m_pD3D = NULL;
}

bool CShaderDeviceMgrDx8::Connect( CreateInterfaceFn factory )
{
	if ( !BaseClass::Connect( factory ) )
		return false;

	m_pD3D = Direct3DCreate9(D3D_SDK_VERSION);
	if ( !m_pD3D )
	{
		Warning( "Failed to create D3D9!\n" );
		return false;
	}

	return true;
}

void CShaderDeviceMgrDx8::Disconnect()
{
	if ( m_pD3D )
	{
		m_pD3D->Release();
		m_pD3D = 0;
	}

	BaseClass::Disconnect();
}

int CShaderDeviceMgrDx8::GetAdapterCount() const
{
	const_cast<CShaderDeviceMgrDx8*>( this )->InitAdapterInfo();
	return m_Adapters.Count();
}

bool CShaderDeviceMgrDx8::SetAdapter( int nAdapter, int nAdapterFlags )
{
	if ( ( m_nAdapterFlags ^ nAdapterFlags ) & MATERIAL_INIT_REFERENCE_RASTERIZER )
		m_Adapters.RemoveAll();
	if ( nAdapter < 0 || ( m_pD3D && (UINT)nAdapter >= m_pD3D->GetAdapterCount() ) )
		nAdapter = 0;
	return BaseClass::SetAdapter( nAdapter, nAdapterFlags );
}

void CShaderDeviceMgrDx8::InitAdapterInfo()
{
	if ( m_Adapters.Count() )
		return;

	// Older ShaderApi022 clients create D3D directly without connecting the manager.
	IDirect3D9 *pD3D = m_pD3D ? m_pD3D : ::D3D();
	if ( !pD3D )
		return;

	int nCount = pD3D->GetAdapterCount();
	for( int i = 0; i < nCount; ++i )
	{
		int j = m_Adapters.AddToTail();
		AdapterInfo_t &info = m_Adapters[j];

		memset( &info.m_ActualCaps, 0, sizeof(info.m_ActualCaps) );
		info.m_ActualCaps.m_bDeviceOk = ComputeCapsFromD3D( &info.m_ActualCaps, i );
		if ( !info.m_ActualCaps.m_bDeviceOk )
			continue;

		ReadDXSupportLevels( info.m_ActualCaps );

		// Read dxsupport.cfg which has config overrides for particular cards.
		ReadHardwareCaps( info.m_ActualCaps, info.m_ActualCaps.m_nMaxDXSupportLevel );

		// What's in "-shader" overrides dxsupport.cfg
		const char *pShaderParam = CommandLine()->ParmValue( "-shader" );
		if ( pShaderParam )
		{
			Q_strncpy( info.m_ActualCaps.m_pShaderDLL, pShaderParam, sizeof( info.m_ActualCaps.m_pShaderDLL ) );
		}
	}
}


// SE2007 requires sRGB sampling of DXT1 as well as read/write support
// for the uncompressed texture format used by the renderer.
static bool SupportsSRGBFormats( IDirect3D *d3d, unsigned int adapter, D3DDEVTYPE deviceType )
{
	return d3d->CheckDeviceFormat( adapter, deviceType, D3DFMT_X8R8G8B8,
		D3DUSAGE_QUERY_SRGBREAD, D3DRTYPE_TEXTURE, D3DFMT_DXT1 ) == S_OK &&
		d3d->CheckDeviceFormat( adapter, deviceType, D3DFMT_X8R8G8B8,
		D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE,
		D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8 ) == S_OK;
}

// Integer HDR uses filtered 16-bit textures and our bloom targets use the
// same format as a render target. Check both device capabilities explicitly.
static bool SupportsIntegerHDRFormats( IDirect3D *d3d, unsigned int adapter, D3DDEVTYPE deviceType )
{
	return d3d->CheckDeviceFormat( adapter, deviceType, D3DFMT_X8R8G8B8,
		D3DUSAGE_QUERY_FILTER, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16 ) == S_OK &&
		d3d->CheckDeviceFormat( adapter, deviceType, D3DFMT_X8R8G8B8,
		D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16 ) == S_OK;
}


bool CShaderDeviceMgrDx8::ComputeCapsFromD3D( HardwareCaps_t *pCaps, int nAdapter )
{
	IDirect3D9 *pD3D = m_pD3D ? m_pD3D : ::D3D();
	D3DDEVTYPE deviceType = ( m_nAdapterFlags & MATERIAL_INIT_REFERENCE_RASTERIZER ) ? D3DDEVTYPE_REF : D3DDEVTYPE_HAL;
	D3DCAPS caps;
	D3DADAPTER_IDENTIFIER9 ident;
	HRESULT hr;

	// NOTE: When getting the caps, we want to be limited by the hardware
	// even if we're running with software T&L...
	hr = pD3D->GetDeviceCaps( nAdapter, deviceType, &caps );
	if ( FAILED( hr ) )
		return false;

	hr = pD3D->GetAdapterIdentifier( nAdapter, D3DENUM_WHQL_LEVEL, &ident );
	if ( FAILED( hr ) )
		return false;

	Q_strncpy( pCaps->m_pDriverName, ident.Description, MATERIAL_ADAPTER_NAME_LENGTH );
	pCaps->m_VendorID = ident.VendorId;
	pCaps->m_DeviceID = ident.DeviceId;
	pCaps->m_SubSysID = ident.SubSysId;
	pCaps->m_Revision = ident.Revision;

	pCaps->m_nDriverVersionHigh =  ident.DriverVersion.HighPart;
	pCaps->m_nDriverVersionLow = ident.DriverVersion.LowPart;

	pCaps->m_pShaderDLL[0] = 0;
	pCaps->m_TextureMemorySize = ( deviceType == D3DDEVTYPE_REF ) ?
		64 * 1024 * 1024 : ::GetVidMemBytes( ident.VendorId, ident.DeviceId );

	pCaps->m_NumTextureUnits = caps.MaxSimultaneousTextures;
	pCaps->m_NumTextureStages = caps.MaxTextureBlendStages;
	if (pCaps->m_NumTextureUnits > NUM_SIMULTANEOUS_TEXTURES)
		pCaps->m_NumTextureUnits = NUM_SIMULTANEOUS_TEXTURES;
	if (pCaps->m_NumTextureStages > NUM_TEXTURE_STAGES)
		pCaps->m_NumTextureStages = NUM_TEXTURE_STAGES;

	pCaps->m_PreferDynamicTextures = ( caps.Caps2 & D3DCAPS2_DYNAMICTEXTURES ) ? 1 : 0;

	pCaps->m_HasProjectedBumpEnv = ( caps.TextureCaps & D3DPTEXTURECAPS_NOPROJECTEDBUMPENV ) == 0;

	pCaps->m_HasSetDeviceGammaRamp = (caps.Caps2 & D3DCAPS2_CANCALIBRATEGAMMA) != 0;
	pCaps->m_SupportsVertexShaders = ((caps.VertexShaderVersion >> 8) & 0xFF) >= 1;
	pCaps->m_SupportsPixelShaders = ((caps.PixelShaderVersion >> 8) & 0xFF) >= 1;

#ifdef DX8_COMPATABILITY_MODE
	pCaps->m_SupportsPixelShaders_1_4 = false;
	pCaps->m_SupportsPixelShaders_2_0 = false;
	pCaps->m_SupportsPixelShaders_2_b = false;
	pCaps->m_SupportsVertexShaders_2_0 = false;
	pCaps->m_SupportsMipmappedCubemaps = false;
#else
	pCaps->m_SupportsPixelShaders_1_4 = (caps.PixelShaderVersion & 0xffff) >= 0x0104;
	pCaps->m_SupportsPixelShaders_2_0 = (caps.PixelShaderVersion & 0xffff) >= 0x0200;
	// Orange Box uses the extended instruction-slot count as its PS 2.0b test.
	pCaps->m_SupportsPixelShaders_2_b = pCaps->m_SupportsPixelShaders_2_0 && caps.PS20Caps.NumInstructionSlots >= 512;
	pCaps->m_SupportsVertexShaders_2_0 = ( caps.VertexShaderVersion & 0xffff ) >= 0x0200;
	pCaps->m_SupportsMipmappedCubemaps = ( caps.TextureCaps & D3DPTEXTURECAPS_MIPCUBEMAP ) ? true : false;
#endif
	if ( CommandLine()->CheckParm( "-nops2b" ) )
		pCaps->m_SupportsPixelShaders_2_b = false;

	if ( pD3D->CheckDeviceFormat( nAdapter, deviceType, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_DXT1 ) == D3D_OK &&
		 pD3D->CheckDeviceFormat( nAdapter, deviceType, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_DXT3 ) == D3D_OK &&
		 pD3D->CheckDeviceFormat( nAdapter, deviceType, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_DXT5 ) == D3D_OK )
		pCaps->m_SupportsCompressedTextures = COMPRESSED_TEXTURES_ON;
	else
		pCaps->m_SupportsCompressedTextures = COMPRESSED_TEXTURES_OFF;

	pCaps->m_bSupportsAnisotropicFiltering = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
	pCaps->m_bSupportsMagAnisotropicFiltering = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MAGFANISOTROPIC) != 0;
	pCaps->m_nMaxAnisotropy = pCaps->m_bSupportsAnisotropicFiltering ? max( 1, (int)caps.MaxAnisotropy ) : 1;

	pCaps->m_SupportsCubeMaps = ( caps.TextureCaps & D3DPTEXTURECAPS_CUBEMAP ) ? true : false;
	// POW2 clear means unrestricted NPOT support; CONDITIONAL is needed only
	// when the device otherwise requires power-of-two textures.
	pCaps->m_SupportsNonPow2Textures = !( caps.TextureCaps & D3DPTEXTURECAPS_POW2 ) ||
		( caps.TextureCaps & D3DPTEXTURECAPS_NONPOW2CONDITIONAL ) != 0;

	// VS 2.0 models need c42..c200 for 53 matrices and c201..c207
	// for material-specific constants. Keep the old cap on older devices.
	const int maxVertexConstants = static_cast<int>(caps.MaxVertexShaderConst);
	pCaps->m_NumVertexShaderConstants = pCaps->m_SupportsVertexShaders_2_0 && maxVertexConstants >= 208 ?
		min( maxVertexConstants, 256 ) : min( maxVertexConstants, 100 );

	if( pCaps->m_SupportsPixelShaders )
	{
		if( pCaps->m_SupportsPixelShaders_2_0 )
		{
			pCaps->m_NumPixelShaderConstants = 32;
		}
		else
		{
			pCaps->m_NumPixelShaderConstants = 8;
		}
	}
	else
	{
		pCaps->m_NumPixelShaderConstants = 0;
	}

	pCaps->m_SupportsHardwareLighting = (caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) != 0;
	pCaps->m_MaxNumLights = caps.MaxActiveLights;
	if (pCaps->m_MaxNumLights > MAX_NUM_LIGHTS)
		pCaps->m_MaxNumLights = MAX_NUM_LIGHTS;

	pCaps->m_MaxTextureWidth = caps.MaxTextureWidth;
	pCaps->m_MaxTextureHeight = caps.MaxTextureHeight;
	pCaps->m_MaxTextureAspectRatio = caps.MaxTextureAspectRatio;
	if (pCaps->m_MaxTextureAspectRatio == 0)
		pCaps->m_MaxTextureAspectRatio = max( pCaps->m_MaxTextureWidth, pCaps->m_MaxTextureHeight);
	pCaps->m_MaxPrimitiveCount = caps.MaxPrimitiveCount;
	pCaps->m_MaxBlendMatrices = caps.MaxVertexBlendMatrices;
	pCaps->m_MaxBlendMatrixIndices = caps.MaxVertexBlendMatrixIndex;

	const int paletteLimit = pCaps->m_SupportsVertexShaders_2_0 && pCaps->m_NumVertexShaderConstants >= 208 ? NUM_MODEL_TRANSFORMS : 16;
	pCaps->m_MaxVertexShaderBlendMatrices = max( 0, (pCaps->m_NumVertexShaderConstants - VERTEX_SHADER_MODEL) / 3 );
	if (pCaps->m_MaxVertexShaderBlendMatrices > paletteLimit)
		pCaps->m_MaxVertexShaderBlendMatrices = paletteLimit;

	bool addSupported = (caps.TextureOpCaps & D3DTEXOPCAPS_ADD) != 0;
	bool modSupported = (caps.TextureOpCaps & D3DTEXOPCAPS_MODULATE2X) != 0;

	// FIXME: What's the default value for this?
	pCaps->m_bFastZReject = false;

	pCaps->m_bNeedsATICentroidHack = false;
	pCaps->m_bDisableShaderOptimizations = false;

	pCaps->m_SupportsMipmapping = true;
	pCaps->m_SupportsOverbright = true;

	// Thank you to all you driver writers who actually correctly return caps
	if ((!modSupported) || (!addSupported))
	{
		pCaps->m_SupportsOverbright = false;
	}

	// Some cards, like ATI Rage Pro doesn't support mipmapping (looks like ass)
	// NOTE: This is necessary because ATI assumes that the wrap/clamp
	// mode is shared among all texture units
	if (Q_stristr(ident.Description, "Rage Pro"))
	{
		pCaps->m_SupportsMipmapping = false;
		pCaps->m_NumTextureUnits = 1;
	}

	// Voodoo 3 doesn't support mod 2x (although caps says it does!)
	// Same is true of the G400
	if ((Q_stristr(ident.Description, "Voodoo 3")) ||
		(Q_stristr(ident.Description, "G400")))
	{
		pCaps->m_SupportsOverbright = false;
	}

	// Check if ZBias is supported...
	pCaps->m_ZBiasSupported = (caps.RasterCaps & D3DPRASTERCAPS_DEPTHBIAS) != 0;
	pCaps->m_SlopeScaledDepthBiasSupported = (caps.RasterCaps & D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS ) != 0;

	// Spheremapping supported?
	pCaps->m_bSupportsSpheremapping = (caps.VertexProcessingCaps & D3DVTXPCAPS_TEXGEN_SPHEREMAP) != 0;

	// How many user clip planes?
	pCaps->m_MaxUserClipPlanes = caps.MaxUserClipPlanes;
	if( pCaps->m_MaxUserClipPlanes > MAXUSERCLIPPLANES )
	{
		pCaps->m_MaxUserClipPlanes = MAXUSERCLIPPLANES;
	}

	pCaps->m_UseFastClipping = false;

	if( pCaps->m_MaxUserClipPlanes == 0 )
	{
		pCaps->m_UseFastClipping = true;
	}

	// GR - query for SRGB support as needed for our DX 9 stuff
	pCaps->m_SupportsSRGB = SupportsSRGBFormats( pD3D, nAdapter, deviceType );
	const bool supportsFloat32Target = pD3D->CheckDeviceFormat( nAdapter, deviceType,
		D3DFMT_X8R8G8B8, D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING | D3DUSAGE_RENDERTARGET,
		D3DRTYPE_TEXTURE, D3DFMT_A32B32G32R32F ) == S_OK;
	pCaps->m_FogColorCaps = GetFogColorCaps( pCaps->m_VendorID, pCaps->m_SupportsSRGB,
		supportsFloat32Target, (caps.PixelShaderVersion & 0xffff) >= 0x0300,
		caps.MaxVertexShader30InstructionSlots, caps.MaxPixelShader30InstructionSlots );

	// GR - check for support of 16-bit per channel textures
	pCaps->m_SupportsFatTextures = SupportsIntegerHDRFormats( pD3D, nAdapter, deviceType );

	// GR - check if HDR rendering is supported
	pCaps->m_SupportsHDR = pCaps->m_SupportsPixelShaders_2_0 &&
		pCaps->m_SupportsVertexShaders_2_0 &&
		pCaps->m_SupportsFatTextures &&
		(caps.Caps3 & D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD) &&
		(caps.PrimitiveMiscCaps & D3DPMISCCAPS_SEPARATEALPHABLEND) &&
		pCaps->m_SupportsSRGB;

	ComputeDXSupportLevel( *pCaps );
	int nCmdlineMaxDXLevel = CommandLine()->ParmValue( "-maxdxlevel", 0 );
	if( nCmdlineMaxDXLevel > 0 )
	{
		pCaps->m_nMaxDXSupportLevel = min( pCaps->m_nMaxDXSupportLevel, GetClosestActualDXLevel( nCmdlineMaxDXLevel ) );
	}
	pCaps->m_nDXSupportLevel = pCaps->m_nMaxDXSupportLevel;

	pCaps->m_DeviceSupportsCreateQuery = -1;
	KeyValues *pCfg = ReadDXSupportKeyValues( m_pFileSystem ? m_pFileSystem : FileSystem() );
	KeyValues *pInfo = pCfg ? FindCardSpecificConfig( pCfg, pCaps->m_VendorID, pCaps->m_DeviceID ) : NULL;
	if ( pInfo )
	{
		pCaps->m_UseFastClipping = pInfo->GetInt( "FastClip", pCaps->m_UseFastClipping ) != 0;
		pCaps->m_bFastZReject = pInfo->GetInt( "FastZReject", 0 ) != 0;
		pCaps->m_DeviceSupportsCreateQuery = pInfo->GetInt( "CreateQuery", -1 ) != 0;
		Q_strncpy( pCaps->m_pShaderDLL, pInfo->GetString( "ShaderDLL", "" ), sizeof( pCaps->m_pShaderDLL ) );
	}

	const char *pParam = CommandLine()->ParmValue( "-shader" );
	if( !pParam || !Q_stristr( pParam, "_hdr_" ) )
	{
		pCaps->m_SupportsHDR = false;
	}
	return true;
}


void CShaderDeviceMgrDx8::ComputeDXSupportLevel( HardwareCaps_t &caps )
{
	if ( caps.m_SupportsVertexShaders_2_0 && caps.m_SupportsPixelShaders_2_0 && caps.m_SupportsSRGB )
	{
		caps.m_nMaxDXSupportLevel = 90;
		return;
	}

	if ( caps.m_SupportsPixelShaders && caps.m_SupportsVertexShaders )
	{
		if (caps.m_SupportsPixelShaders_1_4)
		{
			caps.m_nMaxDXSupportLevel = 81;
			return;
		}
		caps.m_nMaxDXSupportLevel = 80;
		return;
	}

	if( caps.m_SupportsCubeMaps && ( caps.m_MaxBlendMatrices >= 2 ) )
	{
		caps.m_nMaxDXSupportLevel = 70;
		return;
	}

	if ( ( caps.m_NumTextureUnits >= 2) && caps.m_SupportsMipmapping )
	{
		caps.m_nMaxDXSupportLevel = 60;
		return;
	}

	Assert( 0 );
	// we don't support this!
	caps.m_nMaxDXSupportLevel = 50;
}


CreateInterfaceFn CShaderDeviceMgrDx8::SetMode( void *hWnd, int nAdapter, const ShaderDeviceInfo_t& mode )
{
	if ( nAdapter != m_nAdapter || nAdapter < 0 || nAdapter >= GetAdapterCount() ||
		 mode.m_nVersion != SHADER_DEVICE_INFO_VERSION || mode.m_DisplayMode.m_nVersion != SHADER_DISPLAY_MODE_VERSION )
		return NULL;

	const HardwareCaps_t &caps = GetHardwareCaps( nAdapter );
	if ( !caps.m_bDeviceOk )
		return NULL;

	int nDXLevel = mode.m_nDXLevel != 0 ? mode.m_nDXLevel : caps.m_nDXSupportLevel;
	ShaderDeviceInfo_t adjustedMode = mode;
	nDXLevel = GetClosestActualDXLevel( nDXLevel );
	adjustedMode.m_nDXLevel = min( nDXLevel, caps.m_nMaxDXSupportLevel );

	CHardwareConfig savedConfig = *g_pHardwareConfig;
	g_pHardwareConfig->SetupHardwareCaps( adjustedMode, caps );
	CreateInterfaceFn factory = BaseClass::SetMode( hWnd, nAdapter, adjustedMode );
	if ( !factory )
		*g_pHardwareConfig = savedConfig;
	return factory;
}

int CShaderDeviceMgrDx8::GetModeCount( int nAdapter ) const
{
	if ( nAdapter < 0 || nAdapter >= GetAdapterCount() )
		return 0;
	return ( m_pD3D ? m_pD3D : ::D3D() )->GetAdapterModeCount( nAdapter, D3DFMT_X8R8G8B8 );
}

void CShaderDeviceMgrDx8::GetModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter, int nMode ) const
{
	Assert( pInfo->m_nVersion == SHADER_DISPLAY_MODE_VERSION );
	D3DDISPLAYMODE d3dInfo;
	if ( !D3D() || FAILED( D3D()->EnumAdapterModes( nAdapter, D3DFMT_X8R8G8B8, nMode, &d3dInfo ) ) )
		return;

	pInfo->m_nWidth       = d3dInfo.Width;
	pInfo->m_nHeight      = d3dInfo.Height;
	pInfo->m_Format      = D3DFormatToImageFormat( d3dInfo.Format );
	pInfo->m_nRefreshRateNumerator = d3dInfo.RefreshRate;
	pInfo->m_nRefreshRateDenominator = 1;
}

void CShaderDeviceMgrDx8::GetCurrentModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter ) const
{
	D3DDISPLAYMODE mode;
	if ( !D3D() || FAILED( D3D()->GetAdapterDisplayMode( nAdapter, &mode ) ) )
		return;

	pInfo->m_nWidth = mode.Width;
	pInfo->m_nHeight = mode.Height;
	pInfo->m_Format = D3DFormatToImageFormat( mode.Format );
	pInfo->m_nRefreshRateNumerator = mode.RefreshRate;
	pInfo->m_nRefreshRateDenominator = 1;
}

int CShaderDeviceDx8::GetCurrentAdapter() const
{
	return m_DisplayAdapter;
}

int CShaderDeviceDx8::StencilBufferBits() const
{
	if ( !D3DDevice() )
		return 0;
	switch ( m_PresentParameters.AutoDepthStencilFormat )
	{
	case D3DFMT_D24S8: return 8;
	case D3DFMT_D24X4S4: return 4;
	case D3DFMT_D15S1: return 1;
	default: return 0;
	}
}

bool CShaderDeviceDx8::IsAAEnabled() const
{
	return D3DDevice() && m_PresentParameters.MultiSampleType != D3DMULTISAMPLE_NONE;
}

void CShaderDeviceDx8::SetHardwareGammaRamp( float fGamma, float fGammaTVRangeMin, float fGammaTVRangeMax, float fGammaTVExponent, bool bTVEnabled )
{
	DevMsg( 2, "SetHardwareGammaRamp( %f )\n", fGamma );

	Assert( D3DDevice() );
	if( !D3DDevice() )
		return;

	D3DGAMMARAMP gammaRamp;
	for ( int i = 0; i < 256; i++ )
	{
		float flInputValue = float( i ) / 255.0f;

		float flSrgbGammaValue = flInputValue;

		// Apply the user controlled exponent curve
		float flCorrection = pow( flSrgbGammaValue, ( fGamma / 2.2f ) );
		flCorrection = min( max( flCorrection, 0.0f ), 1.0f );

		// TV adjustment - Apply an exp and a scale and bias
		if ( bTVEnabled )
		{
			// Adjust for TV gamma of 2.5 by applying an exponent of 2.2 / 2.5 = 0.88
			flCorrection = pow( flCorrection, 2.2f / fGammaTVExponent );
			flCorrection = min( max( flCorrection, 0.0f ), 1.0f );

			// Scale and bias to fit into the 16-235 range for TV's
			flCorrection = ( flCorrection * ( fGammaTVRangeMax - fGammaTVRangeMin ) / 255.0f ) + ( fGammaTVRangeMin / 255.0f );
			flCorrection = min( max( flCorrection, 0.0f ), 1.0f );
		}

		// Generate final int value
		unsigned int val = ( int )( flCorrection * 65535.0f );
		gammaRamp.red[i] = val;
		gammaRamp.green[i] = val;
		gammaRamp.blue[i] = val;
	}

	D3DDevice()->SetGammaRamp( 0, D3DSGR_NO_CALIBRATION, &gammaRamp );
}

IShaderBuffer *CShaderDeviceDx8::CompileShader( const char *pProgram, size_t nBufLen, const char *pShaderVersion )
{
	int nCompileFlags = 0;

#ifdef _DEBUG
	nCompileFlags |= D3DXSHADER_DEBUG;
#endif

	LPD3DXBUFFER pCompiledShader = NULL, pErrorMessages = NULL;
	HRESULT hr = D3DXCompileShader( pProgram, nBufLen,
		NULL, NULL, "main", pShaderVersion, nCompileFlags,
		&pCompiledShader, &pErrorMessages, NULL );

	if ( FAILED( hr ) )
	{
		if ( pErrorMessages )
		{
			const char *pErrorMessage = (const char *)pErrorMessages->GetBufferPointer();
			Warning( "Shader compilation failed! Reported the following errors:\n%s\n", pErrorMessage );
			pErrorMessages->Release();
		}
		return NULL;
	}

	// NOTE: This uses small block heap allocator; so I'm not going
	// to bother creating a memory pool.
	CShaderBuffer< ID3DXBuffer > *pShaderBuffer = new CShaderBuffer< ID3DXBuffer >( pCompiledShader );
	if ( pErrorMessages )
	{
		pErrorMessages->Release();
	}

	return pShaderBuffer;
}

VertexShaderHandle_t CShaderDeviceDx8::CreateVertexShader( IShaderBuffer *pBuffer )
{
	if ( !D3DDevice() || !pBuffer || !pBuffer->GetBits() || !pBuffer->GetSize() )
		return NULL;

	IDirect3DVertexShader9 *pShader = NULL;
	if ( FAILED( D3DDevice()->CreateVertexShader( (const DWORD*)pBuffer->GetBits(), &pShader ) ) )
		return NULL;
	return (VertexShaderHandle_t)pShader;
}

void CShaderDeviceDx8::DestroyVertexShader( VertexShaderHandle_t hShader )
{
	if ( hShader )
		((IDirect3DVertexShader9*)hShader)->Release();
}

PixelShaderHandle_t CShaderDeviceDx8::CreatePixelShader( IShaderBuffer *pBuffer )
{
	if ( !D3DDevice() || !pBuffer || !pBuffer->GetBits() || !pBuffer->GetSize() )
		return NULL;

	IDirect3DPixelShader9 *pShader = NULL;
	if ( FAILED( D3DDevice()->CreatePixelShader( (const DWORD*)pBuffer->GetBits(), &pShader ) ) )
		return NULL;
	return (PixelShaderHandle_t)pShader;
}

void CShaderDeviceDx8::DestroyPixelShader( PixelShaderHandle_t hShader )
{
	if ( hShader )
		((IDirect3DPixelShader9*)hShader)->Release();
}

IMesh* CShaderDeviceDx8::CreateStaticMesh( uint64 vertexFormat, const char *pTextureBudgetGroup, IMaterial *pMaterial )
{
	if ( pMaterial )
		return MeshMgr()->CreateStaticMesh( pMaterial, false );
	if ( vertexFormat > 0xffffffffu )
		return NULL;
	return MeshMgr()->CreateStaticMesh( (VertexFormat_t)vertexFormat, false );
}
