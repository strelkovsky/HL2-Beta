#ifndef STUDIO_MESH_BACKEND_H
#define STUDIO_MESH_BACKEND_H
class IMaterialSystem;
class IMaterial;
class IStudioRender038;
#include "studio_mesh_source.h"
#include "studio_mesh_collection.h"
#include <vector>
bool StudioMeshBuildFlexDeltas( const IStudioMeshFlexSource &source, std::vector<StudioMeshVertexDelta> &out );

typedef IMaterial *(*StudioMeshMaterialResolver)( IStudioRender038 *renderer, IMaterial *original, bool prepare );
IStudioMeshCollection *StudioMeshCollectionCreate( IMaterialSystem *materials, IStudioRender038 *renderer, StudioMeshMaterialResolver resolver );
void StudioMeshCollectionDestroy( IStudioMeshCollection *collection );

void *StudioMeshBackendCreate( IMaterialSystem *materials, IMaterial *material, const IStudioMeshSource &source, bool software );
void StudioMeshBackendDestroy( void *handle );
bool StudioMeshBackendDraw( void *handle, IMaterial *material, const float *transform, float alpha );
bool StudioMeshBackendDrawSkinned( void *handle, IMaterial *material, const float *transform,
    const float *bones, unsigned int boneCount, float alpha, const StudioMeshVertexDelta *deltas, unsigned int deltaCount );
#endif
