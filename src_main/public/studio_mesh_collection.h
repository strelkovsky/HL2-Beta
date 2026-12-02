// StudioRender-owned model mesh groups and their material variants.
#ifndef STUDIO_MESH_COLLECTION_H
#define STUDIO_MESH_COLLECTION_H
#include "studio_mesh_source.h"
class IMaterial;

struct StudioMeshGroupInfo
{
    void *handle;
    unsigned int body, model, mesh, lod;
    IMaterial *const *materials;
    unsigned int materialCount;
    bool software;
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
};
#endif
