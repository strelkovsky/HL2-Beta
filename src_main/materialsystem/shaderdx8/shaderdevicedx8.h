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
	virtual CreateInterfaceFn SetMode( void *hWnd, int nAdapter, const ShaderDeviceInfo_t& mode );
	virtual void GetCurrentModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter ) const;

	bool ValidateMode( int nAdapter, const ShaderDeviceInfo_t &info ) const;
	IDirect3D9 *D3D() const { return m_pD3D; }

private:
	void InitAdapterInfo();
	bool ComputeCapsFromD3D( HardwareCaps_t *pCaps, int nAdapter );
	void ComputeDXSupportLevel( HardwareCaps_t &caps );

	IDirect3D9 *m_pD3D;
};

extern CShaderDeviceMgrDx8 *g_pShaderDeviceMgrDx8;

class CShaderDeviceDx8 : public CShaderDeviceBase
{
public:
	CShaderDeviceDx8();

	virtual void ReleaseResources();
	virtual void ReacquireResources();
	virtual void Present();
	virtual bool IsDeactivated() const;
	virtual void OtherAppInitializing( bool initializing );

	bool InitDevice( void* hwnd, int nAdapter, const ShaderDeviceInfo_t &info );
	void ShutdownDevice();
	bool IsActive() const { return m_pD3DDevice != NULL; }

	virtual ImageFormat GetBackBufferFormat() const;
	virtual void GetBackBufferDimensions( int& width, int& height ) const;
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
	enum DeviceState_t
	{
		DEVICE_STATE_OK = 0,
		DEVICE_STATE_OTHER_APP_INIT,
		DEVICE_STATE_LOST_DEVICE,
		DEVICE_STATE_NEEDS_RESET,
	};

	virtual void ResetRenderState() = 0;
	void AllocFrameSyncObjects();
	void FreeFrameSyncObjects();
	void MarkDeviceLost();
	void CheckDeviceLost( bool bOtherAppInitializing );
	bool ResizeWindow( const ShaderDeviceInfo_t &info );
	void ReacquireResourcesInternal( bool bResetState = false, bool bForceReacquire = false, const char *pszForceReason = NULL );

	IDirect3D *m_pD3D;
	IDirect3DDevice *m_pD3DDevice;
	IDirect3DQuery9 *m_pFrameSyncQueryObject;
	int m_DeviceSupportsCreateQuery;
	HWND m_HWnd;
	HWND m_ViewHWnd;
	int m_nWindowWidth;
	int m_nWindowHeight;
	MaterialVideoMode_t m_Mode;
	UINT m_DisplayAdapter;
	D3DDEVTYPE m_DeviceType;
	D3DPRESENT_PARAMETERS m_PresentParameters;
	DeviceState_t m_DeviceState;
	bool m_bOtherAppInitializing;
	bool m_bQueuedDeviceLost;
	bool m_IsResizing;
	bool m_bPendingVideoModeChange;
	ShaderDeviceInfo_t m_PendingVideoModeChangeConfig;
	int m_numReleaseResourcesRefCount;

	D3DRENDERSTATETYPE m_FenceCoverageState;
	DWORD m_FenceCoverageEnable;
	DWORD m_FenceCoverageDisable;

private:
	D3DMULTISAMPLE_TYPE ComputeMultisampleType( int nSampleCount );
	void SetPresentParameters( void* hWnd, int nAdapter, const ShaderDeviceInfo_t &info );
	bool CreateD3DDevice( void* pHWnd, int nAdapter, const ShaderDeviceInfo_t &info );
	IDirect3DDevice9 *InvokeCreateDevice( void* hWnd, int nAdapter, DWORD deviceCreationFlags );
	void DetectQuerySupport( IDirect3DDevice9 *pD3DDevice );
	bool TryDeviceReset();
	bool m_bIsMinimized;
};

inline bool CShaderDeviceDx8::IsDeactivated() const
{
	return ( m_DeviceState != DEVICE_STATE_OK ) || m_bQueuedDeviceLost || m_numReleaseResourcesRefCount;
}

extern CShaderDeviceDx8 *g_pShaderDeviceDx8;

#endif // SHADERDEVICEDX8_H
