// StudioRender-owned model mesh groups and their material variants.
#ifndef STUDIO_MESH_COLLECTION_H
#define STUDIO_MESH_COLLECTION_H
#include "studio_mesh_source.h"
#include "studio_mesh_flex.h"
#include "studio_mesh_face.h"
#include "studio_material_view.h"
#include "studio_mesh_model_source.h"
class IMaterial;
struct StudioGeometryDataView;

struct StudioMeshGroupInfo
{
    void *handle;
    unsigned int body, model, mesh, lod;
    IMaterial *const *materials;
    unsigned int materialCount;
    bool software;
};

enum StudioMeshDrawPass { STUDIO_MESH_ALL, STUDIO_MESH_OPAQUE, STUDIO_MESH_TRANSLUCENT };

// Called synchronously before a selected skinned mesh is drawn. The delta
// buffer remains owned by the caller and must survive until the next callback.
class IStudioMeshDrawCallback
{
public:
    virtual bool Prepare( const StudioMeshGroupInfo &group, IMaterial *material,
                          const StudioMeshVertexDelta *&deltas, unsigned int &count ) = 0;
};

// Both the callback and its returned flex source are borrowed for one draw.
class IStudioMeshFlexCallback
{
public:
    virtual bool Prepare( const StudioMeshGroupInfo &group, IMaterial *material,
                          const IStudioMeshFlexSource *&flex ) = 0;
};

class IStudioMeshFaceCallback
{
public:
    virtual bool Prepare( const StudioMeshGroupInfo &group, const IStudioMeshFlexSource *&flex,
                          StudioMeshFace &face ) = 0;
};

// Views returned by Get remain valid until the next mutation or destruction.
// Destroy the collection before StudioRender and the material system shut down.
class IStudioMeshCollection
{
public:
    virtual bool Add( IMaterial *const *materials, unsigned int materialCount,
        const IStudioMeshSource &source, unsigned int body, unsigned int model,
        unsigned int mesh, unsigned int lod, bool software ) = 0;
    virtual void Clear() = 0;
    virtual unsigned int Count() const = 0;
    virtual bool Get( unsigned int index, StudioMeshGroupInfo &out ) const = 0;
    virtual void ClearBodyParts() = 0;
    virtual bool AddBodyPart( int base, unsigned int modelCount ) = 0;
    virtual bool Select( unsigned int index, int body, unsigned int skin, unsigned int lod,
                         StudioMeshGroupInfo &out, IMaterial *&material ) const = 0;
    virtual bool HasSkin( unsigned int skin, int body ) const = 0;
    virtual bool HasPass( unsigned int skin, bool translucent ) const = 0;
    virtual bool Draw( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass, int body ) const = 0;
    virtual bool DrawSkinned( const float *transform, unsigned int skin, const float *bones,
                              unsigned int boneCount, int body, IStudioMeshDrawCallback *callback ) const = 0;
    virtual bool DrawSkinnedFlex( const float *transform, unsigned int skin, const float *bones,
                                  unsigned int boneCount, int body, IStudioMeshFlexCallback *callback ) const = 0;
    virtual bool DrawSkinnedFace( const float *transform, unsigned int skin, const float *bones,
                                  unsigned int boneCount, int body, IStudioMeshFaceCallback *callback ) const = 0;
    // Reports groups skipped when the caller accepts only hardware skinning.
    virtual bool AddModelGroup( IMaterial *const *materials, unsigned int materialCount,
        const IStudioMeshSource &source, unsigned int body, unsigned int model,
        unsigned int mesh, unsigned int lod, bool hasHardwareData, bool hasFlex,
        bool allowSoftware, bool &skipped ) = 0;
    // Names and the model view are borrowed only for this call. Material
    // pointers remain owned by the material system until added to a group.
    virtual bool ResolveModelMaterials( const StudioMaterialView &view,
        const char *const *names, unsigned int count, unsigned int lod, IMaterial **out ) const = 0;
    virtual bool LoadModel( IStudioMeshModelSource &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual bool LoadModelWithReplacements( IStudioMeshModelSource2 &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual bool LoadModelWithLods( IStudioMeshModelSource3 &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual unsigned int LodCount() const = 0;
    virtual bool LodSwitchPoint( unsigned int lod, float &out ) const = 0;
    virtual bool LodForPixelWidth( float unitSpherePixels, unsigned int &lod, float &metric ) const = 0;
    virtual bool HasSkinAtLod( unsigned int skin, int body, unsigned int lod ) const = 0;
    virtual bool DrawAtLod( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass, int body, unsigned int lod ) const = 0;
    virtual bool DrawSkinnedFaceAtLod( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, unsigned int lod ) const = 0;
    // StudioRender selects a visible LOD and reports it for diagnostics.
    virtual bool DrawModelWithLod( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass,
        int body, float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric ) const = 0;
    virtual bool DrawSkinnedModelWithLod( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float unitSpherePixels,
        int forcedLod, unsigned int &selected, float &metric ) const = 0;
    virtual bool DrawModelWithRenderState( const float *transform, unsigned int skin, float alpha, const float *color,
        StudioMeshDrawPass pass, int body, float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric ) const = 0;
    virtual bool DrawSkinnedModelWithRenderState( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric ) const = 0;
    virtual bool DrawSkinnedModelWithPass( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        StudioMeshDrawPass pass, float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric ) const = 0;
    // proxyData is the renderable passed to IMaterialSystem::Bind, borrowed for this draw.
    virtual bool DrawSkinnedModelWithProxy( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        StudioMeshDrawPass pass, float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric,
        void *proxyData ) const = 0;
    // Explicit LOD variant for shadow LODs, which visible-LOD selection skips.
    virtual bool DrawSkinnedFaceAtLodWithProxy( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, unsigned int lod, void *proxyData ) const = 0;
    virtual bool DrawModelWithProxy( const float *transform, unsigned int skin, float alpha, const float *color,
        StudioMeshDrawPass pass, int body, float unitSpherePixels, int forcedLod, unsigned int &selected, float &metric,
        void *proxyData ) const = 0;
    virtual bool DrawAtLodWithProxy( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass,
        int body, unsigned int lod, void *proxyData ) const = 0;
    // Query the selected body and skin across visible LODs. A non-null
    // renderable is passed to proxies before testing their material state.
    virtual bool HasPassWithProxy( unsigned int skin, int body, bool translucent, void *proxyData ) const = 0;
    // Load transactionally, treating a missing group inside the declared
    // range as an error instead of silently accepting a partial model.
    virtual bool LoadModelWithGroupCounts( IStudioMeshModelSource4 &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual bool LoadModelWithNativeGroups( IStudioMeshModelSource5 &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual bool LoadStudioGeometry( IStudioGeometrySource &source, bool allowSoftware, unsigned int &skipped ) = 0;
    virtual bool LoadStudioGeometryData( const StudioGeometryDataView &data, bool allowSoftware, unsigned int &skipped ) = 0;
};
#endif
