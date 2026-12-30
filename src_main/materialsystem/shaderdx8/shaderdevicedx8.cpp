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
#include "recording.h"
#include "ishaderutil.h"
#include "materialsystem/materialsystem_config.h"
#ifdef STUBD3D
#include "stubd3ddevice.h"
#endif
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

	if ( !ShaderAPI()->SetMode( hWnd, nAdapter, mode ) )
		return NULL;

	return ShaderInterfaceFactory;
}


//-----------------------------------------------------------------------------
// Validates the mode...
//-----------------------------------------------------------------------------
bool CShaderDeviceMgrDx8::ValidateMode( int nAdapter, const ShaderDeviceInfo_t &info ) const
{
	if ( nAdapter < 0 || nAdapter >= GetAdapterCount() || !GetHardwareCaps( nAdapter ).m_bDeviceOk )
		return false;

	ShaderDisplayMode_t displayMode;
	GetCurrentModeInfo( &displayMode, nAdapter );

	if ( info.m_bWindowed )
	{
		// make sure the window fits within the current video mode
		if ( ( info.m_DisplayMode.m_nWidth > displayMode.m_nWidth ) ||
			 ( info.m_DisplayMode.m_nHeight > displayMode.m_nHeight ) )
			return false;
	}

	// Make sure the image format requested is valid
	if ( !displayMode.m_nWidth || !displayMode.m_nHeight || info.m_DisplayMode.m_nWidth < 0 || info.m_DisplayMode.m_nHeight < 0 )
		return false;

	D3DDEVTYPE deviceType = ( m_nAdapterFlags & MATERIAL_INIT_REFERENCE_RASTERIZER ) ? D3DDEVTYPE_REF : D3DDEVTYPE_HAL;
	ImageFormat backBufferFormat = FindNearestSupportedBackBufferFormat( nAdapter,
		deviceType, displayMode.m_Format, info.m_DisplayMode.m_nWidth ? info.m_DisplayMode.m_Format : displayMode.m_Format, info.m_bWindowed );
	return ( backBufferFormat != (ImageFormat)-1 );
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
	IDirect3D9 *pD3D = m_pD3D ? m_pD3D : ::D3D();
	if ( !pD3D || FAILED( pD3D->EnumAdapterModes( nAdapter, D3DFMT_X8R8G8B8, nMode, &d3dInfo ) ) )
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
	IDirect3D9 *pD3D = m_pD3D ? m_pD3D : ::D3D();
	if ( !pD3D || FAILED( pD3D->GetAdapterDisplayMode( nAdapter, &mode ) ) )
		return;

	pInfo->m_nWidth = mode.Width;
	pInfo->m_nHeight = mode.Height;
	pInfo->m_Format = D3DFormatToImageFormat( mode.Format );
	pInfo->m_nRefreshRateNumerator = mode.RefreshRate;
	pInfo->m_nRefreshRateDenominator = 1;
}

//-----------------------------------------------------------------------------
// Methods for interprocess communication to release resources
//-----------------------------------------------------------------------------

#define MATERIAL_SYSTEM_WINDOW_ID		0xFEEDDEAD

#define RELEASE_MESSAGE		0x5E740DE0
#define REACQUIRE_MESSAGE	0x5E740DE1

static BOOL CALLBACK EnumChildWindowsProc( HWND hWnd, LPARAM lParam )
{
	int windowId = GetWindowLong( hWnd, GWL_USERDATA );
	if (windowId == MATERIAL_SYSTEM_WINDOW_ID)
	{
		COPYDATASTRUCT copyData;
		copyData.dwData = lParam;
		copyData.cbData = 0;
		copyData.lpData = 0;

		// A crashed peer can leave its IPC window alive without a message pump.
		SendMessageTimeout( hWnd, WM_COPYDATA, 0, (LPARAM)&copyData,
			SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, NULL );
	}
	return TRUE;
}

static BOOL CALLBACK EnumWindowsProc( HWND hWnd, LPARAM lParam )
{
	EnumChildWindows( hWnd, EnumChildWindowsProc, lParam );
	return TRUE;
}

static void SendIPCMessage( bool release )
{
	// A hidden test must not ask interactive games or tools to drop their resources.
	if ( CommandLine()->CheckParm( "-backgroundtest" ) )
		return;

	// Gotta send this to all windows, since we don't know which ones
	// are material system apps...
	DWORD msg = release ? RELEASE_MESSAGE : REACQUIRE_MESSAGE;
	EnumWindows( EnumWindowsProc, msg );
}

//-----------------------------------------------------------------------------
// Adds a hook to let us know when other instances are setting the mode
//-----------------------------------------------------------------------------

#ifdef STRICT
#define WINDOW_PROC WNDPROC
#else
#define WINDOW_PROC FARPROC
#endif

HWND g_HWndCookie;

static LRESULT CALLBACK ShaderDX8WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
	// FIXME: Should these IPC messages tell when an app has focus or not?
	// If so, we'd want to totally disable the shader api layer when an app
	// doesn't have focus.

	// Look for the special IPC message that tells us we're trying to set
	// the mode....
	switch(msg)
	{
	case WM_COPYDATA:
		{
			COPYDATASTRUCT* pData = (COPYDATASTRUCT*)lParam;

			// that number is our magic cookie number
			if (pData->dwData == RELEASE_MESSAGE)
			{
				g_pShaderDeviceDx8->OtherAppInitializing(true);
			}
			else if (pData->dwData == REACQUIRE_MESSAGE)
			{
				g_pShaderDeviceDx8->OtherAppInitializing(false);
			}
		}
		break;
	}

	return DefWindowProc( hWnd, msg, wParam, lParam );
}

static HWND GetTopmostParentWindow( HWND hWnd )
{
	// Find the parent window...
	HWND hParent = GetParent(hWnd);
	while (hParent)
	{
		hWnd = hParent;
		hParent = GetParent(hWnd);
	}

	return hWnd;
}

static void InstallWindowHook( HWND hWnd )
{
	// Match SendIPCMessage: a hidden test must not participate in device
	// handoffs. It may start between another instance's release and reacquire.
	if ( CommandLine()->CheckParm( "-backgroundtest" ) )
		return;

	HWND hParent = GetTopmostParentWindow(hWnd);

	// Attach a child window to the parent; we're gonna store special info there
	// We can't use the USERDATA, cause other apps may want to use this.
	HINSTANCE hInst = (HINSTANCE)GetWindowLong( hParent, GWL_HINSTANCE );
	WNDCLASS		wc;
	memset( &wc, 0, sizeof( wc ) );
    wc.style         = CS_NOCLOSE | CS_PARENTDC;
    wc.lpfnWndProc   = ShaderDX8WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = "shaderdx8";

	RegisterClass( &wc );

	// Create the window
	g_HWndCookie = CreateWindow( "shaderdx8", "shaderdx8", WS_CHILD,
		0, 0, 0, 0, hParent, NULL, hInst, NULL );

	// Marks it as a material system window
	SetWindowLong( g_HWndCookie, GWL_USERDATA, MATERIAL_SYSTEM_WINDOW_ID );
}

static void RemoveWindowHook( HWND hWnd )
{
	if (g_HWndCookie)
	{
		DestroyWindow( g_HWndCookie );
		g_HWndCookie = 0;
	}
}


CShaderDeviceDx8::CShaderDeviceDx8()
{
	m_pD3D = NULL;
	m_pD3DDevice = NULL;
	ZeroMemory( &m_PresentParameters, sizeof(m_PresentParameters) );
	m_HWnd = m_ViewHWnd = NULL;
	m_nWindowWidth = m_nWindowHeight = 0;
	m_bIsMinimized = false;
	m_pFrameSyncQueryObject = NULL;
	m_bQueuedDeviceLost = false;
	m_DeviceState = DEVICE_STATE_OK;
	m_bOtherAppInitializing = false;
	m_IsResizing = false;
	m_bPendingVideoModeChange = false;
	m_DeviceSupportsCreateQuery = -1;
	m_numReleaseResourcesRefCount = 0;
}


static DWORD ComputeDeviceCreationFlags( D3DCAPS& caps, bool bSoftwareVertexProcessing )
{
	// Find out what type of device to make
	bool bPureDeviceSupported = (caps.DevCaps & D3DDEVCAPS_PUREDEVICE) != 0;

	DWORD nDeviceCreationFlags;
	if ( !bSoftwareVertexProcessing )
	{
		nDeviceCreationFlags = D3DCREATE_HARDWARE_VERTEXPROCESSING;
		if ( bPureDeviceSupported )
		{
			nDeviceCreationFlags |= D3DCREATE_PUREDEVICE;
		}
	}
	else
	{
		nDeviceCreationFlags = D3DCREATE_SOFTWARE_VERTEXPROCESSING;
	}
	nDeviceCreationFlags |= D3DCREATE_FPU_PRESERVE;


	return nDeviceCreationFlags;
}


D3DMULTISAMPLE_TYPE CShaderDeviceDx8::ComputeMultisampleType( int nSampleCount )
{
	switch (nSampleCount)
	{
	case 2: return D3DMULTISAMPLE_2_SAMPLES;
	case 3: return D3DMULTISAMPLE_3_SAMPLES;
	case 4: return D3DMULTISAMPLE_4_SAMPLES;
	case 5: return D3DMULTISAMPLE_5_SAMPLES;
	case 6: return D3DMULTISAMPLE_6_SAMPLES;
	case 7: return D3DMULTISAMPLE_7_SAMPLES;
	case 8: return D3DMULTISAMPLE_8_SAMPLES;
	case 9: return D3DMULTISAMPLE_9_SAMPLES;
	case 10: return D3DMULTISAMPLE_10_SAMPLES;
	case 11: return D3DMULTISAMPLE_11_SAMPLES;
	case 12: return D3DMULTISAMPLE_12_SAMPLES;
	case 13: return D3DMULTISAMPLE_13_SAMPLES;
	case 14: return D3DMULTISAMPLE_14_SAMPLES;
	case 15: return D3DMULTISAMPLE_15_SAMPLES;
	case 16: return D3DMULTISAMPLE_16_SAMPLES;

	default:
	case 0:
	case 1:
		return D3DMULTISAMPLE_NONE;
	}
}


void CShaderDeviceDx8::SetPresentParameters( void* hWnd, int nAdapter, const ShaderDeviceInfo_t &info )
{
	ShaderDisplayMode_t mode;
	g_pShaderDeviceMgrDx8->GetCurrentModeInfo( &mode, nAdapter );

	ZeroMemory( &m_PresentParameters, sizeof(m_PresentParameters) );

	m_PresentParameters.Windowed = info.m_bWindowed;
	m_PresentParameters.SwapEffect = info.m_bUsingMultipleWindows ? D3DSWAPEFFECT_COPY : D3DSWAPEFFECT_DISCARD;

	m_PresentParameters.EnableAutoDepthStencil = TRUE;
	ImageFormat format = info.m_DisplayMode.m_nWidth ? info.m_DisplayMode.m_Format : mode.m_Format;
	if ( info.m_nDXLevel >= 90 && g_pHardwareConfig->SupportsHDR() )
		format = IMAGE_FORMAT_BGRA8888;
	ImageFormat backBufferFormat = FindNearestSupportedBackBufferFormat( nAdapter,
		m_DeviceType, mode.m_Format, format, info.m_bWindowed );
	D3DFORMAT nDepthFormat = ( info.m_bUseStencil || info.m_nDXLevel >= 80 ) ? D3DFMT_D24S8 : D3DFMT_D24X8;
	m_PresentParameters.AutoDepthStencilFormat = FindNearestSupportedDepthFormat(
		nDepthFormat, ImageFormatToD3DFormat( backBufferFormat ) );
	m_PresentParameters.hDeviceWindow = (HWND)hWnd;
	if ( m_DeviceSupportsCreateQuery != 1 )
		m_PresentParameters.Flags |= D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;

	if ( !info.m_bWindowed )
	{
		bool useDefault = ( info.m_DisplayMode.m_nWidth == 0 ) || ( info.m_DisplayMode.m_nHeight == 0 );
		m_PresentParameters.BackBufferCount = 1;
		m_PresentParameters.BackBufferWidth = useDefault ? mode.m_nWidth : info.m_DisplayMode.m_nWidth;
		m_PresentParameters.BackBufferHeight = useDefault ? mode.m_nHeight : info.m_DisplayMode.m_nHeight;
		m_PresentParameters.BackBufferFormat = ImageFormatToD3DFormat( backBufferFormat );
		if ( !info.m_bWaitForVSync || CommandLine()->FindParm( "-forcenovsync" ) )
		{
			m_PresentParameters.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
		}
		else
		{
			m_PresentParameters.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
		}

		m_PresentParameters.FullScreen_RefreshRateInHz = info.m_DisplayMode.m_nRefreshRateDenominator ?
			info.m_DisplayMode.m_nRefreshRateNumerator / info.m_DisplayMode.m_nRefreshRateDenominator : D3DPRESENT_RATE_DEFAULT;
	}
	else
	{
		// NJS: We are seeing a lot of time spent in present in some cases when this isn't set.
		m_PresentParameters.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
		if ( info.m_bResizing )
		{
			if ( info.m_bLimitWindowedSize &&
				( info.m_nWindowedSizeLimitWidth < mode.m_nWidth || info.m_nWindowedSizeLimitHeight < mode.m_nHeight ) )
			{
				// When using material system in windowed resizing apps, it's
				// sometimes not a good idea to allocate stuff as big as the screen
				// video cards can soo run out of resources
				m_PresentParameters.BackBufferWidth = info.m_nWindowedSizeLimitWidth;
				m_PresentParameters.BackBufferHeight = info.m_nWindowedSizeLimitHeight;
			}
			else
			{
				// When in resizing windowed mode,
				// we want to allocate enough memory to deal with any resizing...
				m_PresentParameters.BackBufferWidth = mode.m_nWidth;
				m_PresentParameters.BackBufferHeight = mode.m_nHeight;
			}
		}
		else
		{
			m_PresentParameters.BackBufferWidth = info.m_DisplayMode.m_nWidth;
			m_PresentParameters.BackBufferHeight = info.m_DisplayMode.m_nHeight;
		}
		m_PresentParameters.BackBufferFormat = ImageFormatToD3DFormat( backBufferFormat );
		m_PresentParameters.BackBufferCount = 1;
	}

	if ( info.m_nAASamples > 1 && ( m_PresentParameters.SwapEffect == D3DSWAPEFFECT_DISCARD ) )
	{
		const D3DMULTISAMPLE_TYPE multiSampleType = ComputeMultisampleType( info.m_nAASamples );
		DWORD colorQuality = 0, depthQuality = 0;
		const HRESULT colorResult = m_pD3D->CheckDeviceMultiSampleType( nAdapter, m_DeviceType,
			m_PresentParameters.BackBufferFormat, m_PresentParameters.Windowed, multiSampleType, &colorQuality );
		const HRESULT depthResult = m_pD3D->CheckDeviceMultiSampleType( nAdapter, m_DeviceType,
			m_PresentParameters.AutoDepthStencilFormat, m_PresentParameters.Windowed, multiSampleType, &depthQuality );
		if ( multiSampleType != D3DMULTISAMPLE_NONE && SUCCEEDED(colorResult) && SUCCEEDED(depthResult) && colorQuality && depthQuality )
		{
			// Direct3D does not support a lockable multisampled back buffer.
			m_PresentParameters.Flags &= ~D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
			m_PresentParameters.MultiSampleType = multiSampleType;
			m_PresentParameters.MultiSampleQuality = (DWORD)info.m_nAAQuality < min( colorQuality, depthQuality ) ?
				info.m_nAAQuality : 0;
			Msg( "MSAA: requested %dx, supported by color and depth buffers.\n", info.m_nAASamples );
		}
		else
		{
			Warning( "MSAA: %dx is unsupported in this video mode; using no MSAA.\n", info.m_nAASamples );
		}
	}
}


//-----------------------------------------------------------------------------
// Initializes, shuts down the D3D device
//-----------------------------------------------------------------------------
bool CShaderDeviceDx8::InitDevice( void* hwnd, int nAdapter, const ShaderDeviceInfo_t &info )
{
	// windowed
	if ( !CreateD3DDevice( (HWND)hwnd, nAdapter, info ) )
		return false;

	// Hook up our own windows proc to get at messages to tell us when
	// other instances of the material system are trying to set the mode
	InstallWindowHook( (HWND)m_HWnd );
	return true;
}


void CShaderDeviceDx8::ShutdownDevice()
{
	if ( IsActive() )
	{
		RECORD_COMMAND( DX8_DESTROY_DEVICE, 0 );

		m_pD3DDevice->Release();
#ifdef STUBD3D
		delete ( CStubD3DDevice * )m_pD3DDevice;
#endif
		m_pD3DDevice = 0;

		RemoveWindowHook( m_HWnd );

		m_HWnd = 0;
	}
}


void CShaderDeviceDx8::DetectQuerySupport( IDirect3DDevice9 *pD3DDevice )
{
	// Do I need to detect whether this device supports CreateQuery before creating it?
	if ( m_DeviceSupportsCreateQuery != -1 )
		return;

	IDirect3DQuery9 *pQueryObject = NULL;

	// Detect whether query is supported by creating and releasing:
	HRESULT hr = pD3DDevice->CreateQuery( D3DQUERYTYPE_EVENT, &pQueryObject );
	if ( !FAILED(hr) && pQueryObject )
	{
		pQueryObject->Release();
		m_DeviceSupportsCreateQuery = 1;
	}
	else
	{
		m_DeviceSupportsCreateQuery = 0;
	}
}


IDirect3DDevice9* CShaderDeviceDx8::InvokeCreateDevice( void* hWnd, int nAdapter, DWORD deviceCreationFlags )
{
	IDirect3DDevice9 *pD3DDevice = NULL;
	D3DDEVTYPE devType = m_DeviceType;

	HRESULT hr = D3D()->CreateDevice( nAdapter, devType,
		(HWND)hWnd, deviceCreationFlags, &m_PresentParameters, &pD3DDevice );

	if ( !FAILED( hr ) && pD3DDevice )
		return pD3DDevice;

	if ( FAILED(hr) && m_PresentParameters.MultiSampleType != D3DMULTISAMPLE_NONE )
	{
		Warning( "MSAA: device creation failed (0x%08lx); retrying without MSAA.\n", hr );
		m_PresentParameters.MultiSampleType = D3DMULTISAMPLE_NONE;
		m_PresentParameters.MultiSampleQuality = 0;
		if ( m_DeviceSupportsCreateQuery != 1 )
			m_PresentParameters.Flags |= D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
		hr = D3D()->CreateDevice( nAdapter, devType,
			(HWND)hWnd, deviceCreationFlags, &m_PresentParameters, &pD3DDevice );
		if ( !FAILED( hr ) && pD3DDevice )
			return pD3DDevice;
	}

	// try again, other applications may be taking their time
	Sleep( 1000 );
	hr = D3D()->CreateDevice( nAdapter, devType,
		(HWND)hWnd, deviceCreationFlags, &m_PresentParameters, &pD3DDevice );
	if ( !FAILED( hr ) && pD3DDevice )
		return pD3DDevice;

	// in this case, we actually are allocating too much memory....
	// This will cause us to use less buffers...
	if ( m_PresentParameters.Windowed )
	{
		m_PresentParameters.SwapEffect = D3DSWAPEFFECT_COPY;
		m_PresentParameters.BackBufferCount = 0;
		hr = D3D()->CreateDevice( nAdapter, devType,
			(HWND)hWnd, deviceCreationFlags, &m_PresentParameters, &pD3DDevice );
	}
	if ( !FAILED( hr ) && pD3DDevice )
		return pD3DDevice;

	Warning( "Failed to create D3D device (0x%08lx).\n", hr );
	return NULL;
}


//-----------------------------------------------------------------------------
// Creates the D3D Device
//-----------------------------------------------------------------------------
bool CShaderDeviceDx8::CreateD3DDevice( void* pHWnd, int nAdapter, const ShaderDeviceInfo_t &info )
{
	Assert( info.m_nVersion == SHADER_DEVICE_INFO_VERSION );
	HWND hWnd = (HWND)pHWnd;
	D3DCAPS caps;
	HRESULT hr = D3D()->GetDeviceCaps( nAdapter, m_DeviceType, &caps );
	if ( FAILED( hr ) )
		return false;

	ShaderAPI()->GetDisplayMode( m_Mode );
	InitializeColorInformation( nAdapter, m_DeviceType, m_Mode.m_Format );

	const HardwareCaps_t &adapterCaps = g_ShaderDeviceMgrDx8.GetHardwareCaps( nAdapter );
	m_FenceCoverageState = (D3DRENDERSTATETYPE)0;
	if ( !CommandLine()->CheckParm("-mat_no_fence_a2c") )
	{
		if ( adapterCaps.m_VendorID == 0x10de && m_pD3D->CheckDeviceFormat( nAdapter, m_DeviceType,
			D3DFMT_X8R8G8B8, 0, D3DRTYPE_SURFACE, (D3DFORMAT)MAKEFOURCC('A','T','O','C') ) == S_OK )
		{
			m_FenceCoverageState = D3DRS_ADAPTIVETESS_Y;
			m_FenceCoverageEnable = MAKEFOURCC('A','T','O','C');
			m_FenceCoverageDisable = (DWORD)D3DFMT_UNKNOWN;
		}
		else if ( adapterCaps.m_VendorID == 0x1002 )
		{
			m_FenceCoverageState = D3DRS_POINTSIZE;
			m_FenceCoverageEnable = MAKEFOURCC('A','2','M','1');
			m_FenceCoverageDisable = MAKEFOURCC('A','2','M','0');
		}
	}
	if ( m_FenceCoverageState )
		Msg( "Alpha-to-coverage available for chain-link fences.\n" );

	DWORD deviceCreationFlags = ComputeDeviceCreationFlags( caps, info.m_bSoftwareTL ||
		!( caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT ) );
	SetPresentParameters( hWnd, nAdapter, info );

	// Create that device!
	RECT windowRect;
	GetClientRect( hWnd, &windowRect );

	RECORD_COMMAND( DX8_CREATE_DEVICE, 6 );
	RECORD_INT( windowRect.right - windowRect.left );
	RECORD_INT( windowRect.bottom - windowRect.top );
	RECORD_INT( nAdapter );
	RECORD_INT( m_DeviceType );
	RECORD_INT( deviceCreationFlags );
	RECORD_STRUCT( &m_PresentParameters, sizeof(m_PresentParameters) );

	// Tell all other instances of the material system to let go of memory
	SendIPCMessage( true );
	IDirect3DDevice9 *pD3DDevice = InvokeCreateDevice( pHWnd, nAdapter, deviceCreationFlags );
	if ( !pD3DDevice )
	{
		SendIPCMessage( false );
		return false;
	}

	DetectQuerySupport( pD3DDevice );
#ifdef STUBD3D
	m_pD3DDevice = new CStubD3DDevice( pD3DDevice, FileSystem() );
#else
	m_pD3DDevice = pD3DDevice;
#endif
	SendIPCMessage( false );

	m_HWnd = hWnd;
	m_DisplayAdapter = nAdapter;
	m_DeviceState = DEVICE_STATE_OK;
	m_bIsMinimized = false;
	m_bOtherAppInitializing = false;
	m_bQueuedDeviceLost = false;
	m_bPendingVideoModeChange = false;
	m_IsResizing = info.m_bWindowed && info.m_bResizing;
	m_ViewHWnd = hWnd;
	ShaderAPI()->GetWindowSize( m_nWindowWidth, m_nWindowHeight );

	g_pHardwareConfig->SetupHardwareCaps( info, adapterCaps );
	if ( !D3DSupportsCompressedTextures() )
		g_pHardwareConfig->CapsForEdit().m_SupportsCompressedTextures = COMPRESSED_TEXTURES_OFF;

	return true;
}


void CShaderDeviceDx8::AllocFrameSyncObjects( void )
{
	if( m_DeviceSupportsCreateQuery == 0 )
	{
		m_pFrameSyncQueryObject = NULL;
		return;
	}

	// FIXME FIXME FIXME!!!!!  Need to record this.
	HRESULT hr = D3DDevice()->CreateQuery( D3DQUERYTYPE_EVENT, &m_pFrameSyncQueryObject );
	if ( FAILED( hr ) || !m_pFrameSyncQueryObject )
	{
		Warning( "D3DQUERYTYPE_EVENT not available on this driver\n" );
		Assert( m_pFrameSyncQueryObject == NULL );
	}
	else
	{
		Assert( hr == D3D_OK );
		Assert( m_pFrameSyncQueryObject );
		m_pFrameSyncQueryObject->Issue( D3DISSUE_END );
	}
}

void CShaderDeviceDx8::FreeFrameSyncObjects( void )
{
	// FIXME FIXME FIXME!!!!!  Need to record this.
	if( !m_pFrameSyncQueryObject )
	{
		return;
	}
	m_pFrameSyncQueryObject->Release();
	m_pFrameSyncQueryObject = NULL;
}


//-----------------------------------------------------------------------------
// Occurs when another application is initializing
//-----------------------------------------------------------------------------
void CShaderDeviceDx8::OtherAppInitializing( bool initializing )
{
	if ( !IsActive() || m_bOtherAppInitializing == initializing )
		return;

	if ( m_DeviceState == DEVICE_STATE_OK && !m_numReleaseResourcesRefCount )
	{
		RECORD_COMMAND( DX8_END_SCENE, 0 );
		m_pD3DDevice->EndScene();
	}

	// NOTE: OtherApp is set in this way because we need to know we're
	// active as we release and restore everything
	CheckDeviceLost( initializing );

	if ( !IsDeactivated() )
	{
		RECORD_COMMAND( DX8_BEGIN_SCENE, 0 );
		m_pD3DDevice->BeginScene();
	}
}


//-----------------------------------------------------------------------------
// We lost the device, but we have a chance to recover
//-----------------------------------------------------------------------------
bool CShaderDeviceDx8::TryDeviceReset()
{
	RECORD_COMMAND( DX8_RESET, 1 );
	RECORD_STRUCT( &m_PresentParameters, sizeof(m_PresentParameters) );
	HRESULT hr = m_pD3DDevice->Reset( &m_PresentParameters );
	if ( FAILED( hr ) && hr != D3DERR_DEVICELOST )
		Warning( "Device reset failed, hr = 0x%08X.\n", hr );
	return !FAILED(hr);
}


//-----------------------------------------------------------------------------
// Release, reacquire resources
//-----------------------------------------------------------------------------
void CShaderDeviceDx8::ReleaseResources()
{
	if ( !IsActive() )
		return;

	// Only the initial "ReleaseResources" actually has effect
	if ( m_numReleaseResourcesRefCount ++ != 0 )
	{
		Warning( "ReleaseResources has no effect, now at level %d.\n", m_numReleaseResourcesRefCount );
		Assert( 0 );
		return;
	}

	FreeFrameSyncObjects();
	ShaderUtil()->ReleaseShaderObjects();
	MeshMgr()->ReleaseBuffers();
	ShaderAPI()->ReleaseShaderObjects();

	// All meshes cleaned up?
	Assert( MeshMgr()->BufferCount() == 0 );
}


void CShaderDeviceDx8::ReacquireResources()
{
	if ( IsActive() )
		ReacquireResourcesInternal();
}

void CShaderDeviceDx8::ReacquireResourcesInternal( bool bResetState, bool bForceReacquire, char const *pszForceReason )
{
	if ( bForceReacquire )
	{
		// If we are forcing reacquire then warn if release calls are remaining unpaired
		if ( m_numReleaseResourcesRefCount > 1 )
		{
			Warning( "Forcefully resetting device (%s), resources release level was %d.\n", pszForceReason ? pszForceReason : "unspecified", m_numReleaseResourcesRefCount );
			Assert( 0 );
		}
		m_numReleaseResourcesRefCount = 0;
	}
	else
	{
		// Only the final "ReacquireResources" actually has effect
		if ( -- m_numReleaseResourcesRefCount != 0 )
		{
			Warning( "ReacquireResources has no effect, now at level %d.\n", m_numReleaseResourcesRefCount );
			Assert( 0 );

			if ( m_numReleaseResourcesRefCount < 0 )
			{
				m_numReleaseResourcesRefCount = 0;
			}

			return;
		}
	}

	if ( bResetState )
	{
		ResetRenderState();
	}

	ShaderAPI()->RestoreShaderObjects();
	AllocFrameSyncObjects();
	MeshMgr()->RestoreBuffers();
	ShaderUtil()->RestoreShaderObjects();
}


//-----------------------------------------------------------------------------
// Changes the window size
//-----------------------------------------------------------------------------
bool CShaderDeviceDx8::ResizeWindow( const ShaderDeviceInfo_t &info )
{
	m_bPendingVideoModeChange = false;

	// We don't need to do crap if the window was set up to set up
	// to be resizing...
	if ( info.m_bResizing )
		return false;

	g_pShaderDeviceMgrDx8->InvokeModeChangeCallbacks();

	ReleaseResources();

	D3DPRESENT_PARAMETERS previous = m_PresentParameters;
	SetPresentParameters( m_HWnd, m_DisplayAdapter, info );
	if ( !TryDeviceReset() )
	{
		m_PresentParameters = previous;
		m_DeviceState = DEVICE_STATE_NEEDS_RESET;
		return false;
	}

	m_nWindowWidth = m_PresentParameters.BackBufferWidth;
	m_nWindowHeight = m_PresentParameters.BackBufferHeight;
	ReacquireResourcesInternal( true, true, "ResizeWindow" );

	return true;
}


//-----------------------------------------------------------------------------
// Queue up the fact that the device was lost
//-----------------------------------------------------------------------------
void CShaderDeviceDx8::MarkDeviceLost( )
{
	m_bQueuedDeviceLost = true;
}


//-----------------------------------------------------------------------------
// Checks if the device was lost
//-----------------------------------------------------------------------------
void CShaderDeviceDx8::CheckDeviceLost( bool bOtherAppInitializing )
{
	m_bIsMinimized = ( IsIconic( (HWND)m_HWnd ) == TRUE );
	m_bOtherAppInitializing = bOtherAppInitializing;

	RECORD_COMMAND( DX8_TEST_COOPERATIVE_LEVEL, 0 );
	HRESULT hr = m_pD3DDevice->TestCooperativeLevel();

	// If some other call returned device lost previously in the frame, spoof the return value from TCL
	if ( m_bQueuedDeviceLost )
	{
		hr = (hr != D3D_OK) ? hr : D3DERR_DEVICENOTRESET;
		m_bQueuedDeviceLost = false;
	}

	if ( m_DeviceState == DEVICE_STATE_OK && !m_numReleaseResourcesRefCount )
	{
		// We can transition out of ok if bOtherAppInitializing is set
		// or if we become minimized, or if TCL returns anything other than D3D_OK.
		if ( ( hr != D3D_OK ) || m_bIsMinimized )
		{
			// We were ok, now we're not. Release resources
			ReleaseResources();
			m_DeviceState = DEVICE_STATE_LOST_DEVICE;
		}
		else if ( bOtherAppInitializing )
		{
			// We were ok, now we're not. Release resources
			ReleaseResources();
			m_DeviceState = DEVICE_STATE_OTHER_APP_INIT;
		}
	}

	// Immediately checking devicelost after ok helps in the case where we got D3DERR_DEVICENOTRESET
	// in which case we want to immdiately try to switch out of DEVICE_STATE_LOST and into DEVICE_STATE_NEEDS_RESET
	if ( m_DeviceState == DEVICE_STATE_LOST_DEVICE )
	{
		// We can only try to reset if we're not minimized and not lost
		if ( !m_bIsMinimized && (hr != D3DERR_DEVICELOST) )
		{
			m_DeviceState = DEVICE_STATE_NEEDS_RESET;
		}
	}

	// Immediately checking needs reset also helps for the case where we got D3DERR_DEVICENOTRESET
	if ( m_DeviceState == DEVICE_STATE_NEEDS_RESET )
	{
		if ( ( hr == D3DERR_DEVICELOST ) || m_bIsMinimized )
		{
			m_DeviceState = DEVICE_STATE_LOST_DEVICE;
		}
		else
		{
			bool bResetSucceeded = TryDeviceReset();
			if ( bResetSucceeded )
			{
				if ( !bOtherAppInitializing )
				{
					m_DeviceState = DEVICE_STATE_OK;

					// We were bad, now we're ok. Restore resources and reset render state.
					ReacquireResourcesInternal( true, true, "NeedsReset" );
				}
				else
				{
					m_DeviceState = DEVICE_STATE_OTHER_APP_INIT;
				}
			}
		}
	}

	else if ( m_DeviceState == DEVICE_STATE_OTHER_APP_INIT )
	{
		if ( ( hr != D3D_OK ) || m_bIsMinimized )
		{
			m_DeviceState = DEVICE_STATE_LOST_DEVICE;
		}
		else if ( !bOtherAppInitializing )
		{
			m_DeviceState = DEVICE_STATE_OK;

			// We were bad, now we're ok. Restore resources and reset render state.
			ReacquireResourcesInternal( true, true, "OtherAppInit" );
		}
	}

	// Do mode change if we have a video mode change.
	if ( m_bPendingVideoModeChange && !IsDeactivated() )
	{
#ifdef _DEBUG
		Warning( "mode change!\n" );
#endif
		ResizeWindow( m_PendingVideoModeChangeConfig );
	}
}


//-----------------------------------------------------------------------------
// Page Flip
//-----------------------------------------------------------------------------

void CShaderDeviceDx8::Present()
{
	if ( !IsActive() )
		return;

	ShaderAPI()->FlushBufferedPrimitives();

	if ( m_DeviceState == DEVICE_STATE_OK && !m_numReleaseResourcesRefCount )
	{
		RECORD_COMMAND( DX8_END_SCENE, 0 );
		m_pD3DDevice->EndScene();
	}

	if ( !IsDeactivated() && !IsIconic( m_HWnd ) )
	{
		HRESULT hr;
		if ( m_IsResizing || ( m_ViewHWnd != m_HWnd ) )
		{
			RECT destRect;
			GetClientRect( m_ViewHWnd, &destRect );
			int x, y, width, height;
			ShaderAPI()->GetViewport( x, y, width, height );
			RECT srcRect = { x, y, x + width, y + height };

			RECORD_COMMAND( DX8_PRESENT, 2 );
			RECORD_STRUCT( &srcRect, sizeof(srcRect) );
			RECORD_STRUCT( &destRect, sizeof(destRect) );
			hr = m_pD3DDevice->Present( &srcRect, &destRect, m_ViewHWnd, 0 );
		}
		else
		{
			RECORD_COMMAND( DX8_PRESENT, 0 );
			hr = m_pD3DDevice->Present( 0, 0, 0, 0 );
		}

		if ( hr == D3DERR_DEVICELOST )
			MarkDeviceLost();

		MeshMgr()->DiscardVertexBuffers();
	}

	CheckDeviceLost( m_bOtherAppInitializing );

#ifdef RECORD_KEYFRAMES
	static int frame = 0;
	++frame;
	if (frame == KEYFRAME_INTERVAL)
	{
		RECORD_COMMAND( DX8_KEYFRAME, 0 );

		ResetRenderState();
		frame = 0;
	}
#endif

	if( !IsDeactivated() )
	{
		bool clearDepth = g_pHardwareConfig->SupportsHardwareLighting() != 0;

		if (ShaderUtil()->GetConfig().bMeasureFillRate ||
			ShaderUtil()->GetConfig().bVisualizeFillRate )
		{
			ShaderAPI()->ClearBuffers( true, clearDepth, -1, -1 );
		}

		RECORD_COMMAND( DX8_BEGIN_SCENE, 0 );
		m_pD3DDevice->BeginScene();
	}
}


//-----------------------------------------------------------------------------
// Back buffer information
//-----------------------------------------------------------------------------
ImageFormat CShaderDeviceDx8::GetBackBufferFormat() const
{
	return D3DFormatToImageFormat( m_PresentParameters.BackBufferFormat );
}

void CShaderDeviceDx8::GetBackBufferDimensions( int& width, int& height ) const
{
	width = m_PresentParameters.BackBufferWidth;
	height = m_PresentParameters.BackBufferHeight;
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
