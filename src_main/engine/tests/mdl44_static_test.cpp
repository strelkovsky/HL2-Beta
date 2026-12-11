// Standalone: mdl44_static_test <model.mdl> <model.vvd> <model.dx80.vtx>
#include "../mdl44_static.h"
#include "../vvd4_converter.h"
#include "../mdl44_model.h"
#include "../../studiorender/studio_native_mesh_source.h"
#include "../studio_model_buffer.h"
#include "../../public/studio_material_view.h"
#include "../../public/studio_material_replacement.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

static const char *MaterialName( const void *context, size_t i )
{
    return static_cast<const Mdl44Static::Description *>( context )->materials[i].c_str();
}
static const char *MaterialPath( const void *context, size_t i )
{
    return static_cast<const Mdl44Static::Description *>( context )->materialPaths[i].c_str();
}

static std::vector<unsigned char> Read( const char *name )
{
    std::ifstream in( name, std::ios::binary );
    return std::vector<unsigned char>( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
}
int main( int argc, char **argv )
{
    if ( argc != 4 ) return 2;
    std::vector<unsigned char> mdl = Read( argv[1] ), vvd = Read( argv[2] ), vtx = Read( argv[3] );
    if ( mdl.size() < 240 || vvd.size() < 64 ) return 3;
    const uint32_t checksum = Mdl44Static::Read32( mdl.data(), 8 );
    Vvd4Converter::Vertices vertices;
    if ( !Vvd4Converter::Convert( vvd.data(), vvd.size(), checksum, 0, vertices ) ) return 4;
    Mdl44Static::Description description;
    if ( !Mdl44Static::Parse( mdl.data(), mdl.size(), static_cast<uint32_t>( vertices.vertices.size() ), description ) ) return 5;
    // Exercise native delta-flex flags with real MDL/VVD/VTX geometry.
    {
        std::vector<unsigned char> deltaVtx=vtx;
        size_t body, submodel, lod, mesh, group; uint32_t count;
        assert(Vtx7Converter::Child(deltaVtx.data(),deltaVtx.size(),0,28,32,8,body,count) && count);
        assert(Vtx7Converter::Child(deltaVtx.data(),deltaVtx.size(),body,0,4,8,submodel,count) && count);
        assert(Vtx7Converter::Child(deltaVtx.data(),deltaVtx.size(),submodel,0,4,12,lod,count) && count);
        assert(Vtx7Converter::Child(deltaVtx.data(),deltaVtx.size(),lod,0,4,9,mesh,count) && count);
        assert(Vtx7Converter::Child(deltaVtx.data(),deltaVtx.size(),mesh,0,4,25,group,count) && count);
        deltaVtx[group + offsetof(Vtx7::StripGroup,flags)] |= Vtx7::STRIPGROUP_IS_DELTA_FLEXED;
        Mdl44::StudioModel native;
        assert(native.Load(mdl.data(),mdl.size(),vvd.data(),vvd.size(),deltaVtx.data(),deltaVtx.size(),false));
        Mdl44::GroupView view;
        assert(native.Group(0,0,0,0,0,view) && (view.Flags() & Vtx7::STRIPGROUP_IS_DELTA_FLEXED));
        std::vector<unsigned char> converted;
        assert(!Vtx7Converter::Convert(deltaVtx.data(),deltaVtx.size(),converted));
    }
    StudioFormat::Header header;
    assert( StudioFormat::ReadHeader(mdl.data(),mdl.size(),sizeof(header),header) );
    for (int i=0;i<header.numtextures;++i)
    {
        const char *name;
        assert(StudioFormat::TextureName(mdl.data(),mdl.size(),header,i,name));
        assert(description.materials[static_cast<size_t>(i)]==name);
    }
    for (int i=0;i<header.numcdtextures;++i)
    {
        const char *path;
        assert(StudioFormat::TexturePath(mdl.data(),mdl.size(),header,i,path));
        assert(description.materialPaths[static_cast<size_t>(i)]==path);
    }
    for (int family=0;family<header.numskinfamilies;++family)
        for (int ref=0;ref<header.numskinref;++ref)
        {
            uint16_t material;
            assert(StudioFormat::SkinMaterial(mdl.data(),mdl.size(),header,family,ref,material));
            assert(material==description.skins[static_cast<size_t>(family)*header.numskinref+ref]);
        }
    const char *invalidName; uint16_t invalidSkin;
    assert(!StudioFormat::TextureName(mdl.data(),mdl.size(),header,header.numtextures,invalidName));
    assert(!StudioFormat::TexturePath(mdl.data(),mdl.size(),header,header.numcdtextures,invalidName));
    assert(!StudioFormat::SkinMaterial(mdl.data(),mdl.size(),header,header.numskinfamilies,0,invalidSkin));
    if (header.numtextures>0)
    {
        std::vector<unsigned char> broken=mdl; const uint32_t invalidOffset=0xffffffffu;
        std::memcpy(broken.data()+header.textureindex,&invalidOffset,sizeof(invalidOffset));
        assert(!StudioFormat::TextureName(broken.data(),broken.size(),header,0,invalidName));
    }
    if (header.numskinref>0 && header.numskinfamilies>0 && header.numtextures<65535)
    {
        std::vector<unsigned char> broken=mdl; const uint16_t invalidValue=0xffff;
        std::memcpy(broken.data()+header.skinindex,&invalidValue,sizeof(invalidValue));
        assert(!StudioFormat::SkinMaterial(broken.data(),broken.size(),header,0,0,invalidSkin));
    }
    for (size_t i=0;i<description.bodyParts.size();++i)
    {
        const char *name; int count, base;
        assert(StudioFormat::BodyPart(mdl.data(),mdl.size(),header,static_cast<int>(i),name,count,base));
        assert(base==description.bodyParts[i].base && static_cast<size_t>(count)==description.bodyParts[i].models.size());
        StudioFormat::bodypart_t part;
        assert(StudioFormat::GeometryBodyPart(mdl.data(),mdl.size(),header,static_cast<int>(i),part));
        for (int j=0;j<part.modelCount;++j)
        {
            StudioFormat::model_t sourceModel;
            assert(StudioFormat::GeometryModel(mdl.data(),mdl.size(),header,static_cast<int>(i),j,sourceModel));
            const Mdl44Static::Model &parsed=description.bodyParts[i].models[static_cast<size_t>(j)];
            assert(static_cast<size_t>(sourceModel.meshCount)==parsed.meshes.size());
            assert(static_cast<uint32_t>(sourceModel.vertexCount)==parsed.vertexCount &&
                   static_cast<uint32_t>(sourceModel.vertexOffset)/48==parsed.vertexOffset);
            for (int k=0;k<sourceModel.meshCount;++k)
            {
                StudioFormat::mesh_t sourceMesh;
                assert(StudioFormat::GeometryMesh(mdl.data(),mdl.size(),header,static_cast<int>(i),j,k,sourceMesh));
                const Mdl44Static::Mesh &mesh=parsed.meshes[static_cast<size_t>(k)];
                assert(static_cast<uint32_t>(sourceMesh.material)==mesh.material &&
                       static_cast<uint32_t>(sourceMesh.vertexCount)==mesh.vertexCount &&
                       static_cast<uint32_t>(sourceMesh.vertexOffset)==mesh.vertexOffset);
            }
            StudioFormat::mesh_t invalidMesh;
            assert(!StudioFormat::GeometryMesh(mdl.data(),mdl.size(),header,static_cast<int>(i),j,sourceModel.meshCount,invalidMesh));
        }
        StudioFormat::model_t invalidModel;
        assert(!StudioFormat::GeometryModel(mdl.data(),mdl.size(),header,static_cast<int>(i),part.modelCount,invalidModel));
        for (int body=0;body<16;++body)
            assert(StudioFormat::BodyGroupValue(body,count,base)==(body/base)%count);
    }
    int64_t actualVertices = -1, expectedVertices = 0;
    for (size_t i=0; i<description.bodyParts.size(); ++i)
        for (size_t j=0; j<description.bodyParts[i].models.size(); ++j)
            expectedVertices += description.bodyParts[i].models[j].vertexCount;
    assert(StudioFormat::VertexCount(mdl.data(),mdl.size(),header,actualVertices));
    assert(actualVertices==expectedVertices);
    if (!description.bodyParts.empty())
    {
        std::vector<unsigned char> bad=mdl;
        const int32_t zero=0;
        std::memcpy(bad.data()+header.bodypartindex+8,&zero,sizeof(zero));
        Mdl44Static::Description rejected;
        assert(!Mdl44Static::Parse(bad.data(),bad.size(),static_cast<uint32_t>(vertices.vertices.size()),rejected));
        bad=mdl;
        const int32_t negative=-1;
        std::memcpy(bad.data()+header.bodypartindex+offsetof(StudioFormat::bodypart_t,modelOffset),&negative,sizeof(negative));
        StudioFormat::bodypart_t invalidPart;
        assert(!StudioFormat::GeometryBodyPart(bad.data(),bad.size(),header,0,invalidPart));
        assert(!Mdl44Static::Parse(bad.data(),bad.size(),static_cast<uint32_t>(vertices.vertices.size()),rejected));
    }
    if ( !Mdl44Static::ValidateVtx( vtx.data(), vtx.size(), description ) ) return 6;
    StudioFormat::Header nativeHeader;
    assert( Mdl44NativeValidate::Header(mdl.data(),mdl.size(),static_cast<uint32_t>(vertices.vertices.size()),true,nativeHeader) );
    assert( Mdl44NativeValidate::Optimized(vtx.data(),vtx.size(),mdl.data(),mdl.size(),nativeHeader) );
    // Reject a VTX index which is inside the LOD 0 mesh but outside the
    // declared vertex prefix for this LOD.
    if (header.numbodyparts>0)
    {
        StudioFormat::bodypart_t part; StudioFormat::model_t submodel;
        if (StudioFormat::GeometryBodyPart(mdl.data(),mdl.size(),header,0,part) &&
            StudioFormat::GeometryModel(mdl.data(),mdl.size(),header,0,0,submodel) && submodel.meshCount>0)
        {
            StudioFormat::mesh_t mesh;
            assert(StudioFormat::GeometryMesh(mdl.data(),mdl.size(),header,0,0,0,mesh));
            if (mesh.vertexCount>0)
            {
                std::vector<unsigned char> bad=mdl;
                const size_t meshAt=static_cast<size_t>(header.bodypartindex)+part.modelOffset+submodel.meshOffset;
                const int32_t negative=-1;
                std::memcpy(bad.data()+meshAt+offsetof(StudioFormat::mesh_t,lodVertexCount),&negative,sizeof(negative));
                assert(!Mdl44NativeValidate::Optimized(vtx.data(),vtx.size(),bad.data(),bad.size(),nativeHeader));
                const int32_t zero=0;
                std::memcpy(bad.data()+meshAt+offsetof(StudioFormat::mesh_t,lodVertexCount),&zero,sizeof(zero));
                size_t bodies,models,lods,meshes,groups,verts; uint32_t nb,nm,nl,nk,ng,nv;
                if (Vtx7Converter::Child(vtx.data(),vtx.size(),0,28,32,sizeof(Vtx7::BodyPart),bodies,nb) && nb &&
                    Vtx7Converter::Child(vtx.data(),vtx.size(),bodies,0,4,sizeof(Vtx7::Model),models,nm) && nm &&
                    Vtx7Converter::Child(vtx.data(),vtx.size(),models,0,4,sizeof(Vtx7::ModelLod),lods,nl) && nl &&
                    Vtx7Converter::Child(vtx.data(),vtx.size(),lods,0,4,sizeof(Vtx7::Mesh),meshes,nk) && nk &&
                    Vtx7Converter::Child(vtx.data(),vtx.size(),meshes,0,4,sizeof(Vtx7::StripGroup),groups,ng) && ng &&
                    Vtx7Converter::Child(vtx.data(),vtx.size(),groups,0,4,sizeof(Vtx7::Vertex),verts,nv) && nv)
                    assert(!Mdl44NativeValidate::Optimized(vtx.data(),vtx.size(),bad.data(),bad.size(),nativeHeader));
            }
        }
    }
    assert( !Mdl44NativeValidate::Header(mdl.data(),mdl.size(),0,true,nativeHeader) );
    {
        std::vector<unsigned char> invalidMdl=mdl;
        const int32_t negative=-1;
        std::memcpy(invalidMdl.data()+offsetof(StudioFormat::Header,textureindex),&negative,sizeof(negative));
        assert( !Mdl44NativeValidate::Header(invalidMdl.data(),invalidMdl.size(),static_cast<uint32_t>(vertices.vertices.size()),true,nativeHeader) );
        invalidMdl=mdl;
        const int32_t excessive=0x7fffffff;
        std::memcpy(invalidMdl.data()+offsetof(StudioFormat::Header,numskinfamilies),&excessive,sizeof(excessive));
        assert( !Mdl44NativeValidate::Header(invalidMdl.data(),invalidMdl.size(),static_cast<uint32_t>(vertices.vertices.size()),true,nativeHeader) );
    }
    Mdl44::StaticModel model;
    if ( !model.Load( mdl.data(), mdl.size(), vvd.data(), vvd.size(), vtx.data(), vtx.size() ) ) return 7;
    size_t bodyStart,modelStart,lodStart; uint32_t vtxBodyCount,vtxModelCount,vtxLodCount;
    assert(Vtx7Converter::Child(vtx.data(),vtx.size(),0,28,32,sizeof(Vtx7::BodyPart),bodyStart,vtxBodyCount) && vtxBodyCount);
    assert(Vtx7Converter::Child(vtx.data(),vtx.size(),bodyStart,0,4,sizeof(Vtx7::Model),modelStart,vtxModelCount) && vtxModelCount);
    assert(Vtx7Converter::Child(vtx.data(),vtx.size(),modelStart,0,4,sizeof(Vtx7::ModelLod),lodStart,vtxLodCount));
    assert(model.LodCount()==vtxLodCount);
    for (size_t lod=0;lod<vtxLodCount;++lod)
    {
        float expected,actual;
        std::memcpy(&expected,vtx.data()+lodStart+lod*sizeof(Vtx7::ModelLod)+offsetof(Vtx7::ModelLod,switchPoint),sizeof(expected));
        assert(model.LodSwitchPoint(lod,actual) && actual==expected);
    }
    float untouched=123.0f;
    assert(!model.LodSwitchPoint(vtxLodCount,untouched) && untouched==123.0f);
    // Geometry built from the model loader's owned header must remain valid
    // after that buffer is released; the geometry cache owns its own data.
    Mdl44::StaticModel cachedGeometry;
    {
        StudioModelBuffer owned;
        assert(owned.Assign(mdl.data(),mdl.size()));
        assert(cachedGeometry.Load(owned.Data(),owned.Size(),vvd.data(),vvd.size(),vtx.data(),vtx.size()));
    }
    // Geometry and the model cache share the same allocation; the geometry
    // must keep it alive if the cache entry disappears first.
    {
        std::shared_ptr<StudioModelBuffer> owned( new StudioModelBuffer );
        assert( owned->Assign(mdl.data(), mdl.size()) );
        std::weak_ptr<StudioModelBuffer> lifetime = owned;
        Mdl44::StudioModel sharedGeometry;
        assert( sharedGeometry.Load(owned->Data(), owned->Size(), vvd.data(), vvd.size(), vtx.data(), vtx.size(), true, owned) );
        assert( sharedGeometry.Header() == owned->Header() );
        StudioModelData pinnedHeader = sharedGeometry.HeaderData();
        assert( pinnedHeader.header == sharedGeometry.Header() && pinnedHeader.bytes == owned->Data() );
        assert( !sharedGeometry.Load(mdl.data(), mdl.size(), vvd.data(), vvd.size(), vtx.data(), vtx.size(), true, owned) );
        owned.reset();
        assert( !lifetime.expired() && sharedGeometry.Header() );
        if ( !description.materials.empty() )
            assert( std::strcmp(sharedGeometry.MaterialName(0,0), description.materials[0].c_str()) == 0 );
        sharedGeometry.Clear();
        assert( !lifetime.expired() && !sharedGeometry.Header() && pinnedHeader.header->checksum == checksum );
        pinnedHeader = StudioModelData();
        assert( lifetime.expired() );
    }
    assert(cachedGeometry.LodCount()==model.LodCount());
    assert(cachedGeometry.Header() && static_cast<size_t>(cachedGeometry.Header()->numbodyparts)==description.bodyParts.size());
    assert(cachedGeometry.Materials().MaterialCount()==description.materials.size());
    if (!description.materials.empty())
        assert(std::strcmp(cachedGeometry.MaterialName(0,0),model.MaterialName(0,0))==0);
    StudioMaterialView linkedMaterials = model.Materials();
    assert( model.Header() && static_cast<size_t>(model.Header()->numbodyparts) == description.bodyParts.size() );
    for ( size_t b = 0; b < description.bodyParts.size(); ++b )
    {
        StudioFormat::bodypart_t part;
        assert( model.BodyPart(static_cast<int>(b), part) );
        assert( part.base == description.bodyParts[b].base && static_cast<size_t>(part.modelCount) == description.bodyParts[b].models.size() );
        for ( int m = 0; m < part.modelCount; ++m )
        {
            StudioFormat::model_t submodel;
            assert( model.SubModel(static_cast<int>(b), m, submodel) );
            assert( static_cast<size_t>(submodel.meshCount) == description.bodyParts[b].models[m].meshes.size() );
        }
        StudioFormat::model_t invalid;
        assert( !model.SubModel(static_cast<int>(b), part.modelCount, invalid) );
    }
    StudioFormat::bodypart_t invalidPart;
    assert( !model.BodyPart(model.Header()->numbodyparts, invalidPart) );
    assert( linkedMaterials.MaterialCount() == description.materials.size() );
    for ( size_t i = 0; i < linkedMaterials.MaterialCount(); ++i )
        assert( std::strcmp( linkedMaterials.MaterialName(i), description.materials[i].c_str() ) == 0 );
    for ( size_t i = 0; i < linkedMaterials.PathCount(); ++i )
        assert( std::strcmp( linkedMaterials.Path(i), description.materialPaths[i].c_str() ) == 0 );
    if ( !description.materials.empty() )
    {
        assert( std::strcmp( model.MaterialName( 0, 0 ), description.materials[0].c_str() ) == 0 );
        // Retail VTX often stores replacement tables before their LOD lists.
        std::vector<unsigned char> replacement = vtx;
        const size_t entry = replacement.size();
        const char name[] = "test_lod_material";
        const size_t list = entry + 6 + sizeof( name );
        const uint32_t lods = Vtx7Converter::Read32( vtx.data(), 20 );
        replacement.resize( list + lods * 8, 0 );
        const int32_t stringOffset = 6, entryOffset = static_cast<int32_t>( entry ) - static_cast<int32_t>( list );
        const uint32_t one = 1, listOffset = static_cast<uint32_t>( list );
        std::memcpy( replacement.data() + entry + 2, &stringOffset, 4 );
        std::memcpy( replacement.data() + entry + 6, name, sizeof( name ) );
        std::memcpy( replacement.data() + list, &one, 4 );
        std::memcpy( replacement.data() + list + 4, &entryOffset, 4 );
        std::memcpy( replacement.data() + 24, &listOffset, 4 );
        Mdl44::StaticModel alternate;
        assert( alternate.Load( mdl.data(), mdl.size(), vvd.data(), vvd.size(), replacement.data(), replacement.size() ) );
        size_t replacementCount=0; uint16_t replacementMaterial=999; const char *replacementName=NULL;
        assert(alternate.ReplacementCount(0,replacementCount) && replacementCount==1);
        assert(alternate.Replacement(0,0,replacementMaterial,replacementName));
        assert(replacementMaterial==0 && std::strcmp(replacementName,name)==0);
        const char *selected=NULL;
        assert(StudioMaterialReplacement::Select(alternate.Materials(),0,static_cast<unsigned int>(replacementCount),
            [&](unsigned int entry,unsigned int &material,const char *&value) {
                uint16_t index; if (!alternate.Replacement(0,entry,index,value)) return false;
                material=index; return true;
            },selected));
        assert(std::strcmp(selected,name)==0);
        assert(!alternate.Replacement(0,1,replacementMaterial,replacementName));
        assert(!alternate.ReplacementCount(lods,replacementCount));
        assert( std::strcmp( alternate.MaterialName( 0, 0 ), name ) == 0 );
        if ( lods > 1 ) assert( std::strcmp( alternate.MaterialName( 1, 0 ), description.materials[0].c_str() ) == 0 );
        // A replacement name must terminate within the VTX allocation.
        const int32_t unterminatedOffset = static_cast<int32_t>(replacement.size() - entry);
        replacement.push_back('X');
        std::memcpy(replacement.data() + entry + 2, &unterminatedOffset, 4);
        assert( !alternate.Load( mdl.data(), mdl.size(), vvd.data(), vvd.size(), replacement.data(), replacement.size() ) );
        replacement.pop_back();
        std::memcpy(replacement.data() + entry + 2, &stringOffset, 4);
        replacement[entry] = 0xff; replacement[entry + 1] = 0xff;
        assert( !alternate.Load( mdl.data(), mdl.size(), vvd.data(), vvd.size(), replacement.data(), replacement.size() ) );
    }
    for ( size_t b = 0; b < description.bodyParts.size(); ++b )
        for ( size_t m = 0; m < description.bodyParts[b].models.size(); ++m )
            for ( size_t k = 0; k < description.bodyParts[b].models[m].meshes.size(); ++k )
            {
                StudioVertexView::Mesh mesh( StudioVertexView::Mesh::Vvd4, nullptr, nullptr, 0 );
                assert( model.Mesh( b, m, k, mesh ) );
                for ( size_t skin = 0; skin < description.skinFamilies; ++skin )
                {
                    uint16_t material;
                    assert( model.MeshMaterial( b, m, k, skin, material ) );
                    assert( material < linkedMaterials.MaterialCount() );
                    const size_t reference = description.bodyParts[b].models[m].meshes[k].material;
                    assert( material == description.skins[skin * description.skinRefs + reference] );
                }
                for ( uint32_t lod = 0; lod < Mdl44Static::Read32( vtx.data(), 20 ); ++lod )
                    for ( size_t g = 0; ; ++g )
                    {
                        Mdl44::GroupView group;
                        if ( !model.Group( b, m, lod, k, g, group ) ) break;
                        StudioNativeMeshView nativeView; assert(group.NativeView(mesh,nativeView));
                        StudioNativeMeshSource source; assert(source.Set(nativeView));
                        assert(source.VertexCount()==group.VertexCount());
                        assert(source.IndexCount()==group.IndexCount());
                        assert(source.StripCount()==group.StripCount());
                        for ( size_t i = 0; i < group.VertexCount(); ++i )
                        {
                            Mdl44::OptimizedVertex optimized;
                            StudioVertexView::Vertex vertex;
                            assert( group.Vertex( i, optimized ) );
                            assert( mesh.Read( optimized.meshVertex, vertex ) );
                            StudioMeshVertex uploaded;
                            assert(source.Vertex(static_cast<unsigned int>(i),uploaded));
                            assert(uploaded.meshVertex==optimized.meshVertex && uploaded.boneCount==optimized.boneCount);
                            assert(std::memcmp(uploaded.vertex.position,vertex.position,sizeof(vertex.position))==0);
                            assert(std::memcmp(uploaded.weightIndex,optimized.weightIndex,sizeof(optimized.weightIndex))==0);
                        }
                        StudioMeshVertex invalidVertex;
                        assert(!source.Vertex(source.VertexCount(),invalidVertex));
                        for (unsigned int i=0;i<source.IndexCount();++i)
                        {
                            uint16_t expected,actual;
                            assert(group.Index(i,expected) && source.Index(i,actual) && expected==actual);
                        }
                        uint16_t invalidIndex; assert(!source.Index(source.IndexCount(),invalidIndex));
                        for (unsigned int i=0;i<source.StripCount();++i)
                        {
                            StudioMeshStrip expected,actual;
                            assert(group.GetStrip(i,expected) && source.Strip(i,actual));
                            assert(expected.indexCount==actual.indexCount && expected.indexOffset==actual.indexOffset &&
                                   expected.boneStateCount==actual.boneStateCount && expected.flags==actual.flags);
                            for (unsigned int j=0;j<actual.boneStateCount;++j)
                            {
                                int32_t expectedHw,expectedBone,hw,bone;
                                assert(group.BoneState(i,j,expectedHw,expectedBone));
                                assert(source.BoneState(i,j,hw,bone) && hw==expectedHw && bone==expectedBone);
                            }
                        }
                        for ( size_t i = 0; i < group.IndexCount(); ++i )
                        {
                            uint16_t index;
                            assert( group.Index( i, index ) && index < group.VertexCount() );
                        }
                        for ( size_t i = 0; i < group.StripCount(); ++i )
                        {
                            StudioMeshStrip strip;
                            assert( group.GetStrip( i, strip ) );
                            assert( strip.indexOffset <= group.IndexCount() && strip.indexCount <= group.IndexCount() - strip.indexOffset );
                            assert( strip.vertexOffset <= group.VertexCount() && strip.vertexCount <= group.VertexCount() - strip.vertexOffset );
                            for ( size_t j = 0; j < strip.boneStateCount; ++j )
                            {
                                int32_t hardware, bone;
                                assert( group.BoneState( i, j, hardware, bone ) );
                            }
                        }
                    }
            }
    StudioMaterialView materials( &description, description.materials.size(), description.materialPaths.size(), MaterialName, MaterialPath );
    for ( size_t i = 0; i < materials.MaterialCount(); ++i )
        assert( std::strcmp( materials.MaterialName( i ), description.materials[i].c_str() ) == 0 );
    for ( size_t i = 0; i < materials.PathCount(); ++i )
        assert( std::strcmp( materials.Path( i ), description.materialPaths[i].c_str() ) == 0 );
    assert( !materials.MaterialName( materials.MaterialCount() ) );
    assert( !materials.Path( materials.PathCount() ) );
    assert( description.checksum == checksum );
    std::printf( "%zu vertices, %zu body parts, %zu materials\n", vertices.vertices.size(), description.bodyParts.size(), description.materials.size() );
    // Failure must leave the previously parsed description intact.
    const std::vector<unsigned char> originalMdl = mdl;
    const size_t bodyCount = description.bodyParts.size();
    const uint32_t invalid = 0xffffffffu;
    std::memcpy( mdl.data() + 208, &invalid, 4 );
    assert( !Mdl44Static::Parse( mdl.data(), mdl.size(), static_cast<uint32_t>( vertices.vertices.size() ), description ) );
    assert( description.bodyParts.size() == bodyCount );
    assert( !Mdl44Static::Parse( mdl.data(), 100, 0, description ) );
    assert( !Vvd4Converter::Convert( vvd.data(), vvd.size(), checksum + 1, 0, vertices ) );
    assert( !Mdl44Static::ValidateVtx( vtx.data(), 20, description ) );
    size_t bodies, models, lods, meshes, groups, verts; uint32_t n;
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), 0, 28, 32, 8, bodies, n ) && n );
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), bodies, 0, 4, 8, models, n ) && n );
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), models, 0, 4, 12, lods, n ) && n );
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), lods, 0, 4, 9, meshes, n ) && n );
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), meshes, 0, 4, 25, groups, n ) && n );
    assert( Vtx7Converter::Child( vtx.data(), vtx.size(), groups, 0, 4, 9, verts, n ) && n );
    // A submodel must have the file-wide LOD count. Otherwise the source
    // silently treats absent LODs as empty groups and part of the model vanishes.
    std::vector<unsigned char> badLods=vtx;
    const uint32_t fileLods=Vtx7Converter::Read32(vtx.data(),offsetof(Vtx7::FileHeader,numLODs));
    const uint32_t fewer=fileLods-1;
    std::memcpy(badLods.data()+models+offsetof(Vtx7::Model,numLODs),&fewer,sizeof(fewer));
    assert(Vtx7Converter::ValidateNative(badLods.data(),badLods.size()));
    assert(!Mdl44NativeValidate::Optimized(badLods.data(),badLods.size(),originalMdl.data(),originalMdl.size(),nativeHeader));
    assert(!model.Load(originalMdl.data(),originalMdl.size(),vvd.data(),vvd.size(),badLods.data(),badLods.size()));
    assert(model.Header() && model.Materials().MaterialCount()==description.materials.size());
    // VTX may expose fewer LODs than VVD, but it must not reference more.
    if(fileLods>1)
    {
        std::vector<unsigned char> fewerVvd=vvd; const uint32_t oneLod=1;
        std::memcpy(fewerVvd.data()+12,&oneLod,sizeof(oneLod));
        Vvd4Native::Vertices validRoot;
        if(Vvd4Native::Load(fewerVvd.data(),fewerVvd.size(),checksum,0,validRoot))
        {
            assert(!model.Load(originalMdl.data(),originalMdl.size(),fewerVvd.data(),fewerVvd.size(),vtx.data(),vtx.size()));
            assert(model.Header() && model.Materials().MaterialCount()==description.materials.size());
        }
    }
    // A valid VTX can still reference a vertex outside the corresponding MDL mesh.
    const unsigned char original0 = vtx[verts + 4], original1 = vtx[verts + 5];
    vtx[verts + 4] = vtx[verts + 5] = 0xff;
    assert( !Mdl44Static::ValidateVtx( vtx.data(), vtx.size(), description ) );
    assert( !Mdl44NativeValidate::Optimized(vtx.data(),vtx.size(),originalMdl.data(),originalMdl.size(),nativeHeader) );
    vtx[verts + 4] = original0; vtx[verts + 5] = original1;
    vtx[16] ^= 1;
    assert( !Mdl44Static::ValidateVtx( vtx.data(), vtx.size(), description ) );
    assert( !Mdl44NativeValidate::Optimized(vtx.data(),vtx.size(),originalMdl.data(),originalMdl.size(),nativeHeader) );
    assert( !model.Load( mdl.data(), mdl.size(), vvd.data(), vvd.size(), vtx.data(), vtx.size() ) );
    assert( model.Materials().MaterialCount() == description.materials.size() );
    model.Clear();
    assert( model.Materials().MaterialCount() == 0 );
    assert( !model.MaterialName(0,0) );
    uint16_t ignored;
    assert( !model.MeshMaterial(0,0,0,0,ignored) );
}
