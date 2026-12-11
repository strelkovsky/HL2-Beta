// Validate release MDL/VVD/VTX geometry directly against the native header.
#ifndef ENGINE_MDL44_NATIVE_VALIDATE_H
#define ENGINE_MDL44_NATIVE_VALIDATE_H

#include "studio.h"
#include "vtx7_converter.h"
#include "vtx7_format.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Mdl44NativeValidate
{
    inline bool Header(const unsigned char *mdl, size_t size, uint32_t vertexLimit,
                       bool staticOnly, StudioFormat::Header &out)
    {
        StudioFormat::Header header;
        if (!StudioFormat::ReadHeader(mdl,size,sizeof(header),header) ||
            (staticOnly && !(header.flags & 16)) ||
            (staticOnly ? header.numbones != 1 : header.numbones <= 0 || header.numbones > 128) ||
            header.numtextures < 0 || header.textureindex < 0 || header.numcdtextures < 0 || header.cdtextureindex < 0 ||
            header.numbodyparts < 0 || header.bodypartindex < 0 || header.numskinref < 0 || header.numskinfamilies < 0 || header.skinindex < 0) return false;
        const size_t length=static_cast<size_t>(header.length);
        const size_t textures=static_cast<size_t>(header.textureindex), paths=static_cast<size_t>(header.cdtextureindex);
        const size_t bodies=static_cast<size_t>(header.bodypartindex);
        if (textures > length || static_cast<size_t>(header.numtextures) > (length-textures)/64 ||
            paths > length || static_cast<size_t>(header.numcdtextures) > (length-paths)/sizeof(uint32_t) ||
            bodies > length || static_cast<size_t>(header.numbodyparts) > (length-bodies)/sizeof(StudioFormat::bodypart_t)) return false;
        const size_t refs=static_cast<size_t>(header.numskinref), families=static_cast<size_t>(header.numskinfamilies);
        const size_t skins=static_cast<size_t>(header.skinindex);
        if (skins > length || refs > length/sizeof(uint16_t) || families > length/sizeof(uint16_t) ||
            (families && refs > (length-skins)/sizeof(uint16_t)/families)) return false;
        const char *text;
        for (int i=0;i<header.numtextures;++i)
            if (!StudioFormat::TextureName(mdl,length,header,i,text)) return false;
        for (int i=0;i<header.numcdtextures;++i)
            if (!StudioFormat::TexturePath(mdl,length,header,i,text)) return false;
        for (int family=0;family<header.numskinfamilies;++family)
            for (int ref=0;ref<header.numskinref;++ref)
            {
                uint16_t material;
                if (!StudioFormat::SkinMaterial(mdl,length,header,family,ref,material)) return false;
            }
        for (int b=0;b<header.numbodyparts;++b)
        {
            StudioFormat::bodypart_t part;
            if (!StudioFormat::GeometryBodyPart(mdl,length,header,b,part)) return false;
            for (int m=0;m<part.modelCount;++m)
            {
                StudioFormat::model_t model;
                if (!StudioFormat::GeometryModel(mdl,length,header,b,m,model) || model.vertexOffset % 48) return false;
                const size_t first=static_cast<size_t>(model.vertexOffset/48), count=static_cast<size_t>(model.vertexCount);
                if (first > vertexLimit || count > vertexLimit-first) return false;
                for (int k=0;k<model.meshCount;++k)
                {
                    StudioFormat::mesh_t mesh;
                    if (!StudioFormat::GeometryMesh(mdl,length,header,b,m,k,mesh) || mesh.material >= header.numskinref ||
                        static_cast<size_t>(mesh.vertexOffset)>count || static_cast<size_t>(mesh.vertexCount)>count-static_cast<size_t>(mesh.vertexOffset)) return false;
                }
            }
        }
        out=header; return true;
    }

    inline bool Optimized(const unsigned char *vtx, size_t size, const unsigned char *mdl,
                          size_t mdlSize, const StudioFormat::Header &header)
    {
        if (!vtx || size < sizeof(Vtx7::FileHeader) || Vtx7Converter::Read32(vtx,0) != 7 ||
            Vtx7Converter::Read32(vtx,offsetof(Vtx7::FileHeader,checksum)) != static_cast<uint32_t>(header.checksum) ||
            !Vtx7Converter::ValidateNative(vtx,size)) return false;
        const uint32_t expectedLods=Vtx7Converter::Read32(vtx,offsetof(Vtx7::FileHeader,numLODs));
        size_t bodies; uint32_t bodyCount;
        if (!Vtx7Converter::Child(vtx,size,0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),bodies,bodyCount) ||
            bodyCount != static_cast<uint32_t>(header.numbodyparts)) return false;
        for (uint32_t b=0;b<bodyCount;++b)
        {
            StudioFormat::bodypart_t part;
            if (!StudioFormat::GeometryBodyPart(mdl,mdlSize,header,static_cast<int>(b),part)) return false;
            size_t models; uint32_t modelCount;
            if (!Vtx7Converter::Child(vtx,size,bodies+size_t(b)*sizeof(Vtx7::BodyPart),0,4,sizeof(Vtx7::Model),models,modelCount) || modelCount!=static_cast<uint32_t>(part.modelCount)) return false;
            for (uint32_t m=0;m<modelCount;++m)
            {
                StudioFormat::model_t model;
                if (!StudioFormat::GeometryModel(mdl,mdlSize,header,static_cast<int>(b),static_cast<int>(m),model)) return false;
                size_t lods; uint32_t lodCount;
                // SE2007 uses the file-wide LOD count for every submodel.
                if (!Vtx7Converter::Child(vtx,size,models+size_t(m)*sizeof(Vtx7::Model),0,4,sizeof(Vtx7::ModelLod),lods,lodCount) ||
                    lodCount!=expectedLods) return false;
                for (uint32_t l=0;l<lodCount;++l)
                {
                    size_t meshes; uint32_t meshCount;
                    if (!Vtx7Converter::Child(vtx,size,lods+size_t(l)*sizeof(Vtx7::ModelLod),0,4,sizeof(Vtx7::Mesh),meshes,meshCount) || meshCount!=static_cast<uint32_t>(model.meshCount)) return false;
                    for (uint32_t k=0;k<meshCount;++k)
                    {
                        StudioFormat::mesh_t mesh;
                        if (!StudioFormat::GeometryMesh(mdl,mdlSize,header,static_cast<int>(b),static_cast<int>(m),static_cast<int>(k),mesh)) return false;
                        if (l>=8 || mesh.lodVertexCount[l]<0 || mesh.lodVertexCount[l]>mesh.vertexCount) return false;
                        size_t groups; uint32_t groupCount;
                        if (!Vtx7Converter::Child(vtx,size,meshes+size_t(k)*sizeof(Vtx7::Mesh),0,4,sizeof(Vtx7::StripGroup),groups,groupCount)) return false;
                        for (uint32_t g=0;g<groupCount;++g)
                        {
                            size_t vertices; uint32_t count;
                            if (!Vtx7Converter::Child(vtx,size,groups+size_t(g)*sizeof(Vtx7::StripGroup),0,4,sizeof(Vtx7::Vertex),vertices,count)) return false;
                            for (uint32_t i=0;i<count;++i)
                            {
                                Vtx7::Vertex vertex;
                                std::memcpy(&vertex,vtx+vertices+size_t(i)*sizeof(vertex),sizeof(vertex));
                                if (vertex.origMeshVertID>=static_cast<uint32_t>(mesh.lodVertexCount[l])) return false;
                            }
                        }
                    }
                }
            }
        }
        return true;
    }
}
#endif
