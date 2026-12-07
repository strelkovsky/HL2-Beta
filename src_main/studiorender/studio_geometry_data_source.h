// StudioRender's bounded view of the validated MDL/VVD/VTX cache generation.
#ifndef STUDIO_GEOMETRY_DATA_SOURCE_H
#define STUDIO_GEOMETRY_DATA_SOURCE_H
#include "studio_geometry_data_view.h"
#include "studio_mesh_model_source.h"
#include "studio_vtx7_format.h"
#include "studio44.h"
#include <climits>
#include <cmath>
#include <cstring>

class StudioGeometryDataSource : public IStudioGeometrySource
{
public:
    explicit StudioGeometryDataSource(const StudioGeometryDataView &data)
        : m_data(data), m_header(), m_valid(false), m_prepared(false), m_body(0), m_model(0), m_meshIndex(0),
          m_mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0), m_meshHasFlex(false)
    {
        m_valid=Studio44::ReadHeader(data.mdl,data.mdlSize,sizeof(m_header),m_header) &&
            data.vtx && data.vtxSize>=sizeof(Vtx7::FileHeader) && Read32(0)==7 &&
            Read32(offsetof(Vtx7::FileHeader,checksum))==static_cast<uint32_t>(m_header.checksum) &&
            Read32(offsetof(Vtx7::FileHeader,numLODs))>0 && Read32(offsetof(Vtx7::FileHeader,numLODs))<=8 &&
            (!data.vertexCount || data.vertices);
    }
    virtual bool Counts(unsigned int &bodies, unsigned int &skins, unsigned int &lods) const
    {
        if (!m_valid || m_header.numbodyparts<0 || m_header.numskinfamilies<0) return false;
        bodies=m_header.numbodyparts; skins=m_header.numskinfamilies;
        lods=Read32(offsetof(Vtx7::FileHeader,numLODs)); return true;
    }
    virtual bool BodyPart(unsigned int body, int &base, unsigned int &models) const
    {
        Studio44::bodypart_t part;
        if (!m_valid || body>INT_MAX || !Studio44::GeometryBodyPart(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),part)) return false;
        base=part.base; models=static_cast<unsigned int>(part.modelCount); return true;
    }
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const
    {
        Studio44::model_t submodel;
        if (!m_valid || body>INT_MAX || model>INT_MAX ||
            !Studio44::GeometryModel(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),submodel) || submodel.meshCount<0) return false;
        meshes=static_cast<unsigned int>(submodel.meshCount); return true;
    }
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh)
    {
        m_prepared=false;
        Studio44::model_t submodel; Studio44::mesh_t entry;
        if (!m_valid || body>INT_MAX || model>INT_MAX || mesh>INT_MAX ||
            !Studio44::GeometryModel(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),submodel) ||
            !Studio44::GeometryMesh(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),static_cast<int>(mesh),entry) ||
            submodel.vertexOffset<0 || submodel.vertexOffset%48 || entry.vertexOffset<0 || entry.vertexCount<0 ||
            (m_data.flexAvailable && entry.flexCount<0)) return false;
        const size_t start=static_cast<size_t>(submodel.vertexOffset/48)+static_cast<size_t>(entry.vertexOffset);
        const size_t count=static_cast<size_t>(entry.vertexCount);
        if (start>m_data.vertexCount || count>m_data.vertexCount-start || start>static_cast<size_t>(-1)/48 || start>static_cast<size_t>(-1)/16) return false;
        const void *vertices=count ? m_data.vertices+start*48 : NULL;
        const float *tangents=count && m_data.tangents ? reinterpret_cast<const float *>(reinterpret_cast<const unsigned char *>(m_data.tangents)+start*16) : NULL;
        m_mesh=StudioVertexView::Mesh(StudioVertexView::Mesh::Vvd4,vertices,tangents,count);
        m_meshHasFlex=m_data.flexAvailable && entry.flexCount!=0;
        m_body=body; m_model=model; m_meshIndex=mesh; m_prepared=true; return true;
    }
    virtual StudioMaterialView Materials() const
    { return StudioMaterialView(this,m_valid && m_header.numtextures>0 ? m_header.numtextures : 0,
        m_valid && m_header.numcdtextures>0 ? m_header.numcdtextures : 0,MaterialName,MaterialPath); }
    virtual bool MaterialIndex(unsigned int skin, unsigned int &material) const
    {
        Studio44::mesh_t entry; uint16_t index;
        if (!m_prepared || skin>INT_MAX || !Studio44::GeometryMesh(m_data.mdl,m_data.mdlSize,m_header,
            static_cast<int>(m_body),static_cast<int>(m_model),static_cast<int>(m_meshIndex),entry) ||
            !Studio44::SkinMaterial(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(skin),entry.material,index)) return false;
        material=index; return true;
    }
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const
    {
        size_t entries; uint32_t n;
        if (!ReplacementList(lod,entries,n)) return false;
        count=n; return true;
    }
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const
    {
        size_t entries; uint32_t count;
        if (!ReplacementList(lod,entries,count) || entry>=count) return false;
        const size_t at=entries+static_cast<size_t>(entry)*6;
        int16_t index; int32_t relative;
        std::memcpy(&index,m_data.vtx+at,2); std::memcpy(&relative,m_data.vtx+at+2,4);
        size_t nameAt;
        if (index<0 || index>=m_header.numtextures || !Relative(at,relative,nameAt) || nameAt>=m_data.vtxSize ||
            !std::memchr(m_data.vtx+nameAt,0,m_data.vtxSize-nameAt)) return false;
        material=static_cast<unsigned int>(index); name=reinterpret_cast<const char *>(m_data.vtx+nameAt); return true;
    }
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const
    {
        size_t start; uint32_t count;
        if (!m_valid || !Child(0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || !count ||
            !Child(start,offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || !count ||
            !Child(start,offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
        float value; std::memcpy(&value,m_data.vtx+start+static_cast<size_t>(lod)*sizeof(Vtx7::ModelLod)+offsetof(Vtx7::ModelLod,switchPoint),sizeof(value));
        if (!std::isfinite(value)) return false;
        out=value; return true;
    }
    virtual bool GroupCount(unsigned int lod, unsigned int &count) const
    { size_t start; uint32_t n; if (!GroupList(lod,start,n)) return false; count=n; return true; }
    virtual bool NativeGroup(unsigned int lod, unsigned int group, StudioNativeMeshView &out, bool &hardware, bool &flex) const
    {
        size_t start; uint32_t count;
        if (!GroupList(lod,start,count) || group>=count) return false;
        const size_t at=start+static_cast<size_t>(group)*sizeof(Vtx7::StripGroup);
        size_t vertices,indices,strips; uint32_t nVertices,nIndices,nStrips;
        if (!Child(at,offsetof(Vtx7::StripGroup,numVerts),offsetof(Vtx7::StripGroup,vertOffset),sizeof(Vtx7::Vertex),vertices,nVertices) ||
            !Child(at,offsetof(Vtx7::StripGroup,numIndices),offsetof(Vtx7::StripGroup,indexOffset),sizeof(uint16_t),indices,nIndices) ||
            !Child(at,offsetof(Vtx7::StripGroup,numStrips),offsetof(Vtx7::StripGroup,stripOffset),sizeof(Vtx7::Strip),strips,nStrips)) return false;
        Vtx7::StripGroup entry; std::memcpy(&entry,m_data.vtx+at,sizeof(entry));
        StudioNativeMeshView view; view.mesh=m_mesh; view.vtx=m_data.vtx; view.vtxSize=m_data.vtxSize;
        view.vertexStart=vertices; view.vertexCount=nVertices; view.indexStart=indices; view.indexCount=nIndices;
        view.stripStart=strips; view.stripCount=nStrips; out=view;
        hardware=(entry.flags & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0;
        flex=m_data.flexAvailable && (m_meshHasFlex || (entry.flags & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0);
        return true;
    }
private:
    bool Span(size_t offset,size_t count,size_t stride) const
    { return offset<=m_data.vtxSize && (!stride || count<=(m_data.vtxSize-offset)/stride); }
    uint32_t Read32(size_t at) const { uint32_t value; std::memcpy(&value,m_data.vtx+at,4); return value; }
    bool Child(size_t parent,size_t countOffset,size_t offsetOffset,size_t stride,size_t &start,uint32_t &count) const
    {
        if (!Span(parent,countOffset+4,1) || !Span(parent,offsetOffset+4,1)) return false;
        count=Read32(parent+countOffset); const uint32_t relative=Read32(parent+offsetOffset);
        if (relative>m_data.vtxSize-parent) return false;
        start=parent+relative; return Span(start,count,stride);
    }
    bool Relative(size_t base,int32_t relative,size_t &out) const
    { const int64_t value=static_cast<int64_t>(base)+relative; if (value<0 || static_cast<uint64_t>(value)>m_data.vtxSize) return false; out=static_cast<size_t>(value); return true; }
    bool ReplacementList(unsigned int lod,size_t &entries,uint32_t &count) const
    {
        if (!m_valid || lod>=Read32(offsetof(Vtx7::FileHeader,numLODs))) return false;
        const size_t start=Read32(offsetof(Vtx7::FileHeader,materialReplacementListOffset));
        if (!Span(start,Read32(offsetof(Vtx7::FileHeader,numLODs)),8)) return false;
        const size_t at=start+static_cast<size_t>(lod)*8; count=Read32(at);
        if (!count) { entries=0; return true; }
        int32_t relative; std::memcpy(&relative,m_data.vtx+at+4,4);
        return Relative(at,relative,entries) && Span(entries,count,6);
    }
    bool GroupList(unsigned int lod,size_t &start,uint32_t &count) const
    {
        if (!m_valid || !m_prepared) return false;
        if (!Child(0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || m_body>=count) return false;
        if (!Child(start+static_cast<size_t>(m_body)*sizeof(Vtx7::BodyPart),offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || m_model>=count) return false;
        if (!Child(start+static_cast<size_t>(m_model)*sizeof(Vtx7::Model),offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
        if (!Child(start+static_cast<size_t>(lod)*sizeof(Vtx7::ModelLod),offsetof(Vtx7::ModelLod,numMeshes),offsetof(Vtx7::ModelLod,meshOffset),sizeof(Vtx7::Mesh),start,count) || m_meshIndex>=count) return false;
        return Child(start+static_cast<size_t>(m_meshIndex)*sizeof(Vtx7::Mesh),offsetof(Vtx7::Mesh,numStripGroups),offsetof(Vtx7::Mesh,stripGroupOffset),sizeof(Vtx7::StripGroup),start,count);
    }
    static const char *MaterialName(const void *context,size_t index)
    {
        const StudioGeometryDataSource &source=*static_cast<const StudioGeometryDataSource *>(context); const char *name=NULL;
        return index<=INT_MAX && Studio44::TextureName(source.m_data.mdl,source.m_data.mdlSize,source.m_header,static_cast<int>(index),name) ? name : NULL;
    }
    static const char *MaterialPath(const void *context,size_t index)
    {
        const StudioGeometryDataSource &source=*static_cast<const StudioGeometryDataSource *>(context); const char *path=NULL;
        return index<=INT_MAX && Studio44::TexturePath(source.m_data.mdl,source.m_data.mdlSize,source.m_header,static_cast<int>(index),path) ? path : NULL;
    }
    StudioGeometryDataView m_data; Studio44::studiohdr_t m_header;
    bool m_valid,m_prepared; unsigned int m_body,m_model,m_meshIndex;
    StudioVertexView::Mesh m_mesh; bool m_meshHasFlex;
};
#endif
