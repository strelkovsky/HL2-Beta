// Exercise the common StudioRender source with a real matching MDL/VVD/VTX.
#include "../studio_model_mesh_source.h"
#include "../mdl44_flex.h"
#include "../../studiorender/studio_native_mesh_source.h"
#include "../../studiorender/studio_geometry_data_source.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

static std::vector<unsigned char> Read(const char *path)
{
    std::ifstream file(path,std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
}
int main(int argc,char **argv)
{
    if(argc!=4) return 2;
    const std::vector<unsigned char> mdl=Read(argv[1]),vvd=Read(argv[2]),vtx=Read(argv[3]);
    Mdl44::StudioModel model;
    if(!model.Load(mdl.data(),mdl.size(),vvd.data(),vvd.size(),vtx.data(),vtx.size(),false)) return 3;
    Mdl44Flex::Data flex; const bool hasFlex=Mdl44Flex::Parse(mdl.data(),mdl.size(),flex);
    StudioModelMeshSource source(model,hasFlex);
    StudioGeometryDataView data; assert(model.GeometryData(hasFlex,data));
    StudioGeometryDataSource direct(data);
    unsigned int bodies=0,skins=0,lods=0;
    assert(source.Counts(bodies,skins,lods) && bodies && skins && lods);
    unsigned int directBodies=0,directSkins=0,directLods=0;
    assert(direct.Counts(directBodies,directSkins,directLods) && bodies==directBodies && skins==directSkins && lods==directLods);
    const StudioMaterialView oldMaterials=source.Materials(), newMaterials=direct.Materials();
    assert(oldMaterials.MaterialCount()==newMaterials.MaterialCount() && oldMaterials.PathCount()==newMaterials.PathCount());
    for(size_t i=0;i<oldMaterials.MaterialCount();++i) assert(!std::strcmp(oldMaterials.MaterialName(i),newMaterials.MaterialName(i)));
    for(size_t i=0;i<oldMaterials.PathCount();++i) assert(!std::strcmp(oldMaterials.Path(i),newMaterials.Path(i)));
    for(unsigned int l=0;l<lods;++l)
    {
        float oldSwitch=0,newSwitch=0; unsigned int oldCount=0,newCount=0;
        assert(source.LodSwitchPoint(l,oldSwitch) && direct.LodSwitchPoint(l,newSwitch) && oldSwitch==newSwitch);
        assert(source.ReplacementCount(l,oldCount) && direct.ReplacementCount(l,newCount) && oldCount==newCount);
        for(unsigned int i=0;i<oldCount;++i)
        { unsigned int a=0,b=0; const char *x=NULL,*y=NULL; assert(source.Replacement(l,i,a,x) && direct.Replacement(l,i,b,y) && a==b && !std::strcmp(x,y)); }
    }
    bool hardware=false, flexible=false; unsigned int material=999;
    StudioNativeMeshView initial;
    assert(!source.NativeGroup(0,0,initial,hardware,flexible));
    unsigned int groupCount=999;
    assert(!source.GroupCount(0,groupCount));
    assert(!source.MaterialIndex(0,material));
    bool found=false; unsigned int foundBody=0,foundModel=0,foundMesh=0;
    for(unsigned int b=0;b<bodies && !found;++b)
    {
        int base=0; unsigned int models=0;
        assert(source.BodyPart(b,base,models));
        for(unsigned int m=0;m<models && !found;++m)
        {
            unsigned int meshes=0; assert(source.MeshCount(b,m,meshes));
            for(unsigned int k=0;k<meshes && !found;++k)
            {
                assert(source.PrepareMesh(b,m,k));
                if(source.NativeGroup(0,0,initial,hardware,flexible)) { found=true; foundBody=b; foundModel=m; foundMesh=k; }
            }
        }
    }
    assert(found && source.MaterialIndex(0,material));
    // Failed preparation must invalidate the previous mesh and group view.
    assert(!source.PrepareMesh(bodies,0,0));
    assert(!source.NativeGroup(0,0,initial,hardware,flexible));
    assert(!source.MaterialIndex(0,material));
    assert(source.PrepareMesh(foundBody,foundModel,foundMesh));
    assert(source.NativeGroup(0,0,initial,hardware,flexible));
    unsigned int checked=0, deltaGroups=0;
    for(unsigned int b=0;b<bodies;++b)
    {
        int base=0,directBase=0; unsigned int models=0,directModels=0;
        assert(source.BodyPart(b,base,models) && direct.BodyPart(b,directBase,directModels) && base==directBase && models==directModels);
        for(unsigned int m=0;m<models;++m)
        {
            unsigned int meshes=0,directMeshes=0;
            assert(source.MeshCount(b,m,meshes) && direct.MeshCount(b,m,directMeshes) && meshes==directMeshes);
            for(unsigned int k=0;k<meshes;++k)
            {
                assert(source.PrepareMesh(b,m,k) && direct.PrepareMesh(b,m,k));
                for(unsigned int skin=0;skin<skins;++skin)
                { unsigned int a=0,b=0; assert(source.MaterialIndex(skin,a) && direct.MaterialIndex(skin,b) && a==b); }
                for(unsigned int l=0;l<lods;++l)
                {
                    unsigned int declared=0,directDeclared=0;
                    assert(source.GroupCount(l,declared) && direct.GroupCount(l,directDeclared) && declared==directDeclared);
                    for(unsigned int g=0;g<=declared;++g)
                    {
                        Mdl44::GroupView expected;
                        const bool exists=model.Group(b,m,l,k,g,expected);
                        StudioNativeMeshView view;
                        const bool available=source.NativeGroup(l,g,view,hardware,flexible);
                        assert(available==exists && exists==(g<declared));
                        StudioNativeMeshView directView; bool directHardware=false,directFlex=false;
                        const bool directAvailable=direct.NativeGroup(l,g,directView,directHardware,directFlex);
                        assert(directAvailable==available);
                        if(!exists) break;
                        StudioNativeMeshSource native; assert(native.Set(view));
                        StudioNativeMeshSource directNative; assert(directNative.Set(directView));
                        assert(directHardware==hardware && directFlex==flexible &&
                            directNative.VertexCount()==native.VertexCount() && directNative.IndexCount()==native.IndexCount() &&
                            directNative.StripCount()==native.StripCount());
                        assert(native.VertexCount()==expected.VertexCount() && native.IndexCount()==expected.IndexCount() &&
                            native.StripCount()==expected.StripCount());
                        StudioVertexView::Mesh mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0);
                        assert(model.Mesh(b,m,k,mesh));
                        for(unsigned int i=0;i<native.VertexCount();++i)
                        {
                            Mdl44::OptimizedVertex optimized; StudioVertexView::Vertex vertex={}; StudioMeshVertex actual={};
                            StudioMeshVertex directVertex={};
                            assert(expected.Vertex(i,optimized) && mesh.Read(optimized.meshVertex,vertex) && native.Vertex(i,actual) && directNative.Vertex(i,directVertex));
                            assert(!std::memcmp(&actual,&directVertex,sizeof(actual)));
                            assert(actual.meshVertex==optimized.meshVertex && actual.boneCount==optimized.boneCount);
                            assert(!std::memcmp(&actual.vertex,&vertex,sizeof(vertex)) &&
                                !std::memcmp(actual.weightIndex,optimized.weightIndex,sizeof(optimized.weightIndex)) &&
                                !std::memcmp(actual.boneId,optimized.boneId,sizeof(optimized.boneId)));
                        }
                        for(unsigned int i=0;i<native.IndexCount();++i)
                        { uint16_t a=0,b=0; assert(expected.Index(i,a) && native.Index(i,b) && a==b); }
                        for(unsigned int i=0;i<native.StripCount();++i)
                        {
                            StudioMeshStrip a={},b={}; assert(expected.GetStrip(i,a) && native.Strip(i,b));
                            assert(!std::memcmp(&a,&b,sizeof(a)));
                            for(unsigned int j=0;j<a.boneStateCount;++j)
                            { int32_t ah=0,ab=0,bh=0,bb=0; assert(expected.BoneState(i,j,ah,ab) && native.BoneState(i,j,bh,bb) && ah==bh && ab==bb); }
                        }
                        StudioNativeMeshView invalid=view;
                        invalid.vertexStart=invalid.vtxSize; invalid.vertexCount=1;
                        StudioNativeMeshSource rejected; assert(!rejected.Set(invalid));
                        assert(hardware==((expected.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0));
                        assert(native.VertexCount()==expected.VertexCount());
                        assert(native.IndexCount()==expected.IndexCount());
                        bool meshHasFlex=false; assert(model.MeshHasFlex(b,m,k,meshHasFlex));
                        assert(flexible==(hasFlex && (meshHasFlex ||
                            (expected.Flags() & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0)));
                        if(expected.Flags() & Vtx7::STRIPGROUP_IS_DELTA_FLEXED)
                        { ++deltaGroups; if(hasFlex) assert(flexible); }
                        ++checked;
                    }
                }
            }
        }
    }
    assert(checked);
    // A view crossing the DLL boundary must reject invalid strip-local bone
    // state offsets even if its outer strip array is in range.
    unsigned char bytes[sizeof(Vtx7::Strip)+sizeof(Vtx7::BoneStateChange)]={};
    Vtx7::Strip strip={}; strip.numBones=1; strip.numBoneStateChanges=1;
    strip.boneStateChangeOffset=sizeof(strip);
    Vtx7::BoneStateChange state={2,7};
    std::memcpy(bytes,&strip,sizeof(strip)); std::memcpy(bytes+sizeof(strip),&state,sizeof(state));
    StudioNativeMeshView bounded; bounded.vtx=bytes; bounded.vtxSize=sizeof(bytes); bounded.stripCount=1;
    StudioNativeMeshSource probe; assert(probe.Set(bounded));
    int32_t hardwareId=0,boneId=0; assert(probe.BoneState(0,0,hardwareId,boneId) && hardwareId==2 && boneId==7);
    strip.boneStateChangeOffset=-1; std::memcpy(bytes,&strip,sizeof(strip));
    assert(!probe.BoneState(0,0,hardwareId,boneId));
    strip.boneStateChangeOffset=INT_MAX; std::memcpy(bytes,&strip,sizeof(strip));
    assert(!probe.BoneState(0,0,hardwareId,boneId));
    std::printf("%u groups checked, %u delta-flex\n",checked,deltaGroups);
    std::printf("%s: %u body parts, %u skins, %u LODs; mesh invalidation OK\n",argv[1],bodies,skins,lods);
    return 0;
}
