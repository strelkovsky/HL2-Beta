//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//
//===========================================================================//

#ifndef SHADERDEVICEBASE_H
#define SHADERDEVICEBASE_H

#ifdef _WIN32
#pragma once
#endif


#include "shaderapi/IShaderDevice.h"
#include "utlvector.h"
#include "hardwareconfig.h"

class IShaderAPI;
class IShaderUtil;
class IBaseFileSystem;

//-----------------------------------------------------------------------------
// The Base implementation of the shader device manager
//-----------------------------------------------------------------------------
class CShaderDeviceMgrBase : public IShaderDeviceMgr
{
public:
	CShaderDeviceMgrBase();

	// Methods of IAppSystem
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

	// Methods of IShaderDeviceMgr
	virtual int	 GetAdapterCount() const;
	virtual void GetAdapterInfo( int nAdapter, MaterialAdapterInfo_t &info ) const;
	const HardwareCaps_t& GetHardwareCaps( int nAdapter ) const;
	virtual bool GetRecommendedConfigurationInfo( int nAdapter, int nDXLevel, KeyValues *pConfiguration );
	virtual int	 GetModeCount( int nAdapter ) const;
	virtual void GetModeInfo( ShaderDisplayMode_t* pInfo, int nAdapter, int nMode ) const;
	virtual void GetCurrentModeInfo( ShaderDisplayMode_t* pInfo, int nAdapter ) const;
	virtual bool SetAdapter( int nAdapter, int nFlags );
	virtual CreateInterfaceFn SetMode( void *hWnd, int nAdapter, const ShaderDeviceInfo_t& mode );
	virtual void AddModeChangeCallback( ShaderModeChangeCallbackFunc_t func );
	virtual void RemoveModeChangeCallback( ShaderModeChangeCallbackFunc_t func );
	void ReadHardwareCaps( HardwareCaps_t &caps, int nDxLevel );
	void ReadDXSupportLevels( HardwareCaps_t &caps ) const;
	KeyValues *ReadDXSupportKeyValues( IBaseFileSystem *pFileSystem );
	void ReleaseDXSupportKeyValues();
	static KeyValues *FindCardSpecificConfig( KeyValues *pKeyValues, int nVendorID, int nDeviceID );
	int GetClosestActualDXLevel( int nDxLevel ) const;
	void InvokeModeChangeCallbacks();
	static void* ShaderInterfaceFactory( const char *pInterfaceName, int *pReturnCode );

protected:
	struct AdapterInfo_t
	{
		HardwareCaps_t m_ActualCaps;
	};

	CUtlVector< AdapterInfo_t > m_Adapters;

	int GetVidMemBytes( int nAdapter ) const;
	IShaderAPI *m_pShaderAPI;
	IShaderUtil *m_pShaderUtil;
	IBaseFileSystem *m_pFileSystem;
	int m_nAdapter;
	int m_nAdapterFlags;
	CUtlVector< ShaderModeChangeCallbackFunc_t > m_ModeChangeCallbacks;

private:
	void LoadHardwareCaps( KeyValues *pGroup, HardwareCaps_t &caps );
	void LoadConfig( KeyValues *pKeyValues, KeyValues *pConfiguration );
	KeyValues *FindDXLevelSpecificConfig( KeyValues *pKeyValues, int nDxLevel );
	KeyValues *FindDXLevelAndVendorSpecificConfig( KeyValues *pKeyValues, int nDxLevel, int nVendorID );
	KeyValues *FindCPUSpecificConfig( KeyValues *pKeyValues, int nCPUMhz, bool bAMD );
	KeyValues *FindMemorySpecificConfig( KeyValues *pKeyValues, int nSystemRamMB );
	KeyValues *FindVidMemSpecificConfig( KeyValues *pKeyValues, int nVideoRamMB );

	KeyValues *m_pDXSupport;
};


//-----------------------------------------------------------------------------
// The Base implementation of the shader device
//-----------------------------------------------------------------------------
class CShaderDeviceBase : public IShaderDevice
{
public:
	virtual int StencilBufferBits() const { return 0; }
	virtual bool IsAAEnabled() const { return false; }
	virtual IShaderBuffer* CompileShader( const char *pProgram, size_t nBufLen, const char *pShaderVersion ) { return NULL; }
	virtual VertexShaderHandle_t CreateVertexShader( IShaderBuffer* pShaderBuffer ) { return VERTEX_SHADER_HANDLE_INVALID; }
	virtual void DestroyVertexShader( VertexShaderHandle_t hShader ) { }
	virtual GeometryShaderHandle_t CreateGeometryShader( IShaderBuffer* pShaderBuffer ) { return GEOMETRY_SHADER_HANDLE_INVALID; }
	virtual void DestroyGeometryShader( GeometryShaderHandle_t hShader ) { }
	virtual PixelShaderHandle_t CreatePixelShader( IShaderBuffer* pShaderBuffer ) { return PIXEL_SHADER_HANDLE_INVALID; }
	virtual void DestroyPixelShader( PixelShaderHandle_t hShader ) { }
	virtual IVertexBuffer *CreateVertexBuffer( ShaderBufferType_t type, uint64 fmt, int nVertexCount, const char *pBudgetGroup ) { return NULL; }
	virtual void DestroyVertexBuffer( IVertexBuffer *pVertexBuffer ) { }
	virtual IIndexBuffer *CreateIndexBuffer( ShaderBufferType_t bufferType, MaterialIndexFormat_t fmt, int nIndexCount, const char *pBudgetGroup ) { return NULL; }
	virtual void DestroyIndexBuffer( IIndexBuffer *pIndexBuffer ) { }
	virtual IVertexBuffer *GetDynamicVertexBuffer( int nStreamID, uint64 vertexFormat, bool bBuffered = true ) { return NULL; }
	virtual IIndexBuffer *GetDynamicIndexBuffer( MaterialIndexFormat_t fmt, bool bBuffered = true ) { return NULL; }
	virtual void EnableNonInteractiveMode( MaterialNonInteractiveMode_t mode, ShaderNonInteractiveInfo_t *pInfo = NULL ) { }
	virtual void RefreshFrontBufferNonInteractive( ) { }
};

//-----------------------------------------------------------------------------
// Helper class to reduce code related to shader buffers
//-----------------------------------------------------------------------------
template< class T >
class CShaderBuffer : public IShaderBuffer
{
public:
	CShaderBuffer( T *pBlob ) : m_pBlob( pBlob ) {}

	virtual size_t GetSize() const
	{
		return m_pBlob ? m_pBlob->GetBufferSize() : 0;
	}

	virtual const void* GetBits() const
	{
		return m_pBlob ? m_pBlob->GetBufferPointer() : NULL;
	}

	virtual void Release()
	{
		if ( m_pBlob )
		{
			m_pBlob->Release();
		}
		delete this;
	}

private:
	T *m_pBlob;
};



#endif // SHADERDEVICEBASE_H
