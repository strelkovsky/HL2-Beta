// Non-owning model-cache data used synchronously by StudioRender. The cache
// retains the validated MDL/VVD/VTX generation for the entire upload.
#ifndef STUDIO_GEOMETRY_DATA_VIEW_H
#define STUDIO_GEOMETRY_DATA_VIEW_H
#include <cstddef>

struct StudioGeometryDataView
{
    const unsigned char *mdl, *vtx, *vertices;
    const float *tangents;
    size_t mdlSize, vtxSize, vertexCount;
    bool flexAvailable;
    StudioGeometryDataView() : mdl(NULL), vtx(NULL), vertices(NULL), tangents(NULL),
        mdlSize(0), vtxSize(0), vertexCount(0), flexAvailable(false) {}
};
#endif
