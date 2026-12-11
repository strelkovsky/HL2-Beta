// Compare StudioRender metadata and geometry against real cached MDL/VVD/VTX.
#include "../mdl44_model.h"
#include "../mdl44_flex.h"
#include "../../studiorender/studio_native_mesh_source.h"
#include "../../studiorender/studio_geometry_data_source.h"
#include "../../public/studio_decal_triangles.h"
#include "../../public/studio_decal_projection.h"
#include "../../studiorender/studio_decal_clip.h"
#include "../../studiorender/studio_native_decal.h"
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
    StudioGeometryDataView data; assert(model.GeometryData(hasFlex,data));
    StudioGeometryDataSource direct(data);
    size_t decalTriangles=0, projectedVertices=0, classifiedTriangles=0, builtDecalTriangles=0;
    float identity[128*12]={}; for (int i=0;i<128;++i) for (int axis=0;axis<3;++axis) identity[i*12+axis*4+axis]=1;
    unsigned int bodies=0,skins=0,lods=0;
    assert(direct.Counts(bodies,skins,lods) && bodies && skins && lods);
    assert(bodies==static_cast<unsigned int>(model.Header()->numbodyparts) && skins==static_cast<unsigned int>(model.Header()->numskinfamilies) && lods==model.LodCount());
    const StudioMaterialView expectedMaterials=model.Materials(), materials=direct.Materials();
    assert(expectedMaterials.MaterialCount()==materials.MaterialCount() && expectedMaterials.PathCount()==materials.PathCount());
    for(size_t i=0;i<materials.MaterialCount();++i) assert(!std::strcmp(expectedMaterials.MaterialName(i),materials.MaterialName(i)));
    for(size_t i=0;i<materials.PathCount();++i) assert(!std::strcmp(expectedMaterials.Path(i),materials.Path(i)));
    for(unsigned int l=0;l<lods;++l)
    {
        float a=0,b=0; size_t expectedCount=0; unsigned int count=0;
        assert(model.LodSwitchPoint(l,a) && direct.LodSwitchPoint(l,b) && a==b);
        assert(model.ReplacementCount(l,expectedCount) && direct.ReplacementCount(l,count) && expectedCount==count);
        for(unsigned int i=0;i<count;++i)
        { uint16_t x=0; unsigned int y=0; const char *u=NULL,*v=NULL; assert(model.Replacement(l,i,x,u) && direct.Replacement(l,i,y,v) && x==y && !std::strcmp(u,v)); }
    }
    bool hardware=false,flexible=false; unsigned int dummy=0; StudioNativeMeshView view;
    assert(!direct.NativeGroup(0,0,view,hardware,flexible) && !direct.GroupCount(0,dummy) && !direct.MaterialIndex(0,dummy));
    unsigned int checked=0,deltaGroups=0;
    for(unsigned int b=0;b<bodies;++b)
    {
        StudioFormat::bodypart_t part; int base=0; unsigned int models=0;
        assert(model.BodyPart(b,part) && direct.BodyPart(b,base,models) && base==part.base && models==static_cast<unsigned int>(part.modelCount));
        for(unsigned int m=0;m<models;++m)
        {
            StudioFormat::model_t submodel; unsigned int meshes=0;
            assert(model.SubModel(b,m,submodel) && direct.MeshCount(b,m,meshes) && meshes==static_cast<unsigned int>(submodel.meshCount));
            for(unsigned int k=0;k<meshes;++k)
            {
                assert(direct.PrepareMesh(b,m,k));
                for(unsigned int skin=0;skin<skins;++skin)
                { uint16_t expected=0; unsigned int actual=0; assert(model.MeshMaterial(b,m,k,skin,expected) && direct.MaterialIndex(skin,actual) && expected==actual); }
                for(unsigned int l=0;l<lods;++l)
                {
                    size_t expectedCount=0; unsigned int count=0;
                    assert(model.GroupCount(b,m,l,k,expectedCount) && direct.GroupCount(l,count) && expectedCount==count);
                    for(unsigned int g=0;g<=count;++g)
                    {
                        Mdl44::GroupView expected; const bool exists=model.Group(b,m,l,k,g,expected);
                        const bool available=direct.NativeGroup(l,g,view,hardware,flexible);
                        assert(available==exists && exists==(g<count)); if(!exists) break;
                        StudioNativeMeshSource native; assert(native.Set(view));
                        std::vector<StudioNativeDecal::Triangle> decal;
                        assert(StudioNativeDecal::BuildGroup(native,identity,128,32.0f,false,false,decal));
                        builtDecalTriangles+=decal.size();
                        for(size_t i=0;i<decal.size();++i) for(int j=0;j<3;++j)
                        {
                            const StudioNativeDecal::Vertex &v=decal[i].vertex[j];
                            StudioNativeDecal::RenderVertex transformed;
                            assert(!v.clipped && v.source.boneCount && StudioNativeDecal::TransformVertex(v,NULL,identity,128,transformed));
                            assert(std::fabs(transformed.position[0]-(v.source.position[0]+0.1f*v.source.normal[0]))<0.001f);
                            assert(transformed.uv[0]==v.uv[0] && transformed.uv[1]==v.uv[1]);
                        }
                        assert(native.VertexCount()==expected.VertexCount() && native.IndexCount()==expected.IndexCount() && native.StripCount()==expected.StripCount());
                        StudioVertexView::Mesh mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0); assert(model.Mesh(b,m,k,mesh));
                        for(unsigned int i=0;i<native.VertexCount();++i)
                        {
                            Mdl44::OptimizedVertex optimized; StudioVertexView::Vertex vertex={}; StudioMeshVertex actual={};
                            assert(expected.Vertex(i,optimized) && mesh.Read(optimized.meshVertex,vertex) && native.Vertex(i,actual));
                            assert(actual.meshVertex==optimized.meshVertex && actual.boneCount==optimized.boneCount);
                            assert(!std::memcmp(&actual.vertex,&vertex,sizeof(vertex)) && !std::memcmp(actual.weightIndex,optimized.weightIndex,sizeof(optimized.weightIndex)) && !std::memcmp(actual.boneId,optimized.boneId,sizeof(optimized.boneId)));
                            if (actual.vertex.boneCount)
                            {
                                StudioDecalProjection::Result projected;
                                assert(StudioDecalProjection::Project(actual.vertex,identity,128,2.0f,false,projected));
                                float weight=actual.vertex.boneCount==1 ? 1.0f : 0.0f;
                                if (actual.vertex.boneCount>1) for(unsigned int w=0;w<actual.vertex.boneCount;++w) weight+=actual.vertex.weights[w];
                                assert(std::fabs(projected.uv[0]-(actual.vertex.position[0]*weight*0.25f+0.5f))<0.001f);
                                assert(std::fabs(projected.depth-actual.vertex.position[2]*weight)<0.001f);
                                ++projectedVertices;
                            }
                        }
                        for(unsigned int i=0;i<native.IndexCount();++i)
                        { uint16_t x=0,y=0; assert(expected.Index(i,x) && native.Index(i,y) && x==y); }
                        for(unsigned int i=0;i<native.StripCount();++i)
                        {
                            StudioMeshStrip x={},y={}; assert(expected.GetStrip(i,x) && native.Strip(i,y) && !std::memcmp(&x,&y,sizeof(x)));
                            size_t countTriangles=0;
                            const bool strip=(x.flags & 2)!=0;
                            assert(StudioDecalTriangles::Count(x.indexCount,strip,countTriangles));
                            for(size_t t=0;t<countTriangles;++t)
                            {
                                size_t positions[3];
                                assert(StudioDecalTriangles::Positions(x.indexOffset,x.indexCount,strip,t,positions));
                                int flags[3]={}; bool canProject=true;
                                for(int j=0;j<3;++j) {
                                    uint16_t vertex=0; StudioMeshVertex source={};
                                    assert(positions[j]<native.IndexCount() &&
                                        native.Index(static_cast<unsigned int>(positions[j]),vertex) && vertex<native.VertexCount() && native.Vertex(vertex,source));
                                    if (!source.vertex.boneCount) { canProject=false; continue; }
                                    StudioDecalProjection::Result projected;
                                    assert(StudioDecalProjection::Project(source.vertex,identity,128,32.0f,false,projected));
                                    flags[j]=StudioDecalClip::Flags(projected.uv[0],projected.uv[1]);
                                }
                                if (canProject) {
                                    const StudioDecalClip::Decision decision=StudioDecalClip::Classify(flags[0],flags[1],flags[2],false);
                                    assert((decision==StudioDecalClip::Reject)==((flags[0]&flags[1]&flags[2])!=0));
                                    ++classifiedTriangles;
                                }
                                ++decalTriangles;
                            }
                            for(unsigned int j=0;j<x.boneStateCount;++j)
                            { int32_t ah=0,ab=0,bh=0,bb=0; assert(expected.BoneState(i,j,ah,ab) && native.BoneState(i,j,bh,bb) && ah==bh && ab==bb); }
                        }
                        StudioNativeMeshView invalid=view; invalid.vertexStart=invalid.vtxSize; invalid.vertexCount=1;
                        StudioNativeMeshSource rejected; assert(!rejected.Set(invalid));
                        assert(hardware==((expected.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0));
                        bool meshHasFlex=false; assert(model.MeshHasFlex(b,m,k,meshHasFlex));
                        assert(flexible==(hasFlex && (meshHasFlex || (expected.Flags() & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0)));
                        if(expected.Flags() & Vtx7::STRIPGROUP_IS_DELTA_FLEXED) { ++deltaGroups; if(hasFlex) assert(flexible); }
                        ++checked;
                    }
                }
            }
        }
    }
    assert(checked && decalTriangles && projectedVertices && classifiedTriangles && builtDecalTriangles);
    assert(!direct.PrepareMesh(bodies,0,0) && !direct.NativeGroup(0,0,view,hardware,flexible) && !direct.MaterialIndex(0,dummy));
    unsigned char bytes[sizeof(Vtx7::Strip)+sizeof(Vtx7::BoneStateChange)]={};
    Vtx7::Strip strip={}; strip.numBones=1; strip.numBoneStateChanges=1; strip.boneStateChangeOffset=sizeof(strip);
    Vtx7::BoneStateChange state={2,7}; std::memcpy(bytes,&strip,sizeof(strip)); std::memcpy(bytes+sizeof(strip),&state,sizeof(state));
    StudioNativeMeshView bounded; bounded.vtx=bytes; bounded.vtxSize=sizeof(bytes); bounded.stripCount=1;
    StudioNativeMeshSource probe; assert(probe.Set(bounded)); int32_t hw=0,bone=0;
    assert(probe.BoneState(0,0,hw,bone) && hw==2 && bone==7);
    strip.boneStateChangeOffset=-1; std::memcpy(bytes,&strip,sizeof(strip)); assert(!probe.BoneState(0,0,hw,bone));
    strip.boneStateChangeOffset=INT_MAX; std::memcpy(bytes,&strip,sizeof(strip)); assert(!probe.BoneState(0,0,hw,bone));
    std::printf("%s: %u groups, %u delta-flex, %u body parts, %u skins, %u LODs OK\n",argv[1],checked,deltaGroups,bodies,skins,lods);
}
