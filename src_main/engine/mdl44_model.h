// Owned, validated release-model data. Views returned from this object remain
// valid only until it is reloaded, assigned or destroyed.
#ifndef ENGINE_MDL44_MODEL_H
#define ENGINE_MDL44_MODEL_H

#include "vtx7_converter.h"
#include "mdl44_native_validate.h"
#include "vvd4_native.h"
#include "studio_model_buffer.h"
#include <memory>
#include <string>
#include <cmath>
#include "vtx7_format.h"
#include "../public/studio_vertex_view.h"
#include "../public/studio_material_view.h"
#include "../public/studio_mesh_source.h"
#include "../public/studio_native_mesh_view.h"

namespace Mdl44
{
    struct OptimizedVertex
    {
        unsigned char weightIndex[3], boneCount;
        uint16_t meshVertex;
        int8_t boneId[3];
    };

    struct MaterialReplacement { uint16_t material; std::string name; };

    class GroupView
    {
    public:
        GroupView() : m_data(NULL), m_dataSize(0), m_vertexStart(0), m_vertexCount(0), m_indexStart(0), m_indexCount(0), m_stripStart(0), m_stripCount(0), m_flags(0) {}
        size_t VertexCount() const { return m_vertexCount; }
        size_t IndexCount() const { return m_indexCount; }
        size_t StripCount() const { return m_stripCount; }
        unsigned char Flags() const { return m_flags; }
        bool NativeView(const StudioVertexView::Mesh &mesh, StudioNativeMeshView &out) const
        {
            if (!m_data) return false;
            StudioNativeMeshView view;
            view.mesh=mesh; view.vtx=m_data; view.vtxSize=m_dataSize;
            view.vertexStart=m_vertexStart; view.vertexCount=m_vertexCount;
            view.indexStart=m_indexStart; view.indexCount=m_indexCount;
            view.stripStart=m_stripStart; view.stripCount=m_stripCount;
            out=view; return true;
        }
        bool Vertex( size_t i, OptimizedVertex &out ) const
        {
            if ( !m_data || i >= m_vertexCount ) return false;
            Vtx7::Vertex vertex;
            std::memcpy( &vertex, m_data + m_vertexStart + i * sizeof(vertex), sizeof(vertex) );
            std::memcpy( out.weightIndex, vertex.boneWeightIndex, sizeof(out.weightIndex) );
            out.boneCount = vertex.numBones;
            out.meshVertex = vertex.origMeshVertID;
            std::memcpy( out.boneId, vertex.boneID, sizeof(out.boneId) );
            return true;
        }
        bool Index( size_t i, uint16_t &out ) const
        {
            if ( !m_data || i >= m_indexCount ) return false;
            std::memcpy( &out, m_data + m_indexStart + i * 2, 2 ); return true;
        }
        bool GetStrip( size_t i, StudioMeshStrip &out ) const
        {
            if ( !m_data || i >= m_stripCount ) return false;
            Vtx7::Strip strip;
            std::memcpy( &strip, m_data + m_stripStart + i * sizeof(strip), sizeof(strip) );
            out.indexCount = strip.numIndices;
            out.indexOffset = strip.indexOffset;
            out.vertexCount = strip.numVerts;
            out.vertexOffset = strip.vertOffset;
            out.boneCount = strip.numBones;
            out.flags = strip.flags;
            out.boneStateCount = strip.numBoneStateChanges;
            return true;
        }
        bool BoneState( size_t strip, size_t i, int32_t &hardwareId, int32_t &boneId ) const
        {
            StudioMeshStrip info;
            if ( !GetStrip( strip, info ) || i >= info.boneStateCount ) return false;
            const size_t at = m_stripStart + strip * sizeof(Vtx7::Strip);
            Vtx7::Strip stripData;
            std::memcpy( &stripData, m_data + at, sizeof(stripData) );
            const size_t change = at + static_cast<uint32_t>(stripData.boneStateChangeOffset) + i * sizeof(Vtx7::BoneStateChange);
            Vtx7::BoneStateChange state;
            std::memcpy( &state, m_data + change, sizeof(state) );
            hardwareId = state.hardwareID;
            boneId = state.newBoneID;
            return true;
        }
    private:
        friend class StudioModel;
        const unsigned char *m_data;
        size_t m_dataSize;
        size_t m_vertexStart, m_vertexCount, m_indexStart, m_indexCount, m_stripStart, m_stripCount;
        unsigned char m_flags;
    };

    // Both the mesh vertices and VTX group remain owned by StudioModel.
    // StudioRender borrows this adapter only while creating a GPU mesh.
    class MeshSource : public IStudioMeshSource
    {
    public:
        MeshSource(const StudioVertexView::Mesh &mesh, const GroupView &group) : m_mesh(mesh), m_group(group) {}
        virtual unsigned int VertexCount() const { return static_cast<unsigned int>(m_group.VertexCount()); }
        virtual unsigned int IndexCount() const { return static_cast<unsigned int>(m_group.IndexCount()); }
        virtual bool Vertex(unsigned int i, StudioMeshVertex &out) const
        {
            OptimizedVertex optimized;
            if (!m_group.Vertex(i,optimized) || optimized.boneCount>3 || !m_mesh.Read(optimized.meshVertex,out.vertex)) return false;
            for (unsigned int j=0;j<optimized.boneCount;++j)
                if (optimized.weightIndex[j]>=out.vertex.boneCount) return false;
            const float *tangent=m_mesh.Tangent(optimized.meshVertex);
            if (!tangent) return false;
            std::memcpy(out.tangent,tangent,sizeof(out.tangent));
            std::memcpy(out.weightIndex,optimized.weightIndex,sizeof(out.weightIndex));
            std::memcpy(out.boneId,optimized.boneId,sizeof(out.boneId));
            out.boneCount=optimized.boneCount;
            out.meshVertex=optimized.meshVertex;
            return true;
        }
        virtual bool Index(unsigned int i, uint16_t &out) const { return m_group.Index(i,out); }
        virtual unsigned int StripCount() const { return static_cast<unsigned int>(m_group.StripCount()); }
        virtual bool Strip(unsigned int i, StudioMeshStrip &out) const { return m_group.GetStrip(i,out); }
        virtual bool BoneState(unsigned int strip, unsigned int i, int32_t &hardware, int32_t &bone) const
        { return m_group.BoneState(strip,i,hardware,bone); }
    private:
        StudioVertexView::Mesh m_mesh;
        GroupView m_group;
    };

    class StudioModel
    {
    public:
        void Clear()
        {
            m_studio.reset();
            m_vertices.vertices.clear(); m_vertices.tangents.clear();
            m_vtx.clear(); m_replacements.clear();
        }
        bool Load( const unsigned char *mdl, size_t mdlSize,
                   const unsigned char *vvd, size_t vvdSize,
                   const unsigned char *vtx, size_t vtxSize, bool staticOnly = true,
                   std::shared_ptr<const StudioModelBuffer> sharedStudio = std::shared_ptr<const StudioModelBuffer>() )
        {
            if ( !vtx || vtxSize < sizeof(Vtx7::FileHeader) ) return false;
            Studio44::studiohdr_t header;
            if ( !Studio44::ReadHeader( mdl, mdlSize, sizeof(header), header ) ) return false;
            Vvd4Native::Vertices vertices;
            std::vector< std::vector<MaterialReplacement> > replacements;
            if ( !Vvd4Native::Load( vvd, vvdSize, static_cast<uint32_t>(header.checksum), 0, vertices ) ||
                 Vtx7Converter::Read32(vtx,offsetof(Vtx7::FileHeader,numLODs)) > Vvd4Native::Read32(vvd,12) ||
                 !Mdl44NativeValidate::Header( mdl, mdlSize, static_cast<uint32_t>( vertices.vertices.size() ), staticOnly, header ) ||
                 !Mdl44NativeValidate::Optimized( vtx, vtxSize, mdl, mdlSize, header ) ||
                 !ReadReplacements( vtx, vtxSize, static_cast<size_t>(header.numtextures), replacements ) ) return false;
            std::vector<unsigned char> optimized( vtx, vtx + vtxSize );
            if ( sharedStudio )
            {
                // The validated input must refer to the exact shared allocation.
                if ( sharedStudio->Data() != mdl || sharedStudio->Size() != mdlSize || !sharedStudio->Header() ) return false;
            }
            else
            {
                std::shared_ptr<StudioModelBuffer> owned( new StudioModelBuffer );
                if ( !owned->Assign( mdl, mdlSize ) ) return false;
                sharedStudio = owned;
            }
            m_studio = sharedStudio;
            m_vertices.vertices.swap( vertices.vertices );
            m_vertices.tangents.swap( vertices.tangents );
            m_vtx.swap( optimized );
            m_replacements.swap( replacements );
            return true;
        }

        // The returned header belongs to this model and expires on Clear or Load.
        const Studio44::studiohdr_t *Header() const { return m_studio ? m_studio->Header() : NULL; }
        bool BodyPart( int index, Studio44::bodypart_t &out ) const
        {
            return Header() && Studio44::GeometryBodyPart( m_studio->Data(), m_studio->Size(), *Header(), index, out );
        }
        bool SubModel( int body, int index, Studio44::model_t &out ) const
        {
            return Header() && Studio44::GeometryModel( m_studio->Data(), m_studio->Size(), *Header(), body, index, out );
        }
        size_t LodCount() const { return m_replacements.size(); }
        // SE2007 obtains the switch points from bodypart 0, model 0.
        bool LodSwitchPoint( size_t lod, float &out ) const
        {
            if (m_vtx.size()<sizeof(Vtx7::FileHeader) || lod>=LodCount()) return false;
            const unsigned char *p=m_vtx.data(); const size_t size=m_vtx.size();
            size_t start; uint32_t count;
            if (!Vtx7Converter::Child(p,size,0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || !count) return false;
            if (!Vtx7Converter::Child(p,size,start,offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || !count) return false;
            if (!Vtx7Converter::Child(p,size,start,offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
            float value; std::memcpy(&value,p+start+lod*sizeof(Vtx7::ModelLod)+offsetof(Vtx7::ModelLod,switchPoint),sizeof(value));
            if (!std::isfinite(value)) return false;
            out=value; return true;
        }
        bool ReplacementCount( size_t lod, size_t &count ) const
        {
            if (lod>=m_replacements.size()) return false;
            count=m_replacements[lod].size(); return true;
        }
        bool Replacement( size_t lod, size_t entry, uint16_t &material, const char *&name ) const
        {
            if (lod>=m_replacements.size() || entry>=m_replacements[lod].size()) return false;
            const MaterialReplacement &item=m_replacements[lod][entry];
            material=item.material; name=item.name.c_str(); return true;
        }
        StudioMaterialView Materials() const
        {
            const Studio44::studiohdr_t *header = Header();
            return StudioMaterialView( this, header ? header->numtextures : 0,
                header ? header->numcdtextures : 0, LookupMaterialName, LookupMaterialPath );
        }
        const char *MaterialName( size_t lod, size_t material ) const
        {
            const Studio44::studiohdr_t *header = Header();
            if ( !header || lod >= m_replacements.size() || material >= static_cast<size_t>(header->numtextures) ) return NULL;
            for ( size_t i = 0; i < m_replacements[lod].size(); ++i )
                if ( m_replacements[lod][i].material == material ) return m_replacements[lod][i].name.c_str();
            return LookupMaterialName( this, material );
        }
        bool Mesh( size_t body, size_t model, size_t mesh, StudioVertexView::Mesh &out ) const
        {
            const Studio44::studiohdr_t *header = Header();
            if ( !header || body > INT_MAX || model > INT_MAX || mesh > INT_MAX ) return false;
            Studio44::model_t sourceModel;
            Studio44::mesh_t sourceMesh;
            if ( !Studio44::GeometryModel( m_studio->Data(), m_studio->Size(), *header, static_cast<int>(body), static_cast<int>(model), sourceModel ) ||
                 !Studio44::GeometryMesh( m_studio->Data(), m_studio->Size(), *header, static_cast<int>(body), static_cast<int>(model), static_cast<int>(mesh), sourceMesh ) ||
                 sourceModel.vertexOffset < 0 || sourceModel.vertexOffset % 48 || sourceMesh.vertexOffset < 0 || sourceMesh.vertexCount < 0 ) return false;
            const size_t start = static_cast<size_t>(sourceModel.vertexOffset / 48) + static_cast<size_t>(sourceMesh.vertexOffset);
            const size_t count = static_cast<size_t>(sourceMesh.vertexCount);
            if ( start > m_vertices.vertices.size() || count > m_vertices.vertices.size() - start ) return false;
            const void *vertices = count ? &m_vertices.vertices[start] : NULL;
            const float *tangents = count && !m_vertices.tangents.empty() ? m_vertices.tangents[start].data : NULL;
            out = StudioVertexView::Mesh( StudioVertexView::Mesh::Vvd4, vertices, tangents, count );
            return true;
        }
        bool MeshMaterial( size_t body, size_t model, size_t mesh, size_t skin, uint16_t &out ) const
        {
            const Studio44::studiohdr_t *header = Header();
            if ( !header || body > INT_MAX || model > INT_MAX || mesh > INT_MAX || skin > INT_MAX ) return false;
            Studio44::mesh_t sourceMesh;
            return Studio44::GeometryMesh( m_studio->Data(), m_studio->Size(), *header, static_cast<int>(body),
                static_cast<int>(model), static_cast<int>(mesh), sourceMesh ) &&
                Studio44::SkinMaterial( m_studio->Data(), m_studio->Size(), *header, static_cast<int>(skin), sourceMesh.material, out );
        }

        // SE2007 stores flex presence on the mesh itself. Animation data is
        // parsed separately; the geometry uploader only needs this flag.
        bool MeshHasFlex( size_t body, size_t model, size_t mesh, bool &out ) const
        {
            const Studio44::studiohdr_t *header=Header();
            Studio44::mesh_t sourceMesh;
            if (!header || body>INT_MAX || model>INT_MAX || mesh>INT_MAX ||
                !Studio44::GeometryMesh(m_studio->Data(),m_studio->Size(),*header,
                    static_cast<int>(body),static_cast<int>(model),static_cast<int>(mesh),sourceMesh) ||
                sourceMesh.flexCount<0) return false;
            out=sourceMesh.flexCount!=0;
            return true;
        }

        bool GroupCount( size_t body, size_t model, size_t lod, size_t mesh, size_t &out ) const
        {
            size_t start; uint32_t count;
            if (!FindGroupList(body,model,lod,mesh,start,count)) return false;
            out=count; return true;
        }

        bool Group( size_t body, size_t model, size_t lod, size_t mesh, size_t group, GroupView &out ) const
        {
            size_t start; uint32_t count;
            if ( !FindGroupList(body,model,lod,mesh,start,count) || group>=count ) return false;
            const unsigned char *p = m_vtx.data(); const size_t size = m_vtx.size();
            const size_t header = start + group * sizeof(Vtx7::StripGroup);
            GroupView result; size_t vertices, indices, strips; uint32_t nVertices, nIndices, nStrips;
            if ( !Vtx7Converter::Child( p, size, header, offsetof(Vtx7::StripGroup, numVerts), offsetof(Vtx7::StripGroup, vertOffset), sizeof(Vtx7::Vertex), vertices, nVertices ) ||
                 !Vtx7Converter::Child( p, size, header, offsetof(Vtx7::StripGroup, numIndices), offsetof(Vtx7::StripGroup, indexOffset), sizeof(uint16_t), indices, nIndices ) ||
                 !Vtx7Converter::Child( p, size, header, offsetof(Vtx7::StripGroup, numStrips), offsetof(Vtx7::StripGroup, stripOffset), sizeof(Vtx7::Strip), strips, nStrips ) ) return false;
            Vtx7::StripGroup stripGroup;
            std::memcpy( &stripGroup, p + header, sizeof(stripGroup) );
            result.m_data = p; result.m_dataSize = size; result.m_vertexStart = vertices; result.m_vertexCount = nVertices;
            result.m_indexStart = indices; result.m_indexCount = nIndices;
            result.m_stripStart = strips; result.m_stripCount = nStrips; result.m_flags = stripGroup.flags;
            out = result; return true;
        }
    private:
        bool FindGroupList(size_t body, size_t model, size_t lod, size_t mesh, size_t &start, uint32_t &count) const
        {
            if (m_vtx.size()<sizeof(Vtx7::FileHeader)) return false;
            const unsigned char *p=m_vtx.data(); const size_t size=m_vtx.size();
            if (!Vtx7Converter::Child(p,size,0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),start,count) || body>=count) return false;
            if (!Vtx7Converter::Child(p,size,start+body*sizeof(Vtx7::BodyPart),offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),start,count) || model>=count) return false;
            if (!Vtx7Converter::Child(p,size,start+model*sizeof(Vtx7::Model),offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),start,count) || lod>=count) return false;
            if (!Vtx7Converter::Child(p,size,start+lod*sizeof(Vtx7::ModelLod),offsetof(Vtx7::ModelLod,numMeshes),offsetof(Vtx7::ModelLod,meshOffset),sizeof(Vtx7::Mesh),start,count) || mesh>=count) return false;
            return Vtx7Converter::Child(p,size,start+mesh*sizeof(Vtx7::Mesh),offsetof(Vtx7::Mesh,numStripGroups),offsetof(Vtx7::Mesh,stripGroupOffset),sizeof(Vtx7::StripGroup),start,count);
        }

        static bool RelativeSigned( size_t base, int32_t relative, size_t size, size_t &out )
        {
            const int64_t value = static_cast<int64_t>( base ) + relative;
            if ( value < 0 || static_cast<uint64_t>( value ) > size ) return false;
            out = static_cast<size_t>( value ); return true;
        }
        // VTX material names are relative to their replacement records.
        static bool ReadReplacementName( const unsigned char *data, size_t size, size_t offset, std::string &out )
        {
            if ( !data || offset >= size ) return false;
            const unsigned char *end=static_cast<const unsigned char *>(std::memchr(data+offset,0,size-offset));
            if ( !end ) return false;
            out.assign(reinterpret_cast<const char *>(data+offset),end-(data+offset));
            return true;
        }
        static bool ReadReplacements( const unsigned char *p, size_t size, size_t materialCount,
                                      std::vector< std::vector<MaterialReplacement> > &out )
        {
            if ( !p || size < 36 ) return false;
            const uint32_t lodCount = Vtx7Converter::Read32( p, 20 ), start = Vtx7Converter::Read32( p, 24 );
            if ( !lodCount || lodCount > 8 || !Vtx7Converter::Span( start, lodCount, 8, size ) ) return false;
            std::vector< std::vector<MaterialReplacement> > result( lodCount );
            for ( uint32_t lod = 0; lod < lodCount; ++lod )
            {
                const size_t list = start + static_cast<size_t>( lod ) * 8;
                const uint32_t count = Vtx7Converter::Read32( p, list );
                if ( !count ) continue;
                int32_t relative; std::memcpy( &relative, p + list + 4, 4 );
                size_t entries;
                if ( !RelativeSigned( list, relative, size, entries ) || !Vtx7Converter::Span( entries, count, 6, size ) ) return false;
                for ( uint32_t i = 0; i < count; ++i )
                {
                    const size_t entry = entries + static_cast<size_t>( i ) * 6;
                    int16_t id; std::memcpy( &id, p + entry, 2 );
                    std::memcpy( &relative, p + entry + 2, 4 );
                    size_t name; MaterialReplacement item;
                    if ( id < 0 || static_cast<size_t>( id ) >= materialCount ||
                         !RelativeSigned( entry, relative, size, name ) ||
                         !ReadReplacementName( p, size, name, item.name ) ) return false;
                    item.material = static_cast<uint16_t>( id );
                    result[lod].push_back( item );
                }
            }
            out.swap( result ); return true;
        }
        static const char *LookupMaterialName( const void *p, size_t i )
        {
            const StudioModel &model = *static_cast<const StudioModel *>( p );
            const char *name = NULL;
            return i <= INT_MAX && model.Header() && Studio44::TextureName( model.m_studio->Data(), model.m_studio->Size(), *model.Header(), static_cast<int>(i), name ) ? name : NULL;
        }
        static const char *LookupMaterialPath( const void *p, size_t i )
        {
            const StudioModel &model = *static_cast<const StudioModel *>( p );
            const char *path = NULL;
            return i <= INT_MAX && model.Header() && Studio44::TexturePath( model.m_studio->Data(), model.m_studio->Size(), *model.Header(), static_cast<int>(i), path ) ? path : NULL;
        }
        std::shared_ptr<const StudioModelBuffer> m_studio;
        Vvd4Native::Vertices m_vertices;
        std::vector<unsigned char> m_vtx;
        std::vector< std::vector<MaterialReplacement> > m_replacements;
    };
    typedef StudioModel StaticModel;
}
#endif
