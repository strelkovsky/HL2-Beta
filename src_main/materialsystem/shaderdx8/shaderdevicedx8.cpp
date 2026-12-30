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
	return m_pD3D ? m_pD3D->GetAdapterCount() : 0;
}

bool CShaderDeviceMgrDx8::SetAdapter( int nAdapter, int nAdapterFlags )
{
	if ( nAdapter < 0 || nAdapter >= GetAdapterCount() )
		nAdapter = 0;
	return BaseClass::SetAdapter( nAdapter, nAdapterFlags );
}

void CShaderDeviceMgrDx8::GetAdapterInfo( int nAdapter, MaterialAdapterInfo_t &info ) const
{
	memset( &info, 0, sizeof( info ) );
	D3DADAPTER_IDENTIFIER ident;
	if ( !D3D() || FAILED( D3D()->GetAdapterIdentifier( nAdapter, D3DENUM_WHQL_LEVEL, &ident ) ) )
		return;

	Q_strncpy( info.m_pDriverName, ident.Driver, sizeof( info.m_pDriverName ) );
	info.m_VendorID = ident.VendorId;
	info.m_DeviceID = ident.DeviceId;
	info.m_SubSysID = ident.SubSysId;
	info.m_Revision = ident.Revision;
	info.m_nDriverVersionHigh = ident.DriverVersion.HighPart;
	info.m_nDriverVersionLow = ident.DriverVersion.LowPart;
	info.m_nDXSupportLevel = info.m_nMaxDXSupportLevel = ShaderAPI()->GetMaxDXSupportLevel();
	ReadDXSupportLevels( info );
}

//-----------------------------------------------------------------------------
// Returns the amount of video memory in bytes for a particular adapter
//-----------------------------------------------------------------------------
int CShaderDeviceMgrDx8::GetVidMemBytes( int nAdapter ) const
{
	if ( m_nAdapterFlags & MATERIAL_INIT_REFERENCE_RASTERIZER )
		return 64 * 1024 * 1024;

	D3DADAPTER_IDENTIFIER ident;
	if ( !D3D() || FAILED( D3D()->GetAdapterIdentifier( nAdapter, 0, &ident ) ) )
		return 0;

	return ::GetVidMemBytes( ident.VendorId, ident.DeviceId );
}

int CShaderDeviceMgrDx8::GetModeCount( int nAdapter ) const
{
	if ( nAdapter < 0 || nAdapter >= GetAdapterCount() )
		return 0;
	return m_pD3D->GetAdapterModeCount( nAdapter, D3DFMT_X8R8G8B8 );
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
