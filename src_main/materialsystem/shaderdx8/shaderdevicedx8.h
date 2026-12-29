//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//
//===========================================================================//

#ifndef SHADERDEVICEDX8_H
#define SHADERDEVICEDX8_H

#include "shaderdevicebase.h"

#include "locald3dtypes.h"

IDirect3D9 *CreateShaderD3D();
#ifdef SHADERAPIDX12
bool VerifyD3D12Device( IDirect3DDevice9 *pDevice );
#endif

class CShaderDeviceMgrDx8 : public CShaderDeviceMgrBase
{
	typedef CShaderDeviceMgrBase BaseClass;

public:
	CShaderDeviceMgrDx8();

	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual int GetAdapterCount() const;
	virtual int GetModeCount( int nAdapter ) const;
	virtual void GetModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter, int nMode ) const;
	virtual bool SetAdapter( int nAdapter, int nAdapterFlags );
	virtual void GetAdapterInfo( int nAdapter, MaterialAdapterInfo_t &info ) const;
	virtual void GetCurrentModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter ) const;

	IDirect3D9 *D3D() const { return m_pD3D; }

private:
	IDirect3D9 *m_pD3D;
};

extern CShaderDeviceMgrDx8 *g_pShaderDeviceMgrDx8;

class CShaderDeviceDx8 : public CShaderDeviceBase
{
public:
	virtual int GetCurrentAdapter() const;
	virtual IMesh* CreateStaticMesh( uint64 vertexFormat, const char *pTextureBudgetGroup, IMaterial *pMaterial = NULL );
	virtual int StencilBufferBits() const;
	virtual bool IsAAEnabled() const;
	virtual void SetHardwareGammaRamp( float fGamma, float fGammaTVRangeMin, float fGammaTVRangeMax, float fGammaTVExponent, bool bTVEnabled );

	virtual IShaderBuffer *CompileShader( const char *pProgram, size_t nBufLen, const char *pShaderVersion );
	virtual VertexShaderHandle_t CreateVertexShader( IShaderBuffer *pBuffer );
	virtual void DestroyVertexShader( VertexShaderHandle_t hShader );
	virtual PixelShaderHandle_t CreatePixelShader( IShaderBuffer *pBuffer );
	virtual void DestroyPixelShader( PixelShaderHandle_t hShader );

protected:
	UINT m_DisplayAdapter;
	D3DDEVTYPE m_DeviceType;
	D3DPRESENT_PARAMETERS m_PresentParameters;
};

#endif // SHADERDEVICEDX8_H
