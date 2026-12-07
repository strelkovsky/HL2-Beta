// Exercise the common StudioRender source with a real matching MDL/VVD/VTX.
#include "../studio_model_mesh_source.h"
#include "../mdl44_flex.h"
#include "../../studiorender/studio_native_mesh_source.h"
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
    unsigned int bodies=0,skins=0,lods=0;
    assert(source.Counts(bodies,skins,lods) && bodies && skins && lods);
    bool hardware=false, flexible=false; unsigned int material=999;
    const char *name=NULL;
    assert(!source.Group(0,0,hardware,flexible));
    unsigned int groupCount=999;
    assert(!source.GroupCount(0,groupCount));
    assert(!source.MaterialIndex(0,material));
    assert(!source.MaterialName(0,0,name));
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
                if(source.Group(0,0,hardware,flexible)) { found=true; foundBody=b; foundModel=m; foundMesh=k; }
            }
        }
    }
    assert(found && source.MaterialIndex(0,material) && source.MaterialName(0,0,name) && name);
    // Failed preparation must invalidate the previous mesh and group view.
    assert(!source.PrepareMesh(bodies,0,0));
    assert(!source.Group(0,0,hardware,flexible));
    assert(!source.MaterialIndex(0,material));
    assert(!source.MaterialName(0,0,name));
    assert(source.PrepareMesh(foundBody,foundModel,foundMesh));
    assert(source.Group(0,0,hardware,flexible));
    unsigned int checked=0, deltaGroups=0;
    for(unsigned int b=0;b<bodies;++b)
    {
        int base=0; unsigned int models=0; assert(source.BodyPart(b,base,models));
        for(unsigned int m=0;m<models;++m)
        {
            unsigned int meshes=0; assert(source.MeshCount(b,m,meshes));
            for(unsigned int k=0;k<meshes;++k)
            {
                assert(source.PrepareMesh(b,m,k));
                for(unsigned int l=0;l<lods;++l)
                {
                    unsigned int declared=0; assert(source.GroupCount(l,declared));
                    for(unsigned int g=0;g<=declared;++g)
                    {
                        Mdl44::GroupView expected;
                        const bool exists=model.Group(b,m,l,k,g,expected);
                        const IStudioMeshSource *actual=source.Group(l,g,hardware,flexible);
                        assert(!!actual==exists);
                        assert(exists==(g<declared));
                        if(!exists) break;
                        StudioNativeMeshView view; bool nativeHardware=false,nativeFlex=false;
                        assert(source.NativeGroup(l,g,view,nativeHardware,nativeFlex));
                        assert(nativeHardware==hardware && nativeFlex==flexible);
                        StudioNativeMeshSource native; assert(native.Set(view));
                        assert(native.VertexCount()==actual->VertexCount() && native.IndexCount()==actual->IndexCount() &&
                            native.StripCount()==actual->StripCount());
                        for(unsigned int i=0;i<actual->VertexCount();++i)
                        {
                            StudioMeshVertex oldVertex={},nativeVertex={};
                            const bool oldOK=actual->Vertex(i,oldVertex), nativeOK=native.Vertex(i,nativeVertex);
                            assert(oldOK==nativeOK);
                            if(oldOK) assert(!std::memcmp(&oldVertex,&nativeVertex,sizeof(oldVertex)));
                        }
                        for(unsigned int i=0;i<actual->IndexCount();++i)
                        { uint16_t a=0,b=0; assert(actual->Index(i,a) && native.Index(i,b) && a==b); }
                        for(unsigned int i=0;i<actual->StripCount();++i)
                        {
                            StudioMeshStrip a={},b={}; assert(actual->Strip(i,a) && native.Strip(i,b));
                            assert(!std::memcmp(&a,&b,sizeof(a)));
                            for(unsigned int j=0;j<a.boneStateCount;++j)
                            { int32_t ah=0,ab=0,bh=0,bb=0; assert(actual->BoneState(i,j,ah,ab) && native.BoneState(i,j,bh,bb) && ah==bh && ab==bb); }
                        }
                        StudioNativeMeshView invalid=view;
                        invalid.vertexStart=invalid.vtxSize; invalid.vertexCount=1;
                        StudioNativeMeshSource rejected; assert(!rejected.Set(invalid));
                        assert(hardware==((expected.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0));
                        assert(actual->VertexCount()==expected.VertexCount());
                        assert(actual->IndexCount()==expected.IndexCount());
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
