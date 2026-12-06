//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================
#if !defined( MOD_LOADER_H )
#define MOD_LOADER_H
#ifdef _WIN32
#pragma once
#endif

struct model_t;
struct studiohdr_t;
class IMaterial;
class StudioModelGpuData;
class StudioMetadataCache;
namespace Mdl44 { class StudioModel; }


#include "utlmemory.h"
#include "studio_model_data.h"
#include <string>
#include <vector>


// Format-independent data copied from a studio model header. No pointers to
// the model cache escape through this interface.
struct StudioModelHeaderInfo
{
 bool isNative;
 int version;
 int checksum;
 int flags;
 int bodyPartCount;
 int bodyVariations;
 bool hasRenderBounds;
 bool hasIllumination;
 float renderMins[3], renderMaxs[3], illumination[3];
};

// Collision metadata owns the surface name independently of cache eviction.
struct StudioModelCollisionInfo
{
 bool isNative;
 int contents;
 std::string surfaceProperty;
};

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class IModelLoader
{
public:
	typedef enum
	{
		// The name is allocated, but nothing else is in memory or being referenced
		FMODELLOADER_NOTLOADEDORREFERENCED = 0,
		// The model has been loaded into memory
		FMODELLOADER_LOADED		= (1<<0),
		// The model is being referenced by the server code
		FMODELLOADER_SERVER		= (1<<1),
		// The model is being referenced by the client code
		FMODELLOADER_CLIENT		= (1<<2),
		// The model is being referenced in the client .dll
		FMODELLOADER_CLIENTDLL	= (1<<3),
		// The model is being referenced by static props
		FMODELLOADER_STATICPROP	= (1<<4),
		// The model is a detail prop
		FMODELLOADER_DETAILPROP = (1<<5),

		FMODELLOADER_REFERENCEMASK = (FMODELLOADER_SERVER | FMODELLOADER_CLIENT | FMODELLOADER_CLIENTDLL | FMODELLOADER_STATICPROP | FMODELLOADER_DETAILPROP ),
	} REFERENCETYPE;

	// Start up modelloader subsystem
	virtual void		Init( void ) = 0;
	virtual void		Shutdown( void ) = 0;

	// Look up name for model
	virtual const char *GetName( model_t const *model ) = 0;

	// Sprite data or a legacy studio header; native models return NULL.
	virtual void		*GetExtraData( model_t *model ) = 0;

	// The native view pins the validated v44 allocation, including across
	// unload/reload. Unlike GetExtraData, this does not reload the model.
	virtual bool GetStudioModelData( const model_t *model, StudioModelData &data ) = 0;
	// Return a pinned native header, reloading the model if its cache was evicted.
	virtual bool GetOrLoadStudioModelData( model_t *model, StudioModelData &data ) = 0;

    // Load and share validated studio geometry for the model-cache generation.
    virtual std::shared_ptr<const Mdl44::StudioModel> GetStudioGeometry( const model_t *model, bool staticOnly ) = 0;
    // Diagnostic-only file load without a model-cache identity.
    virtual std::shared_ptr<const Mdl44::StudioModel> LoadStandaloneStudioGeometry( const std::string &name, bool staticOnly ) = 0;
    virtual std::shared_ptr<const Mdl44::StudioModel> GetCachedStudioGeometry( const model_t *model,
        const std::shared_ptr<const StudioModelBuffer> &source ) const = 0;
    virtual void InvalidateStudioGeometry( const model_t *model ) = 0;
    // GPU collections follow their CPU-geometry generation. Static collections
    // are weakly shared; animated collections live until device release.
    virtual std::shared_ptr<StudioModelGpuData> GetStudioGpuData( const model_t *model,
        const std::shared_ptr<const Mdl44::StudioModel> &geometry, bool animated ) const = 0;
    virtual bool StoreStudioGpuData( const model_t *model, const std::shared_ptr<const Mdl44::StudioModel> &geometry,
        const std::shared_ptr<StudioModelGpuData> &gpu, bool animated ) = 0;
    virtual void InvalidateStudioGpuData( const model_t *model ) = 0;
    virtual void ReleaseStudioGpuResources() = 0;

    // Metadata and geometry share the lifetime of the engine model identity.
    virtual StudioMetadataCache &StudioMetadata() = 0;
    virtual void AttachStudioMetadata(model_t *model, const char *name, const unsigned char *bytes, size_t size) = 0;
    virtual void DetachStudioMetadata(model_t *model) = 0;

    // Shared immutable MDL and external animation data, owned by the loader.
    virtual std::shared_ptr<const StudioModelBuffer> AcquireStudioModelBuffer( const std::string &name,
        const unsigned char *bytes, size_t size ) = 0;
    virtual std::shared_ptr<const std::vector<unsigned char> > LoadStudioAnimationBuffer( const std::string &name ) = 0;

	// Safe header values for model info; does not expose a legacy fallback.
	virtual bool GetStudioHeaderInfo( model_t *model, StudioModelHeaderInfo &info ) = 0;
	virtual bool GetStudioCollisionInfo( model_t *model, StudioModelCollisionInfo &info ) = 0;
	virtual bool GetLegacyStudioBoneSurface( model_t *model, int bone, const char *&surface ) = 0;
	virtual const char *GetStudioKeyValueText( model_t *model ) = 0;

	// Get disk size for model
	virtual int			GetModelFileSize( char const *name ) = 0;

	// Finds the model, and loads it if it isn't already present.  Updates reference flags
	virtual model_t		*GetModelForName( const char *name, REFERENCETYPE referencetype ) = 0;
	virtual model_t		*ReferenceModel( const char *name, REFERENCETYPE referencetype ) = 0;
	// Unmasks the referencetype field for the model
	virtual void		ReleaseModel( model_t *model, REFERENCETYPE referencetype ) = 0;
	// Unmasks the specified reference type across all models
	virtual void		ReleaseAllModels( REFERENCETYPE referencetype ) = 0;

	// For any models with referencetype blank, frees all memory associated with the model
	//  and frees up the models slot
	virtual void		UnloadUnreferencedModels( void ) = 0;

	// Material system wants us to flush all studio models from system
	virtual void		Studio_ReleaseModels( void ) = 0;
	// Material system wants us to restore all studio models from system
	virtual void		Studio_RestoreModels( void ) = 0;

	// On the client only, there is some information that is computed at the time we are just
	//  about to render the map the first time.  If we don't change/unload the map, then we
	//  shouldn't have to recompute it each time we reconnect to the same map
	virtual bool		Map_GetRenderInfoAllocated( void ) = 0;
	virtual void		Map_SetRenderInfoAllocated( bool allocated ) = 0;

	// Load all the displacements for rendering. Set bRestoring to true if we're recovering from an alt+tab.
	virtual void		Map_LoadDisplacements( model_t *model, bool bRestoring ) = 0;

	// Print which models are in the cache/known
	virtual void		Print( void ) = 0;

	// Validate version/header of a .bsp file
	virtual bool		Map_IsValid( char const *mapname ) = 0;
};

extern IModelLoader *modelloader;

//-----------------------------------------------------------------------------
// Purpose: Loads the lump to temporary memory and automatically cleans up the
//  memory when it goes out of scope.
//-----------------------------------------------------------------------------

class CMapLoadHelper
{
public:
						CMapLoadHelper( int lumpToLoad );
						~CMapLoadHelper( void );

	// Get raw memory pointer
	byte				*LumpBase( void );
	int					LumpSize( void );
	int					LumpVersion() const;
	const char			*GetMapName( void );
	char				*GetLoadName( void );
	model_t				*GetMap( void );

	static bool			IsSupportedMapVersion( int version );
	static int			MapVersion();

	// Global setup/shutdown
	static void			Init( model_t *map, const char *loadname );
	static void			Shutdown( void );

	// Returns the size of a particular lump without loading it...
	static int			LumpSize( int lumpId );

	// Loads one element in a lump.
	static void			LoadLumpElement( int nLumpId, int nElemIndex, int nElemSize, void *pData );
	static void			LoadLumpData( int nLumpId, int offset, int size, void *pData );

private:

	byte				*m_pData;
	int					m_nLumpSize;
	int					m_nLumpVersion;

};

//-----------------------------------------------------------------------------
// Recomputes translucency for the model...
//-----------------------------------------------------------------------------

void Mod_RecomputeTranslucency( model_t* mod );

//-----------------------------------------------------------------------------
// game lumps
//-----------------------------------------------------------------------------

int Mod_GameLumpSize( int lumpId );
int Mod_GameLumpVersion( int lumpId );
bool Mod_LoadGameLump( int lumpId, void* pBuffer, int size );

// returns the material count...
int Mod_GetMaterialCount( model_t* mod );

// returns the first n materials.
void Mod_GetModelMaterials( model_t* mod, int count, IMaterial** ppMaterial );

// Loads compatibility meshes only when the legacy renderer actually needs them.
bool Mod_EnsureLegacyStudioMeshes( model_t *model );

// Loads VTX for the explicit legacy render header, not the native MDL 44 view.
bool Mod_LoadStudioModelVtxFileIntoTempBuffer( model_t *mod, const studiohdr_t *legacyHeader, CUtlMemory<unsigned char>& tmpVtxMem );

#endif // MOD_LOADER_H