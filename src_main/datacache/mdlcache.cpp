//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// model loading and caching
//
//===========================================================================//

#include "tier3/tier3.h"
#include "datacache/idatacache.h"
#include "datacache/imdlcache.h"
#include "filesystem.h"
#include "istudiorender.h"
#include "studio.h"
#include "optimize.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "vphysics_interface.h"
#include "phyfile.h"
#include "vphysics/modelconvert.h"
#include "tier1/strtools.h"
#include "tier0/threadtools.h"
#include "utldict.h"
#include "utllinkedlist.h"
#include "utlmap.h"
#include "../engine/vtx7_converter.h"
#include "../engine/mdl44_sequence.h"
#include "tier0/memdbgon.h"

#define ERROR_MODEL		"models/error.mdl"
#define IDSTUDIOHEADER	(('T'<<24)+('S'<<16)+('D'<<8)+'I')

#define MakeCacheID( handle, type )	( ( (uint)(handle) << 16 ) | (uint)(type) )
#define HandleFromCacheID( id)		( (MDLHandle_t)((id) >> 16) )
#define TypeFromCacheID( id )		( (MDLCacheDataType_t)((id) & 0xffff) )

enum
{
	STUDIODATA_FLAGS_STUDIOMESH_LOADED	= 0x0001,
	STUDIODATA_FLAGS_VCOLLISION_LOADED	= 0x0002,
	STUDIODATA_ERROR_MODEL				= 0x0004,
	STUDIODATA_FLAGS_NO_STUDIOMESH		= 0x0008,
	STUDIODATA_FLAGS_NO_VERTEX_DATA		= 0x0010,
	STUDIODATA_FLAGS_VCOLLISION_SHARED	= 0x0020,
	STUDIODATA_FLAGS_LOCKED_MDL			= 0x0040,
};

// only models with type "mod_studio" have this data
struct studiodata_t
{
	// The .mdl file
	DataCacheHandle_t	m_MDLCache;

	// the vphysics.dll collision model
	vcollide_t			m_VCollisionData;

	studiohwdata_t		m_HardwareData;

	unsigned short		m_nFlags;

	int					m_nRefCount;

	// pointer to the virtual version of the model
	virtualmodel_t		*m_pVirtualModel;

	// array of cache handles to demand loaded virtual model data
	int					m_nAnimBlockCount;
	DataCacheHandle_t	*m_pAnimBlock;
	DataCacheHandle_t	m_VertexCache;

	int					m_nAutoplaySequenceCount;
	unsigned short		*m_pAutoplaySequenceList;

	void				*m_pUserData;

	int m_nVCollideSize;
};

struct virtualmodel_t
{
	CUtlVector<MDLHandle_t> m_group;
};

static ConVar mod_load_mesh_async( "mod_load_mesh_async", "0" );
static ConVar mod_load_anims_async( "mod_load_anims_async", "0" );
static ConVar mod_load_vcollide_async( "mod_load_vcollide_async", "0" );
static ConVar mod_lock_mdls_on_load( "mod_lock_mdls_on_load", "0" );
static ConVar mod_trace_load( "mod_trace_load", "0" );
#define MdlCacheMsg if ( !mod_trace_load.GetBool() ) {} else Msg

#define MDLCACHE_NONE ((MDLCacheDataType_t)-1)

struct AsyncInfo_t
{
	AsyncInfo_t() : hControl( NULL ), hModel( MDLHANDLE_INVALID ), type( MDLCACHE_NONE ), iAnimBlock( 0 ) {}

	FSAsyncControl_t	hControl;
	MDLHandle_t			hModel;
	MDLCacheDataType_t	type;
	int					iAnimBlock;
};

const int NO_ASYNC = CUtlLinkedList< AsyncInfo_t >::InvalidIndex();

//-------------------------------------

CUtlMap<int, int> g_AsyncInfoMap( 0, 0, DefLessFunc( int ) );

inline int MakeAsyncInfoKey( MDLHandle_t hModel, MDLCacheDataType_t type, int iAnimBlock )
{
	Assert( type <= 7 && iAnimBlock < 8*1024 );
	return ( ( ( (int)hModel) << 16 ) | ( (int)type << 13 ) | iAnimBlock );
}

inline int GetAsyncInfoIndex( MDLHandle_t hModel, MDLCacheDataType_t type, int iAnimBlock = 0 )
{
	int key = MakeAsyncInfoKey( hModel, type, iAnimBlock );
	int i = g_AsyncInfoMap.Find( key );
	if ( i == g_AsyncInfoMap.InvalidIndex() )
	{
		return NO_ASYNC;
	}
	return g_AsyncInfoMap[i];
}

inline int SetAsyncInfoIndex( MDLHandle_t hModel, MDLCacheDataType_t type, int iAnimBlock, int index )
{
	Assert( index == NO_ASYNC || GetAsyncInfoIndex( hModel, type, iAnimBlock ) == NO_ASYNC );
	int key = MakeAsyncInfoKey( hModel, type, iAnimBlock );
	if ( index == NO_ASYNC )
	{
		g_AsyncInfoMap.Remove( key );
	}
	else
	{
		g_AsyncInfoMap.Insert( key, index );
	}

	return index;
}

inline int SetAsyncInfoIndex( MDLHandle_t hModel, MDLCacheDataType_t type, int index )
{
	return SetAsyncInfoIndex( hModel, type, 0, index );
}
//-----------------------------------------------------------------------------
// Implementation of the simple studio data cache (no caching)
//-----------------------------------------------------------------------------
class CMDLCache : public CTier3AppSystem< IMDLCache >, public IStudioDataCache, public CDefaultDataCacheClient
{
	typedef CTier3AppSystem< IMDLCache > BaseClass;

public:
	CMDLCache();

	// Inherited from IAppSystem
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

	// Inherited from IStudioDataCache
	bool VerifyHeaders( studiohdr_t *pStudioHdr );
	vertexFileHeader_t *CacheVertexData( studiohdr_t *pStudioHdr );

	// Inherited from IMDLCache
	virtual MDLHandle_t FindMDL( const char *pMDLRelativePath );
	virtual int AddRef( MDLHandle_t handle );
	virtual int Release( MDLHandle_t handle );
	virtual int GetRef( MDLHandle_t handle );
	virtual void MarkAsLoaded(MDLHandle_t handle);

	virtual studiohdr_t *GetStudioHdr( MDLHandle_t handle );
	virtual studiohwdata_t *GetHardwareData( MDLHandle_t handle );
	virtual vcollide_t *GetVCollide( MDLHandle_t handle ) { return GetVCollideEx( handle, true); }
	virtual vcollide_t *GetVCollideEx( MDLHandle_t handle, bool synchronousLoad = true );
	virtual unsigned char *GetAnimBlock( MDLHandle_t handle, int nBlock );
	virtual virtualmodel_t *GetVirtualModel( MDLHandle_t handle );
	virtual virtualmodel_t *GetVirtualModelFast( const studiohdr_t *pStudioHdr, MDLHandle_t handle );
	virtual int GetAutoplayList( MDLHandle_t handle, unsigned short **pOut );
	virtual void TouchAllData( MDLHandle_t handle );
	virtual void SetUserData( MDLHandle_t handle, void* pData );
	virtual void *GetUserData( MDLHandle_t handle );
	virtual bool IsErrorModel( MDLHandle_t handle );
	virtual void SetCacheNotify( IMDLCacheNotify *pNotify );
	virtual vertexFileHeader_t *GetVertexData( MDLHandle_t handle );
	virtual void Flush( MDLCacheFlush_t nFlushFlags = MDLCACHE_FLUSH_ALL );
	virtual void Flush( MDLHandle_t handle, int nFlushFlags = MDLCACHE_FLUSH_ALL );
	virtual const char *GetModelName( MDLHandle_t handle );

	IDataCacheSection *GetCacheSection( MDLCacheDataType_t type )
	{
		switch ( type )
		{
		case MDLCACHE_STUDIOHWDATA:
		case MDLCACHE_VERTEXES:
			// meshes and vertexes are isolated to their own section
			return m_pMeshCacheSection;

		case MDLCACHE_ANIMBLOCK:
			// anim blocks have their own section
			return m_pAnimBlockCacheSection;

		default:
			// everybody else
			return m_pModelCacheSection;
		}
	}

	void FreeData( MDLCacheDataType_t type, void *pData );
	void CacheData( DataCacheHandle_t *c, void *pData, int size, const char *name, MDLCacheDataType_t type, DataCacheClientID_t id = (DataCacheClientID_t)-1 );
	void *CheckData( DataCacheHandle_t c, MDLCacheDataType_t type );
	void *CheckDataNoTouch( DataCacheHandle_t c, MDLCacheDataType_t type );
	void UncacheData( DataCacheHandle_t c, MDLCacheDataType_t type, bool bLockedOk = false );

	virtual void BeginLock();
	virtual void EndLock();
	virtual int *GetFrameUnlockCounterPtrOLD();
	virtual int *GetFrameUnlockCounterPtr( MDLCacheDataType_t type );

	virtual void FinishPendingLoads();

	// Task switch
	void ReleaseMaterialSystemObjects();
	void RestoreMaterialSystemObjects( int nChangeFlags );
	virtual bool GetVCollideSize( MDLHandle_t handle, int *pVCollideSize );

	virtual void BeginMapLoad();
	virtual void EndMapLoad();

	virtual void InitPreloadData( bool rebuild );
	virtual void ShutdownPreloadData();

	virtual bool IsDataLoaded( MDLHandle_t handle, MDLCacheDataType_t type );

	virtual studiohdr_t *LockStudioHdr( MDLHandle_t handle );
	virtual void UnlockStudioHdr( MDLHandle_t handle );

	virtual bool PreloadModel( MDLHandle_t handle );
	virtual void ResetErrorModelStatus( MDLHandle_t handle );

	virtual void MarkFrame();

private:
	void InitStudioData( MDLHandle_t handle );
	void ShutdownStudioData( MDLHandle_t handle );
	const char *GetActualModelName( MDLHandle_t handle );
	bool ReadMDLFile( MDLHandle_t handle, const char *pMDLFileName, CUtlBuffer &buf );
	void DestroyVCollide( MDLHandle_t handle );
	void UnloadHardwareData( MDLHandle_t handle );
	void FreeAnimBlocks( MDLHandle_t handle );
	void FreeVirtualModel( MDLHandle_t handle );
	void FreeAutoplaySequences( studiodata_t *pStudioData );
	bool LoadData( MDLHandle_t handle, MDLCacheDataType_t type, const char *pFileName, bool bAsync, int nBlock = 0, int nBytes = 0, int nOffset = 0 );
	FSAsyncStatus_t LoadData( const char *pszFilename, const char *pszPathID, void *pDest, int nBytes, int nOffset, bool bAsync, FSAsyncControl_t *pControl );
	int ProcessPendingAsync( int iAsync );
	void ProcessPendingAsyncs( MDLCacheDataType_t type = MDLCACHE_NONE );
	bool ClearAsync( MDLHandle_t handle, MDLCacheDataType_t type, int iAnimBlock, bool bAbort = false );
	virtual bool HandleCacheNotification( const DataCacheNotification_t &notification  );
	virtual bool GetItemName( DataCacheClientID_t clientId, const void *pItem, char *pDest, unsigned nMaxLen  );

	virtual bool GetAsyncLoad( MDLCacheDataType_t type );
	virtual bool SetAsyncLoad( MDLCacheDataType_t type, bool bAsync );
	// Processes raw data (from an I/O source) into the cache. Sets the cache state as expected for bad data.
	bool ProcessDataIntoCache( MDLHandle_t handle, MDLCacheDataType_t type, int iAnimBlock, void *pData, int nDataSize, bool bDataValid );

	void BreakFrameLock( bool bModels = true, bool bMesh = true );
	void RestoreFrameLock();
private:
	IDataCacheSection *m_pModelCacheSection;
	IDataCacheSection *m_pMeshCacheSection;
	IDataCacheSection *m_pAnimBlockCacheSection;

	int m_nModelCacheFrameLocks;
	int m_nMeshCacheFrameLocks;

	CUtlDict< studiodata_t*, MDLHandle_t > m_MDLDict;

	IMDLCacheNotify *m_pCacheNotify;

	CUtlLinkedList< AsyncInfo_t > m_PendingAsyncs;

	CThreadFastMutex m_AsyncMutex;

	bool m_bLostVideoMemory : 1;
	bool m_bConnected : 1;
	bool m_bInitialized : 1;
};

//-----------------------------------------------------------------------------
// Singleton interface
//-----------------------------------------------------------------------------
static CMDLCache g_MDLCache;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CMDLCache, IMDLCache, MDLCACHE_INTERFACE_VERSION, g_MDLCache );
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CMDLCache, IStudioDataCache, STUDIO_DATA_CACHE_INTERFACE_VERSION, g_MDLCache );


//-----------------------------------------------------------------------------
// Task switch
//-----------------------------------------------------------------------------
static void ReleaseMaterialSystemObjects( )
{
	g_MDLCache.ReleaseMaterialSystemObjects();
}

static void RestoreMaterialSystemObjects()
{
	g_MDLCache.RestoreMaterialSystemObjects( 0 );
}


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CMDLCache::CMDLCache() : BaseClass( false )
{
	m_bLostVideoMemory = false;
	m_bConnected = false;
	m_bInitialized = false;
	m_pCacheNotify = NULL;
	m_pModelCacheSection = NULL;
	m_pMeshCacheSection = NULL;
	m_pAnimBlockCacheSection = NULL;
	m_nModelCacheFrameLocks = 0;
	m_nMeshCacheFrameLocks = 0;
}


//-----------------------------------------------------------------------------
// Connect, disconnect
//-----------------------------------------------------------------------------
bool CMDLCache::Connect( CreateInterfaceFn factory )
{
	// Connect can be called twice, because this inherits from 2 appsystems.
	if ( m_bConnected )
		return true;

	if ( !BaseClass::Connect( factory ) )
		return false;

	if ( !g_pFullFileSystem || !g_pDataCache || !g_pMaterialSystemHardwareConfig || !g_pPhysicsCollision || !g_pStudioRender || !g_pMaterialSystem )
		return false;

	m_bConnected = true;
	g_pMaterialSystem->AddReleaseFunc( ::ReleaseMaterialSystemObjects );
	g_pMaterialSystem->AddRestoreFunc( ::RestoreMaterialSystemObjects );

	return true;
}

void CMDLCache::Disconnect()
{
	if ( g_pMaterialSystem && m_bConnected )
	{
		g_pMaterialSystem->RemoveReleaseFunc( ::ReleaseMaterialSystemObjects );
		g_pMaterialSystem->RemoveRestoreFunc( ::RestoreMaterialSystemObjects );
		m_bConnected = false;
	}

	BaseClass::Disconnect();
}


//-----------------------------------------------------------------------------
// Query Interface
//-----------------------------------------------------------------------------
void *CMDLCache::QueryInterface( const char *pInterfaceName )
{
	if (!Q_strncmp(	pInterfaceName, STUDIO_DATA_CACHE_INTERFACE_VERSION, Q_strlen(STUDIO_DATA_CACHE_INTERFACE_VERSION) + 1))
		return (IStudioDataCache*)this;

	if (!Q_strncmp(	pInterfaceName, MDLCACHE_INTERFACE_VERSION, Q_strlen(MDLCACHE_INTERFACE_VERSION) + 1))
		return (IMDLCache*)this;

	return NULL;
}


//-----------------------------------------------------------------------------
// Init/Shutdown
//-----------------------------------------------------------------------------

#define MODEL_CACHE_MODEL_SECTION_NAME		"ModelData"
#define MODEL_CACHE_MESH_SECTION_NAME		"ModelMesh"
#define MODEL_CACHE_ANIMBLOCK_SECTION_NAME	"AnimBlock"

InitReturnVal_t CMDLCache::Init()
{
	// Can be called twice since it inherits from 2 appsystems
	if ( m_bInitialized )
		return INIT_OK;

	InitReturnVal_t nRetVal = BaseClass::Init();
	if ( nRetVal != INIT_OK )
		return nRetVal;

	if ( !m_pModelCacheSection )
	{
		m_pModelCacheSection = g_pDataCache->AddSection( this, MODEL_CACHE_MODEL_SECTION_NAME );
	}

	if ( !m_pMeshCacheSection )
	{
		unsigned int meshLimit = (unsigned)-1;
		DataCacheLimits_t limits( meshLimit, (unsigned)-1, 0, 0 );
		m_pMeshCacheSection = g_pDataCache->AddSection( this, MODEL_CACHE_MESH_SECTION_NAME, limits );
	}

	if ( !m_pAnimBlockCacheSection )
	{
		DataCacheLimits_t limits( (unsigned)-1, (unsigned)-1, 0, 0 );
		m_pAnimBlockCacheSection = g_pDataCache->AddSection( this, MODEL_CACHE_ANIMBLOCK_SECTION_NAME, limits );
	}

	m_bLostVideoMemory = false;
	m_bInitialized = true;
	return INIT_OK;
}

void CMDLCache::Shutdown()
{
	if ( !m_bInitialized )
		return;

	FinishPendingLoads();
	m_bInitialized = false;

	if ( m_pModelCacheSection || m_pMeshCacheSection )
	{
		// Free all MDLs that haven't been cleaned up
		MDLHandle_t i = m_MDLDict.First();
		while ( i != m_MDLDict.InvalidIndex() )
		{
			ShutdownStudioData( i );
			i = m_MDLDict.Next( i );
		}

		m_MDLDict.Purge();

		if ( m_pModelCacheSection )
		{
			g_pDataCache->RemoveSection( MODEL_CACHE_MODEL_SECTION_NAME );
			m_pModelCacheSection = NULL;
		}
		if ( m_pMeshCacheSection )
		{
			g_pDataCache->RemoveSection( MODEL_CACHE_MESH_SECTION_NAME );
			m_pMeshCacheSection = NULL;
		}
	}

	if ( m_pAnimBlockCacheSection )
	{
		g_pDataCache->RemoveSection( MODEL_CACHE_ANIMBLOCK_SECTION_NAME );
		m_pAnimBlockCacheSection = NULL;
	}

	BaseClass::Shutdown();
}


//-----------------------------------------------------------------------------
// Flushes an MDLHandle_t
//-----------------------------------------------------------------------------
void CMDLCache::Flush( MDLHandle_t handle, int nFlushFlags )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return;

	studiodata_t *pStudioData = m_MDLDict[handle];
	Assert( pStudioData != NULL );

	bool bIgnoreLock = ( nFlushFlags & MDLCACHE_FLUSH_IGNORELOCK ) != 0;

	// release the hardware portion
	if ( nFlushFlags & MDLCACHE_FLUSH_STUDIOHWDATA )
	{
		ClearAsync( handle, MDLCACHE_STUDIOHWDATA, 0, true );
		UnloadHardwareData( handle );
	}

	// free collision
	if ( nFlushFlags & MDLCACHE_FLUSH_VCOLLIDE )
	{
		DestroyVCollide( handle );
	}

	// Free animations
	if ( nFlushFlags & MDLCACHE_FLUSH_VIRTUALMODEL )
	{
		FreeVirtualModel( handle );
	}

	if ( nFlushFlags & MDLCACHE_FLUSH_ANIMBLOCK )
	{
		FreeAnimBlocks( handle );
	}

	if ( nFlushFlags & MDLCACHE_FLUSH_AUTOPLAY )
	{
		// Free autoplay sequences
		FreeAutoplaySequences( pStudioData );
	}

	if ( nFlushFlags & MDLCACHE_FLUSH_STUDIOHDR )
	{
		MdlCacheMsg( "MDLCache: Free studiohdr %s\n", GetModelName( handle ) );

		if ( pStudioData->m_nFlags & STUDIODATA_FLAGS_LOCKED_MDL )
		{
			GetCacheSection( MDLCACHE_STUDIOHDR )->Unlock( pStudioData->m_MDLCache );
			pStudioData->m_nFlags &= ~STUDIODATA_FLAGS_LOCKED_MDL;
		}
		UncacheData( pStudioData->m_MDLCache, MDLCACHE_STUDIOHDR, bIgnoreLock );
		pStudioData->m_MDLCache = NULL;
	}

	if ( nFlushFlags & MDLCACHE_FLUSH_VERTEXES )
	{
		MdlCacheMsg( "MDLCache: Free VVD %s\n", GetModelName( handle ) );

		ClearAsync( handle, MDLCACHE_VERTEXES, 0, true );

		UncacheData( pStudioData->m_VertexCache, MDLCACHE_VERTEXES, bIgnoreLock );
		pStudioData->m_VertexCache = NULL;
	}
}


//-----------------------------------------------------------------------------
// Inits, shuts downs studiodata_t
//-----------------------------------------------------------------------------
void CMDLCache::InitStudioData( MDLHandle_t handle )
{
	Assert( m_MDLDict[handle] == NULL );

	studiodata_t *pStudioData = new studiodata_t;
	m_MDLDict[handle] = pStudioData;
	memset( pStudioData, 0, sizeof( studiodata_t ) );
}

void CMDLCache::ShutdownStudioData( MDLHandle_t handle )
{
	Flush( handle );

	studiodata_t *pStudioData = m_MDLDict[handle];
	Assert( pStudioData != NULL );
	delete pStudioData;
	m_MDLDict[handle] = NULL;
}


//-----------------------------------------------------------------------------
// Sets the cache notify
//-----------------------------------------------------------------------------
void CMDLCache::SetCacheNotify( IMDLCacheNotify *pNotify )
{
	m_pCacheNotify = pNotify;
}


//-----------------------------------------------------------------------------
// Returns the name of the model
//-----------------------------------------------------------------------------
const char *CMDLCache::GetModelName( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return ERROR_MODEL;

	return m_MDLDict.GetElementName( handle );
}


//-----------------------------------------------------------------------------
// Returns the *actual* name of the model (could be an error model)
//-----------------------------------------------------------------------------
const char *CMDLCache::GetActualModelName( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return ERROR_MODEL;

	if ( m_MDLDict[handle]->m_nFlags & STUDIODATA_ERROR_MODEL )
		return ERROR_MODEL;

	return m_MDLDict.GetElementName( handle );
}


//-----------------------------------------------------------------------------
// Finds an MDL
//-----------------------------------------------------------------------------
MDLHandle_t CMDLCache::FindMDL( const char *pMDLRelativePath )
{
	// can't trust provided path
	// ensure provided path correctly resolves (Dictionary is case-insensitive)
	if ( !m_bInitialized || !pMDLRelativePath || !*pMDLRelativePath || strlen( pMDLRelativePath ) >= MAX_PATH )
		return MDLHANDLE_INVALID;

	char szFixedName[MAX_PATH];
	Q_strncpy( szFixedName, pMDLRelativePath, sizeof( szFixedName ) );
	V_FixSlashes( szFixedName, '/' );

	MDLHandle_t handle = m_MDLDict.Find( szFixedName );
	if ( handle == m_MDLDict.InvalidIndex() )
	{
		handle = m_MDLDict.Insert( szFixedName, NULL );
		InitStudioData( handle );
	}

	AddRef( handle );
	return handle;
}

//-----------------------------------------------------------------------------
// Reference counting
//-----------------------------------------------------------------------------
int CMDLCache::AddRef( MDLHandle_t handle )
{
	return m_MDLDict.IsValidIndex( handle ) ? ++m_MDLDict[handle]->m_nRefCount : 0;
}

int CMDLCache::Release( MDLHandle_t handle )
{
	// Deal with shutdown order issues (i.e. datamodel shutting down after mdlcache)
	if ( !m_bInitialized )
		return 0;

	// NOTE: It can be null during shutdown because multiple studiomdls
	// could be referencing the same virtual model
	if ( !m_MDLDict.IsValidIndex( handle ) || !m_MDLDict[handle] )
		return 0;

	Assert( m_MDLDict[handle]->m_nRefCount > 0 );

	int nRefCount = --m_MDLDict[handle]->m_nRefCount;
	if ( nRefCount <= 0 )
	{
		ShutdownStudioData( handle );
		m_MDLDict.RemoveAt( handle );
	}

	return nRefCount;
}

int CMDLCache::GetRef( MDLHandle_t handle )
{
	if ( !m_bInitialized )
		return 0;

	if ( !m_MDLDict.IsValidIndex( handle ) || !m_MDLDict[handle] )
		return 0;

	return m_MDLDict[handle]->m_nRefCount;
}


// MDL 37 and the release formats share the ID, version, checksum, name and
// length fields only. Never run the beta converter on a release header.
bool CMDLCache::ReadMDLFile( MDLHandle_t handle, const char *pMDLFileName, CUtlBuffer &buf )
{
	if ( !g_pFullFileSystem->ReadFile( pMDLFileName, NULL, buf ) || buf.TellPut() < 80 )
		return false;

	studiohdr_t *pHdr = (studiohdr_t *)buf.Base();
	if ( pHdr->id != IDSTUDIOHEADER || pHdr->length > buf.TellPut() || pHdr->length < 80 )
		return false;

	if ( pHdr->version != STUDIO_VERSION )
	{
		StudioFormat::Header header;
		return StudioFormat::ReadHeader( (const byte *)pHdr, buf.TellPut(), sizeof( header ), header );
	}

	if ( pHdr->length < (int)sizeof( studiohdr_t ) || !memchr( pHdr->name, 0, sizeof( pHdr->name ) ) ||
		 ( pHdr->surfacepropindex && ( (unsigned)pHdr->surfacepropindex >= (unsigned)pHdr->length ||
		   !memchr( pHdr->pszSurfaceProp(), 0, pHdr->length - pHdr->surfacepropindex ) ) ) ||
		 ( pHdr->keyvaluesize && ( !Vtx7Converter::Span( pHdr->keyvalueindex, pHdr->keyvaluesize, 1, pHdr->length ) ||
		   !memchr( pHdr->KeyValueText(), 0, pHdr->keyvaluesize ) ) ) ||
		 !Vtx7Converter::Span( pHdr->bodypartindex, pHdr->numbodyparts, sizeof( mstudiobodyparts_t ), pHdr->length ) ||
		 !Vtx7Converter::Span( pHdr->seqindex, pHdr->numseq, sizeof( mstudioseqdesc_t ), pHdr->length ) )
		return false;
	for ( int i = 0; i < pHdr->numbodyparts; ++i )
	{
		mstudiobodyparts_t *pPart = pHdr->pBodypart( i );
		if ( !Vtx7Converter::Span( pPart->modelindex, pPart->nummodels, sizeof( mstudiomodel_t ), pHdr->length - ( (byte *)pPart - (byte *)pHdr ) ) )
			return false;
		for ( int j = 0; j < pPart->nummodels; ++j )
		{
			if ( (unsigned)pPart->pModel( j )->numvertices >= MAXSTUDIOVERTS )
				return false;
		}
	}
	return true;
}

studiohdr_t *CMDLCache::LockStudioHdr( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
	{
		return NULL;
	}

	CMDLCacheCriticalSection cacheCriticalSection( this );
	studiohdr_t *pStdioHdr = GetStudioHdr( handle );
	// @TODO (toml 9/12/2006) need this?: AddRef( handle );
	if ( !pStdioHdr )
	{
		return NULL;
	}

	GetCacheSection( MDLCACHE_STUDIOHDR )->Lock( m_MDLDict[handle]->m_MDLCache );
	return pStdioHdr;
}

void CMDLCache::UnlockStudioHdr( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
	{
		return;
	}

	CMDLCacheCriticalSection cacheCriticalSection( this );
	studiohdr_t *pStdioHdr = GetStudioHdr( handle );
	if ( pStdioHdr )
	{
		GetCacheSection( MDLCACHE_STUDIOHDR )->Unlock( m_MDLDict[handle]->m_MDLCache );
	}
	// @TODO (toml 9/12/2006) need this?: Release( handle );
}


studiohdr_t *CMDLCache::GetStudioHdr( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return NULL;

	studiodata_t *pStudioData = m_MDLDict[handle];
	studiohdr_t *pHdr = (studiohdr_t *)CheckData( pStudioData->m_MDLCache, MDLCACHE_STUDIOHDR );
	if ( !pHdr )
	{
		CMDLCacheCriticalSection cacheCriticalSection( this );
		const char *pModelName = GetActualModelName( handle );
		CUtlBuffer buf;
		if ( !ReadMDLFile( handle, pModelName, buf ) )
		{
			if ( !Q_stricmp( pModelName, ERROR_MODEL ) )
				return NULL;
			buf.SeekPut( CUtlBuffer::SEEK_HEAD, 0 );
			if ( !ReadMDLFile( handle, ERROR_MODEL, buf ) )
				return NULL;
			pStudioData->m_nFlags |= STUDIODATA_ERROR_MODEL;
		}

		int nSize = ((studiohdr_t *)buf.Base())->length;
		pHdr = (studiohdr_t *)Plat_Alloc( nSize );
		memcpy( pHdr, buf.Base(), nSize );
		CacheData( &pStudioData->m_MDLCache, pHdr, nSize, pModelName, MDLCACHE_STUDIOHDR, MakeCacheID( handle, MDLCACHE_STUDIOHDR ) );
		if ( !pStudioData->m_MDLCache )
			return NULL;
		CheckData( pStudioData->m_MDLCache, MDLCACHE_STUDIOHDR );
		if ( mod_lock_mdls_on_load.GetBool() )
		{
			GetCacheSection( MDLCACHE_STUDIOHDR )->Lock( pStudioData->m_MDLCache );
			pStudioData->m_nFlags |= STUDIODATA_FLAGS_LOCKED_MDL;
		}
		if ( m_pCacheNotify )
			m_pCacheNotify->OnDataLoaded( MDLCACHE_STUDIOHDR, handle );
	}
	return pHdr;
}

void CMDLCache::SetUserData( MDLHandle_t handle, void* pData )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return;

	m_MDLDict[handle]->m_pUserData = pData;
}

void *CMDLCache::GetUserData( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) || !m_MDLDict[handle] )
		return NULL;
	return m_MDLDict[handle]->m_pUserData;
}


//-----------------------------------------------------------------------------
// Polls information about a particular mdl
//-----------------------------------------------------------------------------
bool CMDLCache::IsErrorModel( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return false;

	return (m_MDLDict[handle]->m_nFlags & STUDIODATA_ERROR_MODEL) != 0;
}


bool CMDLCache::LoadData( MDLHandle_t handle, MDLCacheDataType_t type, const char *pFileName, bool bAsync, int nBlock, int nBytes, int nOffset )
{
	int iAsync = GetAsyncInfoIndex( handle, type, nBlock );
	if ( iAsync == NO_ASYNC )
	{
		AsyncInfo_t info;
		info.hModel = handle;
		info.type = type;
		info.iAnimBlock = nBlock;
		if ( LoadData( pFileName, NULL, NULL, nBytes, nOffset, bAsync, &info.hControl ) != FSASYNC_OK )
			return false;
		iAsync = m_PendingAsyncs.AddToTail( info );
		SetAsyncInfoIndex( handle, type, nBlock, iAsync );
	}
	if ( !bAsync )
		g_pFullFileSystem->AsyncFinish( m_PendingAsyncs[iAsync].hControl );
	return ProcessPendingAsync( iAsync ) > 0;
}

static void MakeFilename( char szFileName[MAX_PATH], const char *pModelName, const char *pszExtension )
{
	char szBaseModelName[MAX_PATH];
	V_StripExtension( pModelName, szBaseModelName, MAX_PATH );
	Q_snprintf( szFileName, MAX_PATH, "%s%s", szBaseModelName, pszExtension );
	V_FixSlashes( szFileName );
}

bool CMDLCache::ProcessDataIntoCache( MDLHandle_t handle, MDLCacheDataType_t type, int iAnimBlock, void *pData, int nDataSize, bool bDataValid )
{
	studiodata_t *pStudioData = m_MDLDict[handle];
	CMDLCacheCriticalSection cacheCriticalSection( this );
	studiohdr_t *pHdr = GetStudioHdr( handle );
	if ( !pHdr )
		return false;

	switch ( type )
	{
	case MDLCACHE_VCOLLIDE:
		{
			pStudioData->m_nFlags |= STUDIODATA_FLAGS_VCOLLISION_LOADED;
			if ( !bDataValid || nDataSize < (int)sizeof( phyheader_t ) )
				return false;
			const phyheader_t *pPhy = (const phyheader_t *)pData;
			if ( pPhy->size != sizeof( phyheader_t ) || pPhy->checkSum != pHdr->checksum || pPhy->solidCount <= 0 )
				return false;
			const byte *pSolids = (const byte *)(pPhy + 1);
			int size = nDataSize - sizeof( phyheader_t );
			CUtlBuffer converted;
			if ( pHdr->version != STUDIO_VERSION )
			{
				if ( !ConvertVPhysicsModelData( pSolids, size, pPhy->solidCount, converted ) )
					return false;
				pSolids = (const byte *)converted.Base();
				size = converted.TellPut();
			}
			g_pPhysicsCollision->VCollideLoad( &pStudioData->m_VCollisionData, pPhy->solidCount, (const char *)pSolids, size );
			pStudioData->m_nVCollideSize = size;
			break;
		}

	case MDLCACHE_VERTEXES:
		{
			const int *pVvd = (const int *)pData;
			if ( !bDataValid || nDataSize < 64 || memcmp( pData, "IDSV", 4 ) || pVvd[1] != 4 ||
				 pVvd[2] != pHdr->checksum || pVvd[3] < 1 || pVvd[3] > 8 ||
				 !Vtx7Converter::Span( pVvd[14], pVvd[4], 48, nDataSize ) )
			{
				pStudioData->m_nFlags |= STUDIODATA_FLAGS_NO_VERTEX_DATA;
				return false;
			}
			void *pVertexData = Plat_Alloc( nDataSize );
			memcpy( pVertexData, pData, nDataSize );
			CacheData( &pStudioData->m_VertexCache, pVertexData, nDataSize, GetModelName( handle ), type, MakeCacheID( handle, type ) );
			break;
		}

	case MDLCACHE_STUDIOHWDATA:
		{
			if ( pHdr->version != STUDIO_VERSION || m_bLostVideoMemory )
				return false;
			std::vector<unsigned char> converted;
			OptimizedModel::FileHeader_t *pVtx = (OptimizedModel::FileHeader_t *)pData;
			if ( !bDataValid || nDataSize < (int)sizeof( *pVtx ) || pVtx->checkSum != pHdr->checksum ||
				 pVtx->numBodyParts != pHdr->numbodyparts || pVtx->numLODs < 1 || pVtx->numLODs > MAX_NUM_LODS ||
				 ( pVtx->version != OPTIMIZED_MODEL_FILE_VERSION && !Vtx7Converter::Convert( (const byte *)pData, nDataSize, converted ) ) ||
				 !g_pStudioRender->LoadModel( pHdr, converted.empty() ? pData : converted.data(), &pStudioData->m_HardwareData ) )
			{
				pStudioData->m_nFlags |= STUDIODATA_FLAGS_NO_STUDIOMESH;
				return false;
			}
			pStudioData->m_nFlags |= STUDIODATA_FLAGS_STUDIOMESH_LOADED;
			break;
		}

	case MDLCACHE_ANIMBLOCK:
		{
			if ( !bDataValid || !pData || nDataSize <= 0 )
				return false;
			CacheData( &pStudioData->m_pAnimBlock[iAnimBlock], pData, nDataSize, GetModelName( handle ), type, MakeCacheID( handle, type ) );
			break;
		}

	default:
		return false;
	}
	if ( m_pCacheNotify )
		m_pCacheNotify->OnDataLoaded( type, handle );
	return true;
}

vcollide_t *CMDLCache::GetVCollideEx( MDLHandle_t handle, bool synchronousLoad )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return NULL;

	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( !( pStudioData->m_nFlags & STUDIODATA_FLAGS_VCOLLISION_LOADED ) )
	{
		char szFileName[MAX_PATH];
		MakeFilename( szFileName, GetActualModelName( handle ), ".phy" );
		LoadData( handle, MDLCACHE_VCOLLIDE, szFileName, !synchronousLoad && GetAsyncLoad( MDLCACHE_VCOLLIDE ) );
	}
	return pStudioData->m_VCollisionData.solidCount ? &pStudioData->m_VCollisionData : NULL;
}

bool CMDLCache::GetVCollideSize( MDLHandle_t handle, int *pVCollideSize )
{
	if ( !pVCollideSize || !IsDataLoaded( handle, MDLCACHE_VCOLLIDE ) )
		return false;
	*pVCollideSize = m_MDLDict[handle]->m_nVCollideSize;
	return *pVCollideSize != 0;
}

void CMDLCache::DestroyVCollide( MDLHandle_t handle )
{
	ClearAsync( handle, MDLCACHE_VCOLLIDE, 0, true );
	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( pStudioData->m_VCollisionData.solidCount )
	{
		if ( m_pCacheNotify )
			m_pCacheNotify->OnDataUnloaded( MDLCACHE_VCOLLIDE, handle );
		g_pPhysicsCollision->VCollideUnload( &pStudioData->m_VCollisionData );
		memset( &pStudioData->m_VCollisionData, 0, sizeof( vcollide_t ) );
	}
	pStudioData->m_nVCollideSize = 0;
	pStudioData->m_nFlags &= ~STUDIODATA_FLAGS_VCOLLISION_LOADED;
}

studiohwdata_t *CMDLCache::GetHardwareData( MDLHandle_t handle )
{
	if ( m_bLostVideoMemory || !m_MDLDict.IsValidIndex( handle ) )
		return NULL;

	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( !( pStudioData->m_nFlags & ( STUDIODATA_FLAGS_STUDIOMESH_LOADED | STUDIODATA_FLAGS_NO_STUDIOMESH ) ) )
	{
		studiohdr_t *pHdr = GetStudioHdr( handle );
		// Native MDL 44 meshes are built by CModelLoader::GetStudioGeometry.
		if ( !pHdr || pHdr->version != STUDIO_VERSION )
			return NULL;
		char szFileName[MAX_PATH];
		MakeFilename( szFileName, GetActualModelName( handle ), ".dx80.vtx" );
		if ( !g_pFullFileSystem->FileExists( szFileName ) )
			MakeFilename( szFileName, GetActualModelName( handle ), ".dx7_2bone.vtx" );
		LoadData( handle, MDLCACHE_STUDIOHWDATA, szFileName, GetAsyncLoad( MDLCACHE_STUDIOHWDATA ) );
	}
	return ( pStudioData->m_nFlags & STUDIODATA_FLAGS_STUDIOMESH_LOADED ) ? &pStudioData->m_HardwareData : NULL;
}

void CMDLCache::UnloadHardwareData( MDLHandle_t handle )
{
	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( pStudioData->m_nFlags & STUDIODATA_FLAGS_STUDIOMESH_LOADED )
	{
		if ( m_pCacheNotify )
			m_pCacheNotify->OnDataUnloaded( MDLCACHE_STUDIOHWDATA, handle );
		g_pStudioRender->UnloadModel( &pStudioData->m_HardwareData );
		memset( &pStudioData->m_HardwareData, 0, sizeof( studiohwdata_t ) );
		pStudioData->m_nFlags &= ~STUDIODATA_FLAGS_STUDIOMESH_LOADED;
	}
}

void CMDLCache::ReleaseMaterialSystemObjects()
{
	Assert( !m_bLostVideoMemory );
	m_bLostVideoMemory = true;

	BreakFrameLock( false );

	// Free all hardware data
	MDLHandle_t i = m_MDLDict.First();
	while ( i != m_MDLDict.InvalidIndex() )
	{
		UnloadHardwareData( i );
		i = m_MDLDict.Next( i );
	}

	RestoreFrameLock();
}


void CMDLCache::RestoreMaterialSystemObjects( int nChangeFlags )
{
	m_bLostVideoMemory = false;
	for ( MDLHandle_t i = m_MDLDict.First(); i != m_MDLDict.InvalidIndex(); i = m_MDLDict.Next( i ) )
	{
		if ( IsDataLoaded( i, MDLCACHE_STUDIOHDR ) )
			GetHardwareData( i );
	}
}

vertexFileHeader_t *CMDLCache::GetVertexData( MDLHandle_t handle )
{
	studiohdr_t *pHdr = GetStudioHdr( handle );
	if ( !pHdr || pHdr->version == STUDIO_VERSION )
		return NULL;
	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( !IsDataLoaded( handle, MDLCACHE_VERTEXES ) && !(pStudioData->m_nFlags & STUDIODATA_FLAGS_NO_VERTEX_DATA) )
	{
		char szFileName[MAX_PATH];
		MakeFilename( szFileName, GetActualModelName( handle ), ".vvd" );
		LoadData( handle, MDLCACHE_VERTEXES, szFileName, GetAsyncLoad( MDLCACHE_VERTEXES ) );
	}
	return (vertexFileHeader_t *)CheckData( pStudioData->m_VertexCache, MDLCACHE_VERTEXES );
}

bool CMDLCache::VerifyHeaders( studiohdr_t *pStudioHdr )
{
	if ( !pStudioHdr )
		return false;
	for ( MDLHandle_t i = m_MDLDict.First(); i != m_MDLDict.InvalidIndex(); i = m_MDLDict.Next( i ) )
		if ( CheckDataNoTouch( m_MDLDict[i]->m_MDLCache, MDLCACHE_STUDIOHDR ) == pStudioHdr )
			return true;
	return false;
}

vertexFileHeader_t *CMDLCache::CacheVertexData( studiohdr_t *pStudioHdr )
{
	if ( pStudioHdr )
	{
		for ( MDLHandle_t i = m_MDLDict.First(); i != m_MDLDict.InvalidIndex(); i = m_MDLDict.Next( i ) )
			if ( CheckDataNoTouch( m_MDLDict[i]->m_MDLCache, MDLCACHE_STUDIOHDR ) == pStudioHdr )
				return GetVertexData( i );
	}
	return NULL;
}


unsigned char *CMDLCache::GetAnimBlock( MDLHandle_t handle, int nBlock )
{
	CMDLCacheCriticalSection cacheCriticalSection( this );
	studiohdr_t *pHdr = GetStudioHdr( handle );
	Mdl44Animation::Block block;
	if ( !pHdr || pHdr->version == STUDIO_VERSION || nBlock <= 0 || nBlock >= 8192 || !Mdl44Animation::ReadBlock( (const byte *)pHdr, pHdr->length, nBlock, block ) ||
		 block.begin == block.end || block.end > INT_MAX )
		return NULL;

	studiodata_t *pStudioData = m_MDLDict[handle];
	const StudioFormat::Header *pNative = (const StudioFormat::Header *)pHdr;
	if ( !pStudioData->m_pAnimBlock )
	{
		pStudioData->m_nAnimBlockCount = pNative->numanimblocks;
		pStudioData->m_pAnimBlock = new DataCacheHandle_t[pNative->numanimblocks]();
	}
	if ( nBlock >= pStudioData->m_nAnimBlockCount )
		return NULL;

	if ( !m_pAnimBlockCacheSection->IsPresent( pStudioData->m_pAnimBlock[nBlock] ) )
	{
		char szFileName[MAX_PATH];
		MakeFilename( szFileName, GetActualModelName( handle ), ".ani" );
		const char *pName = szFileName;
		int offset = pNative->szanimblocknameindex;
		if ( offset > 0 && offset < pHdr->length && ((char *)pHdr)[offset] &&
			 memchr( (char *)pHdr + offset, 0, pHdr->length - offset ) )
			pName = (char *)pHdr + offset;
		LoadData( handle, MDLCACHE_ANIMBLOCK, pName, GetAsyncLoad( MDLCACHE_ANIMBLOCK ), nBlock, block.end - block.begin, block.begin );
	}
	return (byte *)CheckData( pStudioData->m_pAnimBlock[nBlock], MDLCACHE_ANIMBLOCK );
}

void CMDLCache::FreeAnimBlocks( MDLHandle_t handle )
{
	studiodata_t *pStudioData = m_MDLDict[handle];
	for ( int i = 1; i < pStudioData->m_nAnimBlockCount; ++i )
	{
		ClearAsync( handle, MDLCACHE_ANIMBLOCK, i, true );
		UncacheData( pStudioData->m_pAnimBlock[i], MDLCACHE_ANIMBLOCK, true );
	}
	delete [] pStudioData->m_pAnimBlock;
	pStudioData->m_pAnimBlock = NULL;
	pStudioData->m_nAnimBlockCount = 0;
}

virtualmodel_t *CMDLCache::GetVirtualModel( MDLHandle_t handle )
{
	return GetVirtualModelFast( GetStudioHdr( handle ), handle );
}

virtualmodel_t *CMDLCache::GetVirtualModelFast( const studiohdr_t *pStudioHdr, MDLHandle_t handle )
{
	if ( !pStudioHdr || pStudioHdr->version == STUDIO_VERSION || !m_MDLDict.IsValidIndex( handle ) )
		return NULL;
	studiodata_t *pStudioData = m_MDLDict[handle];
	const StudioFormat::Header *pNative = (const StudioFormat::Header *)pStudioHdr;
	if ( !pStudioData->m_pVirtualModel && pNative->numincludemodels > 0 &&
		 Vtx7Converter::Span( pNative->includemodelindex, pNative->numincludemodels, 8, pNative->length ) )
	{
		virtualmodel_t *pModel = new virtualmodel_t;
		pModel->m_group.AddToTail( handle );
		Mdl44Sequence::IncludeTable includes( (const byte *)pNative, pNative->length, pNative->includemodelindex, pNative->numincludemodels );
		for ( int i = 0; i < pNative->numincludemodels; ++i )
		{
			Mdl44Sequence::Include include;
			if ( includes.Read( i, include ) )
			{
				MDLHandle_t hChild = FindMDL( include.name );
				if ( hChild == handle )
					Release( hChild );
				else if ( hChild != MDLHANDLE_INVALID )
					pModel->m_group.AddToTail( hChild );
			}
		}
		pStudioData->m_pVirtualModel = pModel;
	}
	return pStudioData->m_pVirtualModel;
}

void CMDLCache::FreeVirtualModel( MDLHandle_t handle )
{
	virtualmodel_t *pModel = m_MDLDict[handle]->m_pVirtualModel;
	if ( !pModel )
		return;
	m_MDLDict[handle]->m_pVirtualModel = NULL;
	for ( int i = 1; i < pModel->m_group.Count(); ++i )
		Release( pModel->m_group[i] );
	delete pModel;
}

int CMDLCache::GetAutoplayList( MDLHandle_t handle, unsigned short **pOut )
{
	studiohdr_t *pHdr = GetStudioHdr( handle );
	if ( !pOut || !pHdr )
		return 0;
	studiodata_t *pStudioData = m_MDLDict[handle];
	if ( !pStudioData->m_pAutoplaySequenceList )
	{
		const bool legacy = pHdr->version == STUDIO_VERSION;
		const StudioFormat::Header *pNative = (const StudioFormat::Header *)pHdr;
		const int count = legacy ? pHdr->numseq : pNative->numlocalseq;
		if ( count > USHRT_MAX || ( !legacy && !Vtx7Converter::Span( pNative->localseqindex, count, 212, pNative->length ) ) )
			return 0;
		CUtlVector<unsigned short> list;
		for ( int i = 0; i < count; ++i )
		{
			int flags = legacy ? pHdr->pSeqdesc( i )->flags : StudioFormat::ReadI32( (const byte *)pNative, pNative->localseqindex + i*212 + 12 );
			if ( flags & STUDIO_AUTOPLAY )
				list.AddToTail( (unsigned short)i );
		}
		if ( list.Count() )
		{
			pStudioData->m_nAutoplaySequenceCount = list.Count();
			pStudioData->m_pAutoplaySequenceList = new unsigned short[list.Count()];
			memcpy( pStudioData->m_pAutoplaySequenceList, list.Base(), list.Count() * sizeof( unsigned short ) );
		}
	}
	*pOut = pStudioData->m_pAutoplaySequenceList;
	return pStudioData->m_nAutoplaySequenceCount;
}

void CMDLCache::FreeAutoplaySequences( studiodata_t *pStudioData )
{
	delete [] pStudioData->m_pAutoplaySequenceList;
	pStudioData->m_pAutoplaySequenceList = NULL;
	pStudioData->m_nAutoplaySequenceCount = 0;
}

void CMDLCache::TouchAllData( MDLHandle_t handle )
{
	CMDLCacheCriticalSection cacheCriticalSection( this );
	studiohdr_t *pHdr = GetStudioHdr( handle );
	if ( !pHdr )
		return;
	GetVCollideEx( handle, false );
	GetHardwareData( handle );
	if ( pHdr->version != STUDIO_VERSION )
	{
		GetVertexData( handle );
		GetVirtualModelFast( pHdr, handle );
		const StudioFormat::Header *pNative = (const StudioFormat::Header *)pHdr;
		for ( int i = 1; i < pNative->numanimblocks && i < 8192; ++i )
			GetAnimBlock( handle, i );
	}
}

bool CMDLCache::PreloadModel( MDLHandle_t handle )
{
	if ( !GetStudioHdr( handle ) || IsErrorModel( handle ) )
		return false;
	TouchAllData( handle );
	return true;
}

void CMDLCache::MarkAsLoaded(MDLHandle_t handle)
{
	if ( mod_lock_mdls_on_load.GetBool() && GetStudioHdr( handle ) )
	{
		if ( !( m_MDLDict[handle]->m_nFlags & STUDIODATA_FLAGS_LOCKED_MDL ) )
		{
			m_MDLDict[handle]->m_nFlags |= STUDIODATA_FLAGS_LOCKED_MDL;
			GetCacheSection( MDLCACHE_STUDIOHDR )->Lock( m_MDLDict[handle]->m_MDLCache );
		}
	}
}

void CMDLCache::Flush( MDLCacheFlush_t nFlushFlags )
{
	// Free all MDLs that haven't been cleaned up
	MDLHandle_t i = m_MDLDict.First();
	while ( i != m_MDLDict.InvalidIndex() )
	{
		Flush( i, nFlushFlags );
		i = m_MDLDict.Next( i );
	}
}

//-----------------------------------------------------------------------------
// Cache handlers
//-----------------------------------------------------------------------------
static const char *g_ppszTypes[] =
{
	"studiohdr",	// MDLCACHE_STUDIOHDR
	"studiohwdata", // MDLCACHE_STUDIOHWDATA
	"vcollide",		// MDLCACHE_VCOLLIDE
	"animblock",	// MDLCACHE_ANIMBLOCK
	"virtualmodel", // MDLCACHE_VIRTUALMODEL
	"vertexes",		// MDLCACHE_VERTEXES
};


bool CMDLCache::HandleCacheNotification( const DataCacheNotification_t &notification )
{
	switch ( notification.type )
	{
	case DC_AGE_DISCARD:
	case DC_FLUSH_DISCARD:
	case DC_REMOVED:
		{
			MDLHandle_t handle = HandleFromCacheID( notification.clientId );
			MDLCacheDataType_t type = TypeFromCacheID( notification.clientId );
			if ( m_pCacheNotify )
				m_pCacheNotify->OnDataUnloaded( type, handle );
			FreeData( type, (void *)notification.pItemData );
			return true;
		}
	}
	return CDefaultDataCacheClient::HandleCacheNotification( notification );
}

bool CMDLCache::GetItemName( DataCacheClientID_t clientId, const void *pItem, char *pDest, unsigned nMaxLen  )
{
	if ( (DataCacheClientID_t)pItem == clientId )
	{
		return false;
	}

	MDLHandle_t handle = HandleFromCacheID( clientId );
	MDLCacheDataType_t type = TypeFromCacheID( clientId );

	Q_snprintf( pDest, nMaxLen, "%s - %s", g_ppszTypes[type], GetModelName( handle ) );

	return false;
}

//-----------------------------------------------------------------------------
// Flushes all data
//-----------------------------------------------------------------------------
void CMDLCache::BeginLock()
{
	m_pModelCacheSection->BeginFrameLocking();
	m_pMeshCacheSection->BeginFrameLocking();
}

//-----------------------------------------------------------------------------
// Flushes all data
//-----------------------------------------------------------------------------
void CMDLCache::EndLock()
{
	m_pModelCacheSection->EndFrameLocking();
	m_pMeshCacheSection->EndFrameLocking();
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CMDLCache::BreakFrameLock( bool bModels, bool bMesh )
{
	if ( bModels )
	{
		if ( m_pModelCacheSection->IsFrameLocking() )
		{
			Assert( !m_nModelCacheFrameLocks );
			m_nModelCacheFrameLocks = 0;
			do
			{
				m_nModelCacheFrameLocks++;
			} while ( m_pModelCacheSection->EndFrameLocking() );
		}

	}

	if ( bMesh )
	{
		if ( m_pMeshCacheSection->IsFrameLocking() )
		{
			Assert( !m_nMeshCacheFrameLocks );
			m_nMeshCacheFrameLocks = 0;
			do
			{
				m_nMeshCacheFrameLocks++;
			} while ( m_pMeshCacheSection->EndFrameLocking() );
		}
	}

}

void CMDLCache::RestoreFrameLock()
{
	while ( m_nModelCacheFrameLocks )
	{
		m_pModelCacheSection->BeginFrameLocking();
		m_nModelCacheFrameLocks--;
	}
	while ( m_nMeshCacheFrameLocks )
	{
		m_pMeshCacheSection->BeginFrameLocking();
		m_nMeshCacheFrameLocks--;
	}
}

//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
int *CMDLCache::GetFrameUnlockCounterPtrOLD()
{
	return GetCacheSection( MDLCACHE_STUDIOHDR )->GetFrameUnlockCounterPtr();
}

int *CMDLCache::GetFrameUnlockCounterPtr( MDLCacheDataType_t type )
{
	return GetCacheSection( type )->GetFrameUnlockCounterPtr();
}

//-----------------------------------------------------------------------------
// Completes all pending async operations
//-----------------------------------------------------------------------------
void CMDLCache::FinishPendingLoads()
{
	if ( !ThreadInMainThread() )
	{
		return;
	}

	AUTO_LOCK_FM( m_AsyncMutex );

	// finish just our known jobs
	int iAsync = m_PendingAsyncs.Head();
	while ( iAsync != m_PendingAsyncs.InvalidIndex() )
	{
		AsyncInfo_t &info = m_PendingAsyncs[iAsync];
		if ( info.hControl )
		{
			g_pFullFileSystem->AsyncFinish( info.hControl, true );
		}
		iAsync = m_PendingAsyncs.Next( iAsync );
	}

	ProcessPendingAsyncs();
}

//-----------------------------------------------------------------------------
// Notify map load has started
//-----------------------------------------------------------------------------
void CMDLCache::BeginMapLoad()
{
	BreakFrameLock();

	studiodata_t *pStudioData;

	// Unlock prior map MDLs prior to load
	MDLHandle_t i = m_MDLDict.First();
	while ( i != m_MDLDict.InvalidIndex() )
	{
		pStudioData = m_MDLDict[i];
		if ( pStudioData->m_nFlags & STUDIODATA_FLAGS_LOCKED_MDL )
		{
			GetCacheSection( MDLCACHE_STUDIOHDR )->Unlock( pStudioData->m_MDLCache );
			pStudioData->m_nFlags &= ~STUDIODATA_FLAGS_LOCKED_MDL;
		}
		i = m_MDLDict.Next( i );
	}
}

//-----------------------------------------------------------------------------
// Notify map load is complete
//-----------------------------------------------------------------------------
void CMDLCache::EndMapLoad()
{
	FinishPendingLoads();

	// Remove all stray MDLs not referenced during load
	if ( mod_lock_mdls_on_load.GetBool() )
	{
		studiodata_t *pStudioData;
		MDLHandle_t i = m_MDLDict.First();
		while ( i != m_MDLDict.InvalidIndex() )
		{
			pStudioData = m_MDLDict[i];
			if ( !(pStudioData->m_nFlags & STUDIODATA_FLAGS_LOCKED_MDL) )
			{
				Flush( i, MDLCACHE_FLUSH_STUDIOHDR );
			}
			i = m_MDLDict.Next( i );
		}
	}

	RestoreFrameLock();
}

bool CMDLCache::IsDataLoaded( MDLHandle_t handle, MDLCacheDataType_t type )
{
	if ( handle == MDLHANDLE_INVALID || !m_MDLDict.IsValidIndex( handle ) )
		return false;

	studiodata_t *pData = m_MDLDict[ handle ];
	switch( type )
	{
	case MDLCACHE_STUDIOHDR:
		return GetCacheSection( MDLCACHE_STUDIOHDR )->IsPresent( pData->m_MDLCache );

	case MDLCACHE_STUDIOHWDATA:
		return ( pData->m_nFlags & STUDIODATA_FLAGS_STUDIOMESH_LOADED ) != 0;

	case MDLCACHE_VCOLLIDE:
		return ( pData->m_nFlags & STUDIODATA_FLAGS_VCOLLISION_LOADED ) != 0;

	case MDLCACHE_ANIMBLOCK:
		{
			if ( !pData->m_pAnimBlock )
				return false;

			for (int i = 1; i < pData->m_nAnimBlockCount; ++i )
			{
				if ( !pData->m_pAnimBlock[i] )
					return false;

				if ( !GetCacheSection( type )->IsPresent( pData->m_pAnimBlock[i] ) )
					return false;
			}
			return true;
		}

	case MDLCACHE_VIRTUALMODEL:
		return ( pData->m_pVirtualModel != 0 );

	case MDLCACHE_VERTEXES:
		return m_pMeshCacheSection->IsPresent( pData->m_VertexCache );
	}
	return false;
}

FSAsyncStatus_t CMDLCache::LoadData( const char *pszFilename, const char *pszPathID, void *pDest, int nBytes, int nOffset, bool bAsync, FSAsyncControl_t *pControl )
{
	if ( !*pControl )
	{
		FileAsyncRequest_t asyncRequest;
		asyncRequest.pszFilename = pszFilename;
		asyncRequest.pszPathID = pszPathID;
		asyncRequest.pData = pDest;
		asyncRequest.nBytes = nBytes;
		asyncRequest.nOffset = nOffset;

		if ( !pDest )
		{
			asyncRequest.flags = FSASYNC_FLAGS_ALLOCNOFREE;
		}

		if ( !bAsync )
		{
			asyncRequest.flags |= FSASYNC_FLAGS_SYNC;
		}


		return g_pFullFileSystem->AsyncRead( asyncRequest, pControl );
	}

	return FSASYNC_ERR_FAILURE;
}

//-----------------------------------------------------------------------------
// Returns:
//	<0: indeterminate at this time
//	=0: pending
//	>0:	completed
//-----------------------------------------------------------------------------
int CMDLCache::ProcessPendingAsync( int iAsync )
{
	if ( !ThreadInMainThread() )
	{
		return -1;
	}


	void *pData = NULL;
	int nBytesRead = 0;

	AsyncInfo_t *pInfo;
	{
		AUTO_LOCK_FM( m_AsyncMutex );
		pInfo = &m_PendingAsyncs[iAsync];
	}
	Assert( pInfo->hControl );

	FSAsyncStatus_t status = g_pFullFileSystem->AsyncGetResult( pInfo->hControl, &pData, &nBytesRead );
	if ( status == FSASYNC_STATUS_PENDING )
	{
		return 0;
	}

	AsyncInfo_t info = *pInfo;
	pInfo = &info;
	ClearAsync( pInfo->hModel, pInfo->type, pInfo->iAnimBlock );

	switch ( pInfo->type )
	{
	case MDLCACHE_VERTEXES:
	case MDLCACHE_STUDIOHWDATA:
	case MDLCACHE_VCOLLIDE:
		{
			ProcessDataIntoCache( pInfo->hModel, pInfo->type, 0, pData, nBytesRead, status == FSASYNC_OK );
			g_pFullFileSystem->FreeOptimalReadBuffer( pData );
			break;
		}

	case MDLCACHE_ANIMBLOCK:
		{
			// cache assumes ownership of valid async'd data
			if ( !ProcessDataIntoCache( pInfo->hModel, MDLCACHE_ANIMBLOCK, pInfo->iAnimBlock, pData, nBytesRead, status == FSASYNC_OK ) )
			{
				g_pFullFileSystem->FreeOptimalReadBuffer( pData );
			}
			break;
		}

	default:
		Assert( 0 );
	}

	return 1;
}

//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CMDLCache::ProcessPendingAsyncs( MDLCacheDataType_t type )
{
	if ( !ThreadInMainThread() )
	{
		return;
	}

	if ( !m_PendingAsyncs.Count() )
	{
		return;
	}

	static bool bReentering;
	if ( bReentering )
	{
		return;
	}
	bReentering = true;

	AUTO_LOCK_FM( m_AsyncMutex );

	// Process all of the completed loads that were requested before a new one. This ensures two
	// things -- the LRU is in correct order, and it catches precached items lurking
	// in the async queue that have only been requested once (thus aren't being cached
	// and might lurk forever, e.g., wood gibs in the citadel)
	int current = m_PendingAsyncs.Head();
	while ( current != m_PendingAsyncs.InvalidIndex() )
	{
		int next = m_PendingAsyncs.Next( current );

		if ( type == MDLCACHE_NONE || m_PendingAsyncs[current].type == type )
		{
			// process, also removes from list
			if ( ProcessPendingAsync( current ) <= 0 )
			{
				// indeterminate or pending
				break;
			}
		}

		current = next;
	}

	bReentering = false;
}

//-----------------------------------------------------------------------------
// Cache model's specified dynamic data
//-----------------------------------------------------------------------------
bool CMDLCache::ClearAsync( MDLHandle_t handle, MDLCacheDataType_t type, int iAnimBlock, bool bAbort )
{
	int iAsyncInfo = GetAsyncInfoIndex( handle, type, iAnimBlock );
	if ( iAsyncInfo != NO_ASYNC )
	{
		AsyncInfo_t *pInfo;
		{
			AUTO_LOCK_FM( m_AsyncMutex );
			pInfo = &m_PendingAsyncs[iAsyncInfo];
		}
		if ( pInfo->hControl )
		{
			if ( bAbort )
			{
				g_pFullFileSystem->AsyncAbort(  pInfo->hControl );
				void *pData;
				int ignored;
				if ( g_pFullFileSystem->AsyncGetResult(  pInfo->hControl, &pData, &ignored ) == FSASYNC_OK )
				{
					g_pFullFileSystem->FreeOptimalReadBuffer( pData );
				}
			}
			g_pFullFileSystem->AsyncRelease(  pInfo->hControl );
			pInfo->hControl = NULL;
		}

		SetAsyncInfoIndex( handle, type, iAnimBlock, NO_ASYNC );
		{
			AUTO_LOCK_FM( m_AsyncMutex );
			m_PendingAsyncs.Remove( iAsyncInfo );
		}

		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool CMDLCache::GetAsyncLoad( MDLCacheDataType_t type )
{
	switch ( type )
	{
	case MDLCACHE_STUDIOHDR:
		return false;
	case MDLCACHE_STUDIOHWDATA:
		return mod_load_mesh_async.GetBool();
	case MDLCACHE_VCOLLIDE:
		return mod_load_vcollide_async.GetBool();
	case MDLCACHE_ANIMBLOCK:
		return mod_load_anims_async.GetBool();
	case MDLCACHE_VIRTUALMODEL:
		return false;
	case MDLCACHE_VERTEXES:
		return mod_load_mesh_async.GetBool();
	}
	return false;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
bool CMDLCache::SetAsyncLoad( MDLCacheDataType_t type, bool bAsync )
{
	bool bRetVal = false;
	switch ( type )
	{
	case MDLCACHE_STUDIOHDR:
		break;
	case MDLCACHE_STUDIOHWDATA:
		bRetVal = mod_load_mesh_async.GetBool();
		mod_load_mesh_async.SetValue( bAsync );
		break;
	case MDLCACHE_VCOLLIDE:
		bRetVal = mod_load_vcollide_async.GetBool();
		mod_load_vcollide_async.SetValue( bAsync );
		break;
	case MDLCACHE_ANIMBLOCK:
		bRetVal = mod_load_anims_async.GetBool();
		mod_load_anims_async.SetValue( bAsync );
		break;
	case MDLCACHE_VIRTUALMODEL:
		return false;
		break;
	case MDLCACHE_VERTEXES:
		bRetVal = mod_load_mesh_async.GetBool();
		mod_load_mesh_async.SetValue( bAsync );
		break;
	}
	return bRetVal;
}
void CMDLCache::CacheData( DataCacheHandle_t *c, void *pData, int size, const char *name, MDLCacheDataType_t type, DataCacheClientID_t id )
{
	if ( !pData )
	{
		return;
	}

	if ( id == (DataCacheClientID_t)-1 )
		id = (DataCacheClientID_t)pData;

	if ( !GetCacheSection( type )->Add( id, pData, size, c ) )
	{
		*c = DC_INVALID_HANDLE;
		FreeData( type, pData );
	}
}

//-----------------------------------------------------------------------------
// returns the cached data, and moves to the head of the LRU list
// if present, otherwise returns NULL
//-----------------------------------------------------------------------------
void *CMDLCache::CheckData( DataCacheHandle_t c, MDLCacheDataType_t type )
{
	return GetCacheSection( type )->Get( c, true );
}

//-----------------------------------------------------------------------------
// returns the cached data, if present, otherwise returns NULL
//-----------------------------------------------------------------------------
void *CMDLCache::CheckDataNoTouch( DataCacheHandle_t c, MDLCacheDataType_t type )
{
	return GetCacheSection( type )->GetNoTouch( c, true );
}

//-----------------------------------------------------------------------------
// Frees a cache item
//-----------------------------------------------------------------------------

void CMDLCache::UncacheData( DataCacheHandle_t c, MDLCacheDataType_t type, bool bLockedOk )
{
	if ( c == DC_INVALID_HANDLE || !GetCacheSection( type )->IsPresent( c ) )
		return;
	if ( GetCacheSection( type )->BreakLock( c ) && !bLockedOk )
	{
		DevMsg( "Warning: freed a locked resource\n" );
		Assert( 0 );
	}
	GetCacheSection( type )->Remove( c, true );
}

void CMDLCache::FreeData( MDLCacheDataType_t type, void *pData )
{
	if ( type == MDLCACHE_ANIMBLOCK )
		g_pFullFileSystem->FreeOptimalReadBuffer( pData );
	else
		Plat_Free( pData );
}

void CMDLCache::InitPreloadData( bool rebuild )
{
}

void CMDLCache::ShutdownPreloadData()
{
}
void CMDLCache::ResetErrorModelStatus( MDLHandle_t handle )
{
	if ( !m_MDLDict.IsValidIndex( handle ) )
		return;

	m_MDLDict[handle]->m_nFlags &= ~STUDIODATA_ERROR_MODEL;
}

//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CMDLCache::MarkFrame()
{
	ProcessPendingAsyncs();
}
