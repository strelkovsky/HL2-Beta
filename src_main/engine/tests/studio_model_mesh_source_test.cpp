// Exercise the common StudioRender source with a real matching MDL/VVD/VTX.
#include "../studio_model_mesh_source.h"
#include "../mdl44_flex.h"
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
    std::printf("%u groups checked, %u delta-flex\n",checked,deltaGroups);
    std::printf("%s: %u body parts, %u skins, %u LODs; mesh invalidation OK\n",argv[1],bodies,skins,lods);
    return 0;
}
