// Format-independent mesh data borrowed by StudioRender during upload.
#ifndef STUDIO_MESH_SOURCE_H
#define STUDIO_MESH_SOURCE_H
#include "studio_vertex_view.h"
#include <cstdint>

struct StudioMeshVertex
{
    StudioVertexView::Vertex vertex;
    float tangent[4];
    uint32_t meshVertex;
    unsigned char weightIndex[3], boneCount;
    int8_t boneId[3];
};

struct StudioMeshVertexDelta { float position[3], normal[3]; };

struct StudioMeshStrip
{
    uint32_t indexCount, indexOffset, vertexCount, vertexOffset, boneStateCount;
    uint16_t boneCount;
    unsigned char flags;
};

class IStudioMeshSource
{
public:
    virtual unsigned int VertexCount() const = 0;
    virtual unsigned int IndexCount() const = 0;
    virtual bool Vertex( unsigned int i, StudioMeshVertex &out ) const = 0;
    virtual bool Index( unsigned int i, uint16_t &out ) const = 0;
    virtual unsigned int StripCount() const = 0;
    virtual bool Strip( unsigned int i, StudioMeshStrip &out ) const = 0;
    virtual bool BoneState( unsigned int strip, unsigned int i, int32_t &hardware, int32_t &bone ) const = 0;
};

// Source-compatible aliases for VStudioRender44_007 and VStudioRender013.
typedef StudioMeshVertex Studio44UploadVertex;
typedef StudioMeshVertexDelta Studio44VertexDelta;
typedef StudioMeshStrip Studio44Strip;
typedef IStudioMeshSource IStudio44MeshSource;
#endif
