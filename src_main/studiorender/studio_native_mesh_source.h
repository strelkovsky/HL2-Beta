// StudioRender reads VTX strip groups directly from a bounded borrowed view.
#ifndef STUDIO_NATIVE_MESH_SOURCE_H
#define STUDIO_NATIVE_MESH_SOURCE_H
#include "studio_mesh_source.h"
#include "studio_native_mesh_view.h"
#include "studio_vtx7_format.h"
#include <climits>
#include <cstring>

class StudioNativeMeshSource : public IStudioMeshSource
{
public:
    bool Set(const StudioNativeMeshView &view)
    {
        m_view=view;
        return view.vertexCount<=UINT_MAX && view.indexCount<=UINT_MAX && view.stripCount<=UINT_MAX &&
            Span(view.vertexStart,view.vertexCount,sizeof(Vtx7::Vertex)) &&
            Span(view.indexStart,view.indexCount,sizeof(uint16_t)) && Span(view.stripStart,view.stripCount,sizeof(Vtx7::Strip));
    }
    virtual unsigned int VertexCount() const { return m_view.vertexCount<=UINT_MAX ? static_cast<unsigned int>(m_view.vertexCount) : 0; }
    virtual unsigned int IndexCount() const { return m_view.indexCount<=UINT_MAX ? static_cast<unsigned int>(m_view.indexCount) : 0; }
    virtual unsigned int StripCount() const { return m_view.stripCount<=UINT_MAX ? static_cast<unsigned int>(m_view.stripCount) : 0; }
    virtual bool Vertex(unsigned int i, StudioMeshVertex &out) const
    {
        if (i>=m_view.vertexCount || !Span(m_view.vertexStart,m_view.vertexCount,sizeof(Vtx7::Vertex))) return false;
        Vtx7::Vertex vertex;
        std::memcpy(&vertex,m_view.vtx+m_view.vertexStart+static_cast<size_t>(i)*sizeof(vertex),sizeof(vertex));
        if (vertex.numBones>3 || !m_view.mesh.Read(vertex.origMeshVertID,out.vertex)) return false;
        for (unsigned int j=0;j<vertex.numBones;++j)
            if (vertex.boneWeightIndex[j]>=out.vertex.boneCount) return false;
        const float *tangent=m_view.mesh.Tangent(vertex.origMeshVertID);
        if (!tangent) return false;
        std::memcpy(out.tangent,tangent,sizeof(out.tangent));
        std::memcpy(out.weightIndex,vertex.boneWeightIndex,sizeof(out.weightIndex));
        std::memcpy(out.boneId,vertex.boneID,sizeof(out.boneId));
        out.boneCount=vertex.numBones; out.meshVertex=vertex.origMeshVertID;
        return true;
    }
    virtual bool Index(unsigned int i, uint16_t &out) const
    {
        if (i>=m_view.indexCount || !Span(m_view.indexStart,m_view.indexCount,sizeof(uint16_t))) return false;
        std::memcpy(&out,m_view.vtx+m_view.indexStart+static_cast<size_t>(i)*sizeof(out),sizeof(out)); return true;
    }
    virtual bool Strip(unsigned int i, StudioMeshStrip &out) const
    {
        Vtx7::Strip strip;
        if (!ReadStrip(i,strip) || strip.numIndices<0 || strip.indexOffset<0 || strip.numVerts<0 ||
            strip.vertOffset<0 || strip.numBones<0 || strip.numBoneStateChanges<0) return false;
        out.indexCount=strip.numIndices; out.indexOffset=strip.indexOffset;
        out.vertexCount=strip.numVerts; out.vertexOffset=strip.vertOffset;
        out.boneCount=strip.numBones; out.flags=strip.flags; out.boneStateCount=strip.numBoneStateChanges;
        return true;
    }
    virtual bool BoneState(unsigned int stripIndex, unsigned int i, int32_t &hardware, int32_t &bone) const
    {
        Vtx7::Strip strip;
        if (!ReadStrip(stripIndex,strip) || strip.numBoneStateChanges<0 ||
            i>=static_cast<unsigned int>(strip.numBoneStateChanges) || strip.boneStateChangeOffset<0) return false;
        const size_t at=m_view.stripStart+static_cast<size_t>(stripIndex)*sizeof(strip);
        const size_t relative=static_cast<size_t>(strip.boneStateChangeOffset);
        if (relative>m_view.vtxSize-at || !Span(at+relative,strip.numBoneStateChanges,sizeof(Vtx7::BoneStateChange))) return false;
        Vtx7::BoneStateChange state;
        std::memcpy(&state,m_view.vtx+at+relative+static_cast<size_t>(i)*sizeof(state),sizeof(state));
        hardware=state.hardwareID; bone=state.newBoneID; return true;
    }
private:
    bool Span(size_t offset, size_t count, size_t stride) const
    { return m_view.vtx && offset<=m_view.vtxSize && (!stride || count<=(m_view.vtxSize-offset)/stride); }
    bool ReadStrip(unsigned int i, Vtx7::Strip &out) const
    {
        if (i>=m_view.stripCount || !Span(m_view.stripStart,m_view.stripCount,sizeof(out))) return false;
        std::memcpy(&out,m_view.vtx+m_view.stripStart+static_cast<size_t>(i)*sizeof(out),sizeof(out)); return true;
    }
    StudioNativeMeshView m_view;
};
#endif
