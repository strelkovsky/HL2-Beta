// StudioRender's bounded view of the validated MDL/VVD/VTX cache generation.
#ifndef STUDIO_GEOMETRY_DATA_SOURCE_H
#define STUDIO_GEOMETRY_DATA_SOURCE_H
#include "studio_geometry_data_view.h"
#include "studio_mesh_model_source.h"
#include "studio_vtx7_format.h"
#include "studio_vtx7_view.h"
#include "studio.h"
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
        m_valid=StudioFormat::ReadHeader(data.mdl,data.mdlSize,sizeof(m_header),m_header) &&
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
        StudioFormat::bodypart_t part;
        if (!m_valid || body>INT_MAX || !StudioFormat::GeometryBodyPart(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),part)) return false;
        base=part.base; models=static_cast<unsigned int>(part.modelCount); return true;
    }
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const
    {
        StudioFormat::model_t submodel;
        if (!m_valid || body>INT_MAX || model>INT_MAX ||
            !StudioFormat::GeometryModel(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),submodel) || submodel.meshCount<0) return false;
        meshes=static_cast<unsigned int>(submodel.meshCount); return true;
    }
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh)
    {
        m_prepared=false;
        StudioFormat::model_t submodel; StudioFormat::mesh_t entry;
        if (!m_valid || body>INT_MAX || model>INT_MAX || mesh>INT_MAX ||
            !StudioFormat::GeometryModel(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),submodel) ||
            !StudioFormat::GeometryMesh(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(body),static_cast<int>(model),static_cast<int>(mesh),entry) ||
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
        StudioFormat::mesh_t entry; uint16_t index;
        if (!m_prepared || skin>INT_MAX || !StudioFormat::GeometryMesh(m_data.mdl,m_data.mdlSize,m_header,
            static_cast<int>(m_body),static_cast<int>(m_model),static_cast<int>(m_meshIndex),entry) ||
            !StudioFormat::SkinMaterial(m_data.mdl,m_data.mdlSize,m_header,static_cast<int>(skin),entry.material,index)) return false;
        material=index; return true;
    }
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const
    {
        size_t entries; uint32_t n;
        if (!m_valid || !StudioVtx7View(m_data.vtx,m_data.vtxSize).ReplacementList(lod,entries,n)) return false;
        count=n; return true;
    }
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const
    {
        uint16_t index;
        if (!m_valid || m_header.numtextures<0 || !StudioVtx7View(m_data.vtx,m_data.vtxSize).Replacement(
            lod,entry,static_cast<size_t>(m_header.numtextures),index,name)) return false;
        material=index; return true;
    }
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const
    { return m_valid && StudioVtx7View(m_data.vtx,m_data.vtxSize).LodSwitchPoint(lod,out); }
    virtual bool GroupCount(unsigned int lod, unsigned int &count) const
    {
        size_t start; uint32_t n;
        if (!m_valid || !m_prepared || !StudioVtx7View(m_data.vtx,m_data.vtxSize).GroupList(m_body,m_model,lod,m_meshIndex,start,n)) return false;
        count=n; return true;
    }
    virtual bool NativeGroup(unsigned int lod, unsigned int group, StudioNativeMeshView &out, bool &hardware, bool &flex) const
    {
        size_t start; uint32_t count;
        const StudioVtx7View vtx(m_data.vtx,m_data.vtxSize);
        if (!m_valid || !m_prepared || !vtx.GroupList(m_body,m_model,lod,m_meshIndex,start,count) || group>=count) return false;
        const size_t at=start+static_cast<size_t>(group)*sizeof(Vtx7::StripGroup);
        size_t vertices,indices,strips; uint32_t nVertices,nIndices,nStrips;
        if (!vtx.Child(at,offsetof(Vtx7::StripGroup,numVerts),offsetof(Vtx7::StripGroup,vertOffset),sizeof(Vtx7::Vertex),vertices,nVertices) ||
            !vtx.Child(at,offsetof(Vtx7::StripGroup,numIndices),offsetof(Vtx7::StripGroup,indexOffset),sizeof(uint16_t),indices,nIndices) ||
            !vtx.Child(at,offsetof(Vtx7::StripGroup,numStrips),offsetof(Vtx7::StripGroup,stripOffset),sizeof(Vtx7::Strip),strips,nStrips)) return false;
        Vtx7::StripGroup entry; std::memcpy(&entry,m_data.vtx+at,sizeof(entry));
        StudioNativeMeshView view; view.mesh=m_mesh; view.vtx=m_data.vtx; view.vtxSize=m_data.vtxSize;
        view.vertexStart=vertices; view.vertexCount=nVertices; view.indexStart=indices; view.indexCount=nIndices;
        view.stripStart=strips; view.stripCount=nStrips; out=view;
        hardware=(entry.flags & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0;
        flex=m_data.flexAvailable && (m_meshHasFlex || (entry.flags & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0);
        return true;
    }
private:
    uint32_t Read32(size_t at) const { uint32_t value; std::memcpy(&value,m_data.vtx+at,4); return value; }
    static const char *MaterialName(const void *context,size_t index)
    {
        const StudioGeometryDataSource &source=*static_cast<const StudioGeometryDataSource *>(context); const char *name=NULL;
        return index<=INT_MAX && StudioFormat::TextureName(source.m_data.mdl,source.m_data.mdlSize,source.m_header,static_cast<int>(index),name) ? name : NULL;
    }
    static const char *MaterialPath(const void *context,size_t index)
    {
        const StudioGeometryDataSource &source=*static_cast<const StudioGeometryDataSource *>(context); const char *path=NULL;
        return index<=INT_MAX && StudioFormat::TexturePath(source.m_data.mdl,source.m_data.mdlSize,source.m_header,static_cast<int>(index),path) ? path : NULL;
    }
    StudioGeometryDataView m_data; StudioFormat::Header m_header;
    bool m_valid,m_prepared; unsigned int m_body,m_model,m_meshIndex;
    StudioVertexView::Mesh m_mesh; bool m_meshHasFlex;
};
#endif
