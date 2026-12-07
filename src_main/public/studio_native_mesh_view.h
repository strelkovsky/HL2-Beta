// Borrowed, bounded VTX group and its VVD mesh. The model-cache generation
// must remain alive until synchronous StudioRender upload has completed.
#ifndef STUDIO_NATIVE_MESH_VIEW_H
#define STUDIO_NATIVE_MESH_VIEW_H
#include "studio_vertex_view.h"
#include <cstddef>

struct StudioNativeMeshView
{
    StudioVertexView::Mesh mesh;
    const unsigned char *vtx;
    size_t vtxSize, vertexStart, vertexCount, indexStart, indexCount, stripStart, stripCount;
    StudioNativeMeshView() : mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0), vtx(NULL), vtxSize(0),
        vertexStart(0), vertexCount(0), indexStart(0), indexCount(0), stripStart(0), stripCount(0) {}
};
#endif
