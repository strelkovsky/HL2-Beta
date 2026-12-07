#ifndef STUDIO_MESH_MODEL_SOURCE_H
#define STUDIO_MESH_MODEL_SOURCE_H
#include "studio_mesh_source.h"
#include "studio_material_view.h"
#include "studio_native_mesh_view.h"

// Non-owning model data adapter. A returned group is valid until the next
// Group or PrepareMesh call, and only needs to survive synchronous upload.
class IStudioMeshModelSource
{
public:
    virtual bool Counts(unsigned int &bodies, unsigned int &skins, unsigned int &lods) const = 0;
    virtual bool BodyPart(unsigned int body, int &base, unsigned int &models) const = 0;
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const = 0;
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh) = 0;
    virtual StudioMaterialView Materials() const = 0;
    virtual bool MaterialName(unsigned int skin, unsigned int lod, const char *&name) const = 0;
    virtual const IStudioMeshSource *Group(unsigned int lod, unsigned int group,
                                          bool &hardware, bool &flex) = 0;
};

// VTX replacement entries remain owned by the model source.
class IStudioMeshModelSource2 : public IStudioMeshModelSource
{
public:
    virtual bool MaterialIndex(unsigned int skin, unsigned int &material) const = 0;
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const = 0;
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const = 0;
};

class IStudioMeshModelSource3 : public IStudioMeshModelSource2
{
public:
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const = 0;
};

// Explicit counts let the renderer distinguish an exhausted group list from
// an invalid group encountered while uploading a validated model.
class IStudioMeshModelSource4 : public IStudioMeshModelSource3
{
public:
    virtual bool GroupCount(unsigned int lod, unsigned int &count) const = 0;
};

// VTX and VVD data are borrowed only during synchronous upload; the model
// cache retains ownership of both buffers and their validated generation.
class IStudioMeshModelSource5 : public IStudioMeshModelSource4
{
public:
    virtual bool NativeGroup(unsigned int lod, unsigned int group, StudioNativeMeshView &out,
                             bool &hardware, bool &flex) const = 0;
};

// Current model-cache input. Unlike the compatibility interfaces above, it
// exposes no per-vertex adapter: StudioRender reads each bounded VTX view.
class IStudioGeometrySource
{
public:
    virtual bool Counts(unsigned int &bodies, unsigned int &skins, unsigned int &lods) const = 0;
    virtual bool BodyPart(unsigned int body, int &base, unsigned int &models) const = 0;
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const = 0;
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh) = 0;
    virtual StudioMaterialView Materials() const = 0;
    virtual bool MaterialIndex(unsigned int skin, unsigned int &material) const = 0;
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const = 0;
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const = 0;
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const = 0;
    virtual bool GroupCount(unsigned int lod, unsigned int &count) const = 0;
    virtual bool NativeGroup(unsigned int lod, unsigned int group, StudioNativeMeshView &out,
                             bool &hardware, bool &flex) const = 0;
};
#endif
