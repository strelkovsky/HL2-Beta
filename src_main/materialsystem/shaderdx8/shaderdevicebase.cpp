//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// $NoKeywords: $
//
//===========================================================================//

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef ARRAYSIZE
#include "shaderdevicebase.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "vstdlib/icommandline.h"
#include "KeyValues.h"
#include "Color.h"
#include "shaderapi.h"
#include "ishaderutil.h"
#include "filesystem.h"
#include "vstdlib/strtools.h"

#define SUPPORT_CFG_FILE "dxsupport.cfg"
#define SUPPORT_CFG_OVERRIDE_FILE "dxsupport_override.cfg"

CShaderDeviceMgrBase::CShaderDeviceMgrBase() :
	m_pShaderAPI( NULL ), m_pShaderUtil( NULL ), m_pFileSystem( NULL ),
	m_nAdapter( 0 ), m_nAdapterFlags( 0 ), m_pDXSupport( NULL )
{
}

//-----------------------------------------------------------------------------
// Connect, disconnect
//-----------------------------------------------------------------------------
bool CShaderDeviceMgrBase::Connect( CreateInterfaceFn factory )
{
	if ( !factory )
		return false;

	m_pShaderAPI = (IShaderAPI*)Sys_GetFactoryThis()( SHADERAPI_INTERFACE_VERSION, NULL );
	m_pShaderUtil = (IShaderUtil*)factory( SHADER_UTIL_INTERFACE_VERSION, NULL );
	m_pFileSystem = (IFileSystem*)factory( FILESYSTEM_INTERFACE_VERSION, NULL );
	return m_pShaderAPI && m_pShaderUtil && m_pFileSystem;
}

void CShaderDeviceMgrBase::Disconnect()
{
	m_pShaderAPI = NULL;
	m_pShaderUtil = NULL;
	m_pFileSystem = NULL;
	m_ModeChangeCallbacks.Purge();
	ReleaseDXSupportKeyValues();
}

void CShaderDeviceMgrBase::ReleaseDXSupportKeyValues()
{
	m_Adapters.Purge();
	if ( m_pDXSupport )
	{
		m_pDXSupport->deleteThis();
		m_pDXSupport = NULL;
	}
}

void *CShaderDeviceMgrBase::QueryInterface( const char *pInterfaceName )
{
	if ( !Q_stricmp( pInterfaceName, SHADER_DEVICE_MGR_INTERFACE_VERSION ) )
		return ( IShaderDeviceMgr* )this;
	if ( !Q_stricmp( pInterfaceName, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION ) )
		return Sys_GetFactoryThis()( MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, NULL );
	return NULL;
}

bool CShaderDeviceMgrBase::SetAdapter( int nAdapter, int nFlags )
{
	m_nAdapter = nAdapter;
	m_nAdapterFlags = nFlags;
	return true;
}

InitReturnVal_t CShaderDeviceMgrBase::Init()
{
	ReadDXSupportKeyValues( m_pFileSystem );
	if ( !m_pShaderAPI->Init( m_pShaderUtil, m_pFileSystem, m_nAdapter, m_nAdapterFlags ) )
	{
		m_pShaderAPI->Shutdown();
		return INIT_FAILED;
	}
	return INIT_OK;
}

void CShaderDeviceMgrBase::Shutdown()
{
	m_pShaderAPI->Shutdown();
	m_Adapters.Purge();
}

int CShaderDeviceMgrBase::GetAdapterCount() const
{
	return m_Adapters.Count();
}

const HardwareCaps_t& CShaderDeviceMgrBase::GetHardwareCaps( int nAdapter ) const
{
	Assert( ( nAdapter >= 0 ) && ( nAdapter < GetAdapterCount() ) );
	return m_Adapters[nAdapter].m_ActualCaps;
}

void CShaderDeviceMgrBase::GetAdapterInfo( int nAdapter, MaterialAdapterInfo_t &info ) const
{
	memset( &info, 0, sizeof( info ) );
	if ( nAdapter < 0 || nAdapter >= GetAdapterCount() )
		return;

	const HardwareCaps_t &caps = GetHardwareCaps( nAdapter );
	if ( caps.m_bDeviceOk )
		info = caps;
}

int CShaderDeviceMgrBase::GetVidMemBytes( int nAdapter ) const
{
	return GetHardwareCaps( nAdapter ).m_TextureMemorySize;
}

int CShaderDeviceMgrBase::GetModeCount( int nAdapter ) const
{
	return m_pShaderAPI->GetModeCount( nAdapter );
}

static void ConvertModeStruct( ShaderDisplayMode_t *pInfo, const MaterialVideoMode_t &mode )
{
	pInfo->m_nWidth = mode.m_Width;
	pInfo->m_nHeight = mode.m_Height;
	pInfo->m_Format = mode.m_Format;
	pInfo->m_nRefreshRateNumerator = mode.m_RefreshRate;
	pInfo->m_nRefreshRateDenominator = mode.m_RefreshRate ? 1 : 0;
}

void CShaderDeviceMgrBase::GetModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter, int nMode ) const
{
	MaterialVideoMode_t mode = {};
	m_pShaderAPI->GetModeInfo( nAdapter, nMode, mode );
	ConvertModeStruct( pInfo, mode );
}

void CShaderDeviceMgrBase::GetCurrentModeInfo( ShaderDisplayMode_t *pInfo, int nAdapter ) const
{
	MaterialVideoMode_t mode = {};
	m_pShaderAPI->GetDisplayMode( mode );
	ConvertModeStruct( pInfo, mode );
}

CreateInterfaceFn CShaderDeviceMgrBase::SetMode( void *hWnd, int nAdapter, const ShaderDeviceInfo_t &info )
{
	const ShaderDisplayMode_t &display = info.m_DisplayMode;
	if ( nAdapter != m_nAdapter || info.m_nVersion != SHADER_DEVICE_INFO_VERSION ||
		 display.m_nVersion != SHADER_DISPLAY_MODE_VERSION )
		return NULL;

	MaterialVideoMode_t mode;
	mode.m_Width = display.m_nWidth;
	mode.m_Height = display.m_nHeight;
	mode.m_Format = display.m_Format;
	mode.m_RefreshRate = display.m_nRefreshRateDenominator ? display.m_nRefreshRateNumerator / display.m_nRefreshRateDenominator : 0;

	int flags = 0;
	if ( info.m_bWindowed ) flags |= MATERIAL_VIDEO_MODE_WINDOWED;
	if ( info.m_bResizing ) flags |= MATERIAL_VIDEO_MODE_RESIZING;
	if ( info.m_bUsingMultipleWindows ) flags |= MATERIAL_VIDEO_MODE_PARENT_WINDOW;
	if ( !info.m_bWaitForVSync ) flags |= MATERIAL_VIDEO_MODE_NO_WAIT_FOR_VSYNC;
	if ( info.m_nAASamples > 1 ) flags |= MATERIAL_VIDEO_MODE_ANTIALIAS;
	if ( info.m_bSoftwareTL ) flags |= MATERIAL_VIDEO_MODE_SOFTWARE_TL;
	if ( info.m_bPreloadShaders ) flags |= MATERIAL_VIDEO_MODE_PRELOAD_SHADERS;
	if ( info.m_bQuitAfterPreload ) flags |= MATERIAL_VIDEO_MODE_QUIT_AFTER_PRELOAD;

	if ( !m_pShaderAPI->SetMode( hWnd, mode, flags, info.m_nAASamples ) )
		return NULL;

	InvokeModeChangeCallbacks();
	return ShaderInterfaceFactory;
}

static inline int ReadHexValue( KeyValues *pVal, const char *pName )
{
	// The UCRT strtod used by KeyValues also accepts 0x-prefixed IDs.
	if ( pVal->GetDataType( pName ) == KeyValues::TYPE_FLOAT )
		return pVal->GetInt( pName );

	const char *pString = pVal->GetString( pName, NULL );
	if (!pString)
	{
		return -1;
	}

	char *pTemp;
	int nVal = strtol( pString, &pTemp, 16 );
	return (pTemp != pString) ? nVal : -1;
}

static bool ReadBool( KeyValues *pGroup, const char *pKeyName, bool bDefault )
{
	int nVal = pGroup->GetInt( pKeyName, -1 );
	if ( nVal != -1 )
	{
		//		Warning( "\t%s = %s\n", pKeyName, (nVal != false) ? "true" : "false" );
		return (nVal != false);
	}
	return bDefault;
}


//-----------------------------------------------------------------------------
// Utility method to copy over a keyvalue
//-----------------------------------------------------------------------------
static void AddKey( KeyValues *pDest, KeyValues *pSrc )
{
	// Note this will replace already-existing values
	switch( pSrc->GetDataType() )
	{
	case KeyValues::TYPE_NONE:
		break;
	case KeyValues::TYPE_STRING:
		pDest->SetString( pSrc->GetName(), pSrc->GetString() );
		break;
	case KeyValues::TYPE_INT:
		pDest->SetInt( pSrc->GetName(), pSrc->GetInt() );
		break;
	case KeyValues::TYPE_FLOAT:
		pDest->SetFloat( pSrc->GetName(), pSrc->GetFloat() );
		break;
	case KeyValues::TYPE_PTR:
		pDest->SetPtr( pSrc->GetName(), pSrc->GetPtr() );
		break;
	case KeyValues::TYPE_WSTRING:
		pDest->SetWString( pSrc->GetName(), pSrc->GetWString( NULL ) );
		break;
	case KeyValues::TYPE_COLOR:
		pDest->SetColor( pSrc->GetName(), pSrc->GetColor() );
		break;
	default:
		Assert( 0 );
		break;
	}
}

//-----------------------------------------------------------------------------
// Finds if we have a dxlevel-specific config in the support keyvalues
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindDXLevelSpecificConfig( KeyValues *pKeyValues, int nDxLevel )
{
	KeyValues *pGroup = pKeyValues->GetFirstSubKey();
	for( pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		int nFoundDxLevel = pGroup->GetInt( "name", 0 );
		if( nFoundDxLevel == nDxLevel )
			return pGroup;
	}

	return NULL;
}

//-----------------------------------------------------------------------------
// Finds if we have a dxlevel and vendor-specific config in the support keyvalues
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindDXLevelAndVendorSpecificConfig( KeyValues *pKeyValues, int nDxLevel, int nVendorID )
{
	KeyValues *pGroup = pKeyValues->GetFirstSubKey();
	for( pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		int nFoundDxLevel = pGroup->GetInt( "name", 0 );
		int nFoundVendorID = ReadHexValue( pGroup, "VendorID" );
		if( nFoundDxLevel == nDxLevel && nFoundVendorID == nVendorID )
			return pGroup;
	}

	return NULL;
}

//-----------------------------------------------------------------------------
// Finds if we have a vendor-specific config in the support keyvalues
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindCPUSpecificConfig( KeyValues *pKeyValues, int nCPUMhz, bool bAMD )
{
	for( KeyValues *pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		const char *pName = pGroup->GetString( "name", NULL );
		if ( !pName )
			continue;

		if ( ( bAMD && Q_stristr( pName, "AMD" ) ) ||
			( !bAMD && Q_stristr( pName, "Intel" ) ) )
		{
			int nMinMegahertz = pGroup->GetInt( "min megahertz", -1 );
			int nMaxMegahertz = pGroup->GetInt( "max megahertz", -1 );
			if( nMinMegahertz == -1 || nMaxMegahertz == -1 )
				continue;

			if( nMinMegahertz <= nCPUMhz && nCPUMhz < nMaxMegahertz )
				return pGroup;
		}
	}
	return NULL;
}


//-----------------------------------------------------------------------------
// Finds if we have a vendor-specific config in the support keyvalues
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindCardSpecificConfig( KeyValues *pKeyValues, int nVendorId, int nDeviceId )
{
	KeyValues *pGroup = pKeyValues->GetFirstSubKey();
	for( pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		int nFoundVendorId = ReadHexValue( pGroup, "VendorID" );
		int nFoundDeviceIdMin = ReadHexValue( pGroup, "MinDeviceID" );
		int nFoundDeviceIdMax = ReadHexValue( pGroup, "MaxDeviceID" );
		if ( nFoundVendorId == nVendorId && nDeviceId >= nFoundDeviceIdMin && nDeviceId <= nFoundDeviceIdMax )
			return pGroup;
	}

	return NULL;
}


//-----------------------------------------------------------------------------
// Finds if we have a vendor-specific config in the support keyvalues
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindMemorySpecificConfig( KeyValues *pKeyValues, int nSystemRamMB )
{
	for( KeyValues *pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		// Used to help us debug this code
//		const char *pDebugName = pGroup->GetString( "name", "blah" );

		int nMinMB = pGroup->GetInt( "min megabytes", -1 );
		int nMaxMB = pGroup->GetInt( "max megabytes", -1 );
		if ( nMinMB == -1 || nMaxMB == -1 )
			continue;

		if ( nMinMB <= nSystemRamMB && nSystemRamMB < nMaxMB )
			return pGroup;
	}
	return NULL;
}


//-----------------------------------------------------------------------------
// Finds if we have a texture mem size specific config
//-----------------------------------------------------------------------------
KeyValues *CShaderDeviceMgrBase::FindVidMemSpecificConfig( KeyValues *pKeyValues, int nVideoRamMB )
{
	for( KeyValues *pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		int nMinMB = pGroup->GetInt( "min megatexels", -1 );
		int nMaxMB = pGroup->GetInt( "max megatexels", -1 );
		if ( nMinMB == -1 || nMaxMB == -1 )
			continue;

		if ( nMinMB <= nVideoRamMB && nVideoRamMB < nMaxMB )
			return pGroup;
	}
	return NULL;
}


//-----------------------------------------------------------------------------
// Reads in the dxsupport.cfg keyvalues
//-----------------------------------------------------------------------------
static void OverrideValues_R( KeyValues *pDest, KeyValues *pSrc )
{
	for ( KeyValues *pValue = pSrc->GetFirstSubKey(); pValue; pValue = pValue->GetNextKey() )
	{
		if ( pValue->GetDataType() != KeyValues::TYPE_NONE )
		{
			AddKey( pDest, pValue );
			continue;
		}

		KeyValues *pDestDir = pDest->FindKey( pValue->GetName() );
		if ( pDestDir && pDestDir->GetDataType() == KeyValues::TYPE_NONE )
		{
			OverrideValues_R( pDestDir, pValue );
		}
	}
}

static KeyValues * FindMatchingGroup( KeyValues *pSrc, KeyValues *pMatch )
{
	KeyValues *pMatchSubKey = pMatch->FindKey( "name" );
	bool bHasSubKey = ( pMatchSubKey && ( pMatchSubKey->GetDataType() != KeyValues::TYPE_NONE ) );
	const char *name = bHasSubKey ? pMatchSubKey->GetString() : NULL;
	int nMatchVendorID = ReadHexValue( pMatch, "VendorID" );
	int nMatchMinDeviceID = ReadHexValue( pMatch, "MinDeviceID" );
	int nMatchMaxDeviceID = ReadHexValue( pMatch, "MaxDeviceID" );

	KeyValues *pSrcGroup = NULL;
	for ( pSrcGroup = pSrc->GetFirstSubKey(); pSrcGroup; pSrcGroup = pSrcGroup->GetNextKey() )
	{
		if ( pSrcGroup->GetDataType() != KeyValues::TYPE_NONE )
			continue;
		if ( name )
		{
			KeyValues *pSrcGroupName = pSrcGroup->FindKey( "name" );
			if ( !pSrcGroupName || Q_stricmp( pSrcGroupName->GetString(), name ) )
				continue;
		}

		if ( nMatchVendorID >= 0 )
		{
			int nVendorID = ReadHexValue( pSrcGroup, "VendorID" );
			if ( nMatchVendorID != nVendorID )
				continue;
		}

		if ( nMatchMinDeviceID >= 0 && nMatchMaxDeviceID >= 0 )
		{
			int nMinDeviceID = ReadHexValue( pSrcGroup, "MinDeviceID" );
			int nMaxDeviceID = ReadHexValue( pSrcGroup, "MaxDeviceID" );
			if ( nMinDeviceID < 0 || nMaxDeviceID < 0 )
				continue;

			if ( nMatchMinDeviceID > nMinDeviceID || nMatchMaxDeviceID < nMaxDeviceID )
				continue;
		}

		return pSrcGroup;
	}
	return NULL;
}

static void OverrideKeyValues( KeyValues *pDst, KeyValues *pSrc )
{
	KeyValues *pSrcGroup = NULL;
	for ( pSrcGroup = pSrc->GetFirstSubKey(); pSrcGroup; pSrcGroup = pSrcGroup->GetNextKey() )
	{
		if ( pSrcGroup->GetDataType() != KeyValues::TYPE_NONE )
			continue;
		// Match each group in pSrc to one in pDst containing the same "name" value:
		KeyValues * pDstGroup = FindMatchingGroup( pDst, pSrcGroup );
		Assert( pDstGroup );
		if ( pDstGroup )
		{
			OverrideValues_R( pDstGroup, pSrcGroup );
		}
	}

}

KeyValues *CShaderDeviceMgrBase::ReadDXSupportKeyValues( IBaseFileSystem *pFileSystem )
{
	if ( !pFileSystem || CommandLine()->CheckParm( "-ignoredxsupportcfg" ) )
		return NULL;

	if ( m_pDXSupport )
		return m_pDXSupport;

	KeyValues *pCfg = new KeyValues( "dxsupport" );

	const char *pPathID = "EXECUTABLE_PATH";

	// First try to read a game-specific config, if it exists
	if ( !pCfg->LoadFromFile( pFileSystem, SUPPORT_CFG_FILE, pPathID ) )
	{
		pCfg->deleteThis();
		return NULL;
	}

	// Is there a mod-specific override file?
	KeyValues *pOverride = new KeyValues( "dxsupport_override" );
	if ( pOverride->LoadFromFile( pFileSystem, SUPPORT_CFG_OVERRIDE_FILE, "GAME" ) )
	{
		OverrideKeyValues( pCfg, pOverride );
	}
	pOverride->deleteThis();

	m_pDXSupport = pCfg;
	return pCfg;
}

void CShaderDeviceMgrBase::ReadDXSupportLevels( HardwareCaps_t &caps ) const
{
	// See if the file tells us otherwise
	KeyValues *pCfg = m_pDXSupport;
	if ( !pCfg )
		return;

	KeyValues *pDeviceKeyValues = FindCardSpecificConfig( pCfg, caps.m_VendorID, caps.m_DeviceID );
	if ( pDeviceKeyValues )
	{
		// First, set the max dx level
		int nMaxDXSupportLevel = pDeviceKeyValues->GetInt( "MaxDXLevel", 0 );
		if ( nMaxDXSupportLevel > 0 )
		{
			caps.m_nMaxDXSupportLevel = min( nMaxDXSupportLevel, caps.m_nMaxDXSupportLevel );
		}

		// Next, set the preferred dx level
		int nDXSupportLevel = pDeviceKeyValues->GetInt( "DXLevel", 0 );
		if ( nDXSupportLevel > 0 )
		{
			caps.m_nDXSupportLevel = min( nDXSupportLevel, caps.m_nMaxDXSupportLevel );
		}
		else
		{
			caps.m_nDXSupportLevel = caps.m_nMaxDXSupportLevel;
		}
	}
}


//-----------------------------------------------------------------------------
// Loads the hardware caps, for cases in which the D3D caps lie or where we need to augment the caps
//-----------------------------------------------------------------------------
void CShaderDeviceMgrBase::LoadHardwareCaps( KeyValues *pGroup, HardwareCaps_t &caps )
{
	if( !pGroup )
		return;

	caps.m_UseFastClipping = ReadBool( pGroup, "NoUserClipPlanes", caps.m_UseFastClipping );
	caps.m_bNeedsATICentroidHack = ReadBool( pGroup, "CentroidHack", caps.m_bNeedsATICentroidHack );
	caps.m_bDisableShaderOptimizations = ReadBool( pGroup, "DisableShaderOptimizations", caps.m_bDisableShaderOptimizations );
}


//-----------------------------------------------------------------------------
// Reads in the hardware caps from the dxsupport.cfg file
//-----------------------------------------------------------------------------
void CShaderDeviceMgrBase::ReadHardwareCaps( HardwareCaps_t &caps, int nDxLevel )
{
	KeyValues *pCfg = m_pDXSupport;
	if ( !pCfg )
		return;

	// Next, read the hardware caps for that dx support level.
	KeyValues *pDxLevelKeyValues = FindDXLevelSpecificConfig( pCfg, nDxLevel );
	// Look for a vendor specific line for a given dxlevel.
	KeyValues *pDXLevelAndVendorKeyValue = FindDXLevelAndVendorSpecificConfig( pCfg, nDxLevel, caps.m_VendorID );
	// Finally, override the hardware caps based on the specific card
	KeyValues *pCardKeyValues = FindCardSpecificConfig( pCfg, caps.m_VendorID, caps.m_DeviceID );

	// Apply
	if( pCardKeyValues && ReadHexValue( pCardKeyValues, "MinDeviceID" ) == 0 && ReadHexValue( pCardKeyValues, "MaxDeviceID" ) == 0xffff )
	{
		// The card specific case is a catch all for device ids, so run it before running the dxlevel and card specific stuff.
		LoadHardwareCaps( pDxLevelKeyValues, caps );
		LoadHardwareCaps( pCardKeyValues, caps );
		LoadHardwareCaps( pDXLevelAndVendorKeyValue, caps );
	}
	else
	{
		// The card specific case is a small range of cards, so run it last to override all other configs.
		LoadHardwareCaps( pDxLevelKeyValues, caps );
		// don't run this one since we have a specific config for this card.
		//		LoadHardwareCaps( pDXLevelAndVendorKeyValue, caps );
		LoadHardwareCaps( pCardKeyValues, caps );
	}
}


void CShaderDeviceMgrBase::LoadConfig( KeyValues *pKeyValues, KeyValues *pConfiguration )
{
	if( !pKeyValues )
		return;

	if( CommandLine()->FindParm( "-debugdxsupport" ) )
	{
		CUtlBuffer tmpBuf;
		pKeyValues->RecursiveSaveToFile( tmpBuf, 0 );
		Warning( "%s\n", ( const char * )tmpBuf.Base() );
	}
	for( KeyValues *pGroup = pKeyValues->GetFirstSubKey(); pGroup; pGroup = pGroup->GetNextKey() )
	{
		AddKey( pConfiguration, pGroup );
	}
}


//-----------------------------------------------------------------------------
// Computes amount of ram
//-----------------------------------------------------------------------------
static unsigned long GetRam()
{
	MEMORYSTATUS stat;
	GlobalMemoryStatus( &stat );
	return (stat.dwTotalPhys / (1024 * 1024));
}


//-----------------------------------------------------------------------------
// Gets the recommended configuration associated with a particular dx level
//-----------------------------------------------------------------------------
bool CShaderDeviceMgrBase::GetRecommendedConfigurationInfo( int nAdapter, int nDXLevel, KeyValues *pConfiguration )
{
	if ( !pConfiguration || nAdapter < 0 || nAdapter >= GetAdapterCount() )
		return false;

	MaterialAdapterInfo_t info;
	GetAdapterInfo( nAdapter, info );
	int nVendorID = info.m_VendorID;
	int nDeviceID = info.m_DeviceID;
	if ( nDXLevel == 0 )
	{
		nDXLevel = info.m_nDXSupportLevel;
	}
	nDXLevel = GetClosestActualDXLevel( nDXLevel );
	if ( nDXLevel > info.m_nMaxDXSupportLevel )
		return false;

	KeyValues *pCfg = ReadDXSupportKeyValues( m_pFileSystem );
	if ( !pCfg )
		return true;

	// Look for a dxlevel specific line
	KeyValues *pDxLevelKeyValues = FindDXLevelSpecificConfig( pCfg, nDXLevel );
	// Look for a vendor specific line for a given dxlevel.
	KeyValues *pDXLevelAndVendorKeyValue = FindDXLevelAndVendorSpecificConfig( pCfg, nDXLevel, nVendorID );
	// Next, override with device-specific overrides
	KeyValues *pCardKeyValues = FindCardSpecificConfig( pCfg, nVendorID, nDeviceID );

	// Apply
	if ( pCardKeyValues && ReadHexValue( pCardKeyValues, "MinDeviceID" ) == 0 && ReadHexValue( pCardKeyValues, "MaxDeviceID" ) == 0xffff )
	{
		// The card specific case is a catch all for device ids, so run it before running the dxlevel and card specific stuff.
		LoadConfig( pDxLevelKeyValues, pConfiguration );
		LoadConfig( pCardKeyValues, pConfiguration );
		LoadConfig( pDXLevelAndVendorKeyValue, pConfiguration );
	}
	else
	{
		// The card specific case is a small range of cards, so run it last to override all other configs.
		LoadConfig( pDxLevelKeyValues, pConfiguration );
		// don't run this one since we have a specific config for this card.
		//		LoadConfig( pDXLevelAndVendorKeyValue, pConfiguration );
		LoadConfig( pCardKeyValues, pConfiguration );
	}

	// Next, override with cpu-speed based overrides
	const CPUInformation& pi = GetCPUInformation();
	int nCPUSpeedMhz = (int)(pi.m_Speed / 1000000.0f);
	bool bAMD = Q_stristr( pi.m_szProcessorID, "amd" ) != NULL;
	DevMsg( "cpu speed %d MHz %s\n", nCPUSpeedMhz, pi.m_szProcessorID );
	KeyValues *pCPUKeyValues = FindCPUSpecificConfig( pCfg, nCPUSpeedMhz, bAMD );
	LoadConfig( pCPUKeyValues, pConfiguration );

	// override with system memory-size based overrides
	int nSystemMB = GetRam();
	DevMsg( "%d MB of system RAM\n", nSystemMB );
	KeyValues *pMemoryKeyValues = FindMemorySpecificConfig( pCfg, nSystemMB );
	LoadConfig( pMemoryKeyValues, pConfiguration );

	// override with texture memory-size based overrides
	int nTextureMemorySize = GetVidMemBytes( nAdapter );
	int vidMemMB = nTextureMemorySize / ( 1024 * 1024 );
	KeyValues *pVidMemKeyValues = FindVidMemSpecificConfig( pCfg, vidMemMB );
	if ( pVidMemKeyValues )
	{
		if ( CommandLine()->FindParm( "-debugdxsupport" ) )
		{
			CUtlBuffer tmpBuf;
			pVidMemKeyValues->RecursiveSaveToFile( tmpBuf, 0 );
			Warning( "pVidMemKeyValues\n%s\n", ( const char * )tmpBuf.Base() );
		}
		KeyValues *pMatPicmipKeyValue = pVidMemKeyValues->FindKey( "ConVar.mat_picmip", false );

		// FIXME: Man, is this brutal. If it wasn't 1 day till orange box ship, I'd do something in dxsupport maybe
		if ( pMatPicmipKeyValue && ( ( nDXLevel == info.m_nMaxDXSupportLevel ) || ( vidMemMB < 100 ) ) )
		{
			KeyValues *pConfigMatPicMip = pConfiguration->FindKey( "ConVar.mat_picmip", false );
			int newPicMip = pMatPicmipKeyValue->GetInt();
			int oldPicMip = pConfigMatPicMip ? pConfigMatPicMip->GetInt() : 0;
			pConfiguration->SetInt( "ConVar.mat_picmip", max( newPicMip, oldPicMip ) );
		}
	}

	// Hack to slam the mat_dxlevel ConVar to match the requested dxlevel
	pConfiguration->SetInt( "ConVar.mat_dxlevel", nDXLevel );

	if ( CommandLine()->FindParm( "-debugdxsupport" ) )
	{
		CUtlBuffer tmpBuf;
		pConfiguration->RecursiveSaveToFile( tmpBuf, 0 );
		Warning( "final config:\n%s\n", ( const char * )tmpBuf.Base() );
	}

	return true;
}

int CShaderDeviceMgrBase::GetClosestActualDXLevel( int nDxLevel ) const
{
	if ( nDxLevel <= 69 )
		return 60;
	if ( nDxLevel <= 79 )
		return 70;
	if ( nDxLevel == 80 )
		return 80;
	if ( nDxLevel <= 89 )
		return 81;
	if ( nDxLevel <= 94 )
		return 90;
	if ( nDxLevel <= 99 )
		return 95;
	return 100;
}

void CShaderDeviceMgrBase::AddModeChangeCallback( ShaderModeChangeCallbackFunc_t func )
{
	Assert( func && m_ModeChangeCallbacks.Find( func ) < 0 );
	m_ModeChangeCallbacks.AddToTail( func );
}

void CShaderDeviceMgrBase::RemoveModeChangeCallback( ShaderModeChangeCallbackFunc_t func )
{
	m_ModeChangeCallbacks.FindAndRemove( func );
}

void CShaderDeviceMgrBase::InvokeModeChangeCallbacks()
{
	int nCount = m_ModeChangeCallbacks.Count();
	for ( int i = 0; i < nCount; ++i )
	{
		m_ModeChangeCallbacks[i]();
	}
}


//-----------------------------------------------------------------------------
// Factory to return from SetMode
//-----------------------------------------------------------------------------
void* CShaderDeviceMgrBase::ShaderInterfaceFactory( const char *pInterfaceName, int *pReturnCode )
{
	if ( !Q_stricmp( pInterfaceName, SHADER_DEVICE_INTERFACE_VERSION ) )
		return Sys_GetFactoryThis()( SHADER_DEVICE_INTERFACE_VERSION, pReturnCode );
	if ( !Q_stricmp( pInterfaceName, SHADERAPI_INTERFACE_VERSION ) )
		return Sys_GetFactoryThis()( SHADERAPI_INTERFACE_VERSION, pReturnCode );
	if ( !Q_stricmp( pInterfaceName, SHADERSHADOW_INTERFACE_VERSION ) )
		return Sys_GetFactoryThis()( SHADERSHADOW_INTERFACE_VERSION, pReturnCode );

	if ( pReturnCode )
	{
		*pReturnCode = IFACE_FAILED;
	}
	return NULL;
}
