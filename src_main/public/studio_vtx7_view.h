// Bounded access to VTX 7 hierarchy and material replacement records.
#ifndef STUDIO_VTX7_VIEW_H
#define STUDIO_VTX7_VIEW_H
#include "studio_vtx7_format.h"
#include <cmath>
#include <cstring>

class StudioVtx7View
{
public:
    StudioVtx7View(const unsigned char *data,size_t size) : m_data(data),m_size(size) {}
    bool Span(size_t offset,size_t count,size_t stride) const
    { return m_data && offset<=m_size && (!stride || count<=(m_size-offset)/stride); }
    bool Child(size_t parent,size_t countOffset,size_t offsetOffset,size_t stride,size_t &start,uint32_t &count) const
    {
        if (!Span(parent,countOffset+4,1) || !Span(parent,offsetOffset+4,1)) return false;
        count=Read32(parent+countOffset); const uint32_t relative=Read32(parent+offsetOffset);
        if (relative>m_size-parent) return false;
        start=parent+relative; return Span(start,count,stride);
    }
    bool LodCount(uint32_t &count) const
    {
        if (!Span(0,1,sizeof(Vtx7::FileHeader))) return false;
        count=Read32(offsetof(Vtx7::FileHeader,numLODs)); return count>0 && count<=8;
    }
    bool LodSwitchPoint(size_t lod,float &out) const
    {
        size_t start; uint32_t count;
        if (!Child(0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || !count ||
            !Child(start,offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || !count ||
            !Child(start,offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
        float value; std::memcpy(&value,m_data+start+lod*sizeof(Vtx7::ModelLod)+offsetof(Vtx7::ModelLod,switchPoint),sizeof(value));
        if (!std::isfinite(value)) return false;
        out=value; return true;
    }
    bool GroupList(size_t body,size_t model,size_t lod,size_t mesh,size_t &start,uint32_t &count) const
    {
        if (!Child(0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || body>=count) return false;
        if (!Child(start+body*sizeof(Vtx7::BodyPart),offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || model>=count) return false;
        if (!Child(start+model*sizeof(Vtx7::Model),offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
        if (!Child(start+lod*sizeof(Vtx7::ModelLod),offsetof(Vtx7::ModelLod,numMeshes),offsetof(Vtx7::ModelLod,meshOffset),sizeof(Vtx7::Mesh),start,count) || mesh>=count) return false;
        return Child(start+mesh*sizeof(Vtx7::Mesh),offsetof(Vtx7::Mesh,numStripGroups),offsetof(Vtx7::Mesh,stripGroupOffset),sizeof(Vtx7::StripGroup),start,count);
    }
    bool ReplacementList(size_t lod,size_t &entries,uint32_t &count) const
    {
        uint32_t lods;
        if (!LodCount(lods) || lod>=lods) return false;
        const size_t start=Read32(offsetof(Vtx7::FileHeader,materialReplacementListOffset));
        if (!Span(start,lods,8)) return false;
        const size_t at=start+lod*8; count=Read32(at);
        if (!count) { entries=0; return true; }
        int32_t relative; std::memcpy(&relative,m_data+at+4,4);
        return Relative(at,relative,entries) && Span(entries,count,6);
    }
    bool Replacement(size_t lod,size_t entry,size_t materialCount,uint16_t &material,const char *&name) const
    {
        size_t entries; uint32_t count;
        if (!ReplacementList(lod,entries,count) || entry>=count) return false;
        const size_t at=entries+entry*6; int16_t index; int32_t relative;
        std::memcpy(&index,m_data+at,2); std::memcpy(&relative,m_data+at+2,4);
        size_t nameAt;
        if (index<0 || static_cast<size_t>(index)>=materialCount || !Relative(at,relative,nameAt) ||
            nameAt>=m_size || !std::memchr(m_data+nameAt,0,m_size-nameAt)) return false;
        material=static_cast<uint16_t>(index); name=reinterpret_cast<const char *>(m_data+nameAt); return true;
    }
private:
    uint32_t Read32(size_t at) const { uint32_t value; std::memcpy(&value,m_data+at,4); return value; }
    bool Relative(size_t base,int32_t relative,size_t &out) const
    { const int64_t value=static_cast<int64_t>(base)+relative; if (value<0 || static_cast<uint64_t>(value)>m_size) return false; out=static_cast<size_t>(value); return true; }
    const unsigned char *m_data; size_t m_size;
};
#endif
