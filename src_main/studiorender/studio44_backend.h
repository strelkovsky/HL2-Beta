#ifndef STUDIO44_BACKEND_H
#define STUDIO44_BACKEND_H
class IMaterialSystem;
class IMaterial;
class IStudio44MeshSource;
struct Studio44VertexDelta;

void *Studio44BackendCreate( IMaterialSystem *materials, IMaterial *material, const IStudio44MeshSource &source, bool software );
void Studio44BackendDestroy( void *handle );
bool Studio44BackendDraw( void *handle, IMaterial *material, const float *transform, float alpha );
bool Studio44BackendDrawSkinned( void *handle, IMaterial *material, const float *transform,
    const float *bones, unsigned int boneCount, float alpha, const Studio44VertexDelta *deltas, unsigned int deltaCount );
#endif
