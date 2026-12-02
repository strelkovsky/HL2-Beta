// Experimental, separate interface for MDL 44 geometry.
#ifndef ISTUDIORENDER44_H
#define ISTUDIORENDER44_H

#include "studio_mesh_source.h"

#define STUDIO_RENDER_44_INTERFACE_VERSION "VStudioRender44_007"

class IMaterialSystem;
class IMaterial;

class IStudioRender44
{
public:
    // The returned opaque handle owns one GPU mesh; release it before the
    // material system or StudioRender is shut down.
    virtual void *CreateMesh( IMaterialSystem *materials, IMaterial *material, const IStudio44MeshSource &source ) = 0;
    // Software groups retain source vertices and skin them when drawn.
    virtual void *CreateSoftwareMesh( IMaterialSystem *materials, IMaterial *material, const IStudio44MeshSource &source ) = 0;
    virtual void DestroyMesh( void *handle ) = 0;
    // transform points to a row-major 3x4 model-to-world matrix.
    virtual bool DrawMesh( void *handle, IMaterial *material, const float *transform, float alpha ) = 0;
    // boneMatrices contains boneCount row-major 3x4 model-space skin matrices.
    virtual bool DrawSkinnedMesh( void *handle, IMaterial *material, const float *transform,
                                  const float *boneMatrices, unsigned int boneCount, float alpha,
                                  const Studio44VertexDelta *deltas, unsigned int deltaCount ) = 0;
};
#endif
