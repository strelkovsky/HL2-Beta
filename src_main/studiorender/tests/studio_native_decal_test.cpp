#include "../studio_native_decal.h"
#include <cassert>

class TestMesh : public IStudioMeshSource
{
public:
    StudioMeshVertex vertices[3];
    TestMesh()
    {
        for(int i=0;i<3;++i) { vertices[i]=StudioMeshVertex(); vertices[i].vertex.boneCount=1; vertices[i].vertex.weights[0]=1; vertices[i].vertex.normal[2]=1; }
        vertices[0].vertex.position[0]=-2; vertices[0].vertex.position[1]=-0.5f;
        vertices[1].vertex.position[0]=0; vertices[1].vertex.position[1]=0.5f;
        vertices[2].vertex.position[0]=0; vertices[2].vertex.position[1]=-0.5f;
    }
    unsigned int VertexCount() const { return 3; }
    unsigned int IndexCount() const { return 3; }
    unsigned int StripCount() const { return 1; }
    bool Vertex(unsigned int i,StudioMeshVertex &out) const { if(i>=3) return false; out=vertices[i]; return true; }
    bool Index(unsigned int i,uint16_t &out) const { if(i>=3) return false; out=static_cast<uint16_t>(i); return true; }
    bool Strip(unsigned int i,StudioMeshStrip &out) const { if(i) return false; out=StudioMeshStrip(); out.indexCount=3; out.flags=1; return true; }
    bool BoneState(unsigned int,unsigned int,int32_t &,int32_t &) const { return false; }
};

int main()
{
    StudioNativeDecal::Group bodyPart={}; bodyPart.bodyBase=1; bodyPart.bodyModelCount=2; bodyPart.model=1; bodyPart.lod=2;
    assert(StudioNativeDecal::MatchesBodyAndLod(bodyPart,1,2));
    assert(StudioNativeDecal::MatchesBodyAndLod(bodyPart,3,2)); // another body part changed
    assert(!StudioNativeDecal::MatchesBodyAndLod(bodyPart,2,2));
    assert(!StudioNativeDecal::MatchesBodyAndLod(bodyPart,1,1));
    assert(!StudioNativeDecal::MatchesBodyAndLod(bodyPart,-1,2));
    bodyPart.bodyBase=2; bodyPart.bodyModelCount=3; bodyPart.model=2;
    assert(StudioNativeDecal::MatchesBodyAndLod(bodyPart,4,2));
    assert(StudioNativeDecal::MatchesBodyAndLod(bodyPart,5,2)); // lower body part changed
    assert(!StudioNativeDecal::MatchesBodyAndLod(bodyPart,2,2));
    bodyPart.bodyBase=0; assert(!StudioNativeDecal::MatchesBodyAndLod(bodyPart,1,2));
    const float identity[12]={1,0,0,0,0,1,0,0,0,0,1,0};
    TestMesh mesh; std::vector<StudioNativeDecal::Triangle> out;
    assert(StudioNativeDecal::BuildGroup(mesh,identity,1,1,false,true,out));
    assert(out.size()==2);
    for(size_t t=0;t<out.size();++t) for(int i=0;i<3;++i)
    { assert(out[t].vertex[i].uv[0]>=0 && out[t].vertex[i].uv[0]<=1); assert(out[t].vertex[i].source.normal[2]==1); }
    assert(StudioNativeDecal::BuildGroup(mesh,identity,1,1,false,false,out) && out.size()==1);
    assert(!out[0].vertex[0].clipped && out[0].vertex[0].uv[0]<0);
    StudioNativeDecal::RenderVertex transformed={}; StudioMeshVertexDelta delta={}; delta.position[1]=0.5f;
    assert(StudioNativeDecal::TransformVertex(out[0].vertex[0],&delta,identity,1,transformed));
    assert(transformed.position[0]==-2 && transformed.position[1]==0 && transformed.uv[0]==out[0].vertex[0].uv[0]);
    const float twoBones[24]={1,0,0,0,0,1,0,0,0,0,1,0, 1,0,0,4,0,1,0,0,0,0,1,0};
    StudioNativeDecal::Vertex blended=out[0].vertex[0]; blended.source.boneCount=2; blended.source.bones[1]=1;
    blended.source.weights[0]=blended.source.weights[1]=0.5f;
    assert(StudioNativeDecal::TransformVertex(blended,NULL,twoBones,2,transformed));
    assert(std::fabs(transformed.position[0])<0.0001f && std::fabs(transformed.position[2]-0.1f)<0.0001f);
    // Flexing and scaled bone matrices can both change normal length.
    StudioMeshVertexDelta flex={}; flex.normal[2]=0.5f;
    assert(StudioNativeDecal::TransformVertex(blended,&flex,twoBones,2,transformed));
    assert(std::fabs(transformed.normal[2]-1.0f)<0.0001f);
    assert(std::fabs(transformed.position[2]-0.1f)<0.0001f);
    const float scaled[24]={1,0,0,0,0,1,0,0,0,0,2,0, 1,0,0,4,0,1,0,0,0,0,1,0};
    assert(StudioNativeDecal::TransformVertex(blended,NULL,scaled,2,transformed));
    assert(std::fabs(transformed.normal[2]-1.0f)<0.0001f);
    assert(std::fabs(transformed.position[2]-0.1f)<0.0001f);
    blended.clipped=true;
    assert(StudioNativeDecal::TransformVertex(blended,&delta,twoBones,2,transformed));
    assert(std::fabs(transformed.position[1]+0.5f)<0.0001f);
    mesh.vertices[0].vertex.bones[0]=1;
    assert(!StudioNativeDecal::BuildGroup(mesh,identity,1,1,false,true,out) && out.size()==1);
    mesh.vertices[0].vertex.bones[0]=0;
    for(int i=0;i<3;++i) mesh.vertices[i].vertex.position[2]=2;
    assert(StudioNativeDecal::BuildGroup(mesh,identity,1,1,true,true,out) && out.empty());
    for(int i=0;i<3;++i) mesh.vertices[i].vertex.position[2]=0;
    mesh.vertices[0].vertex.normal[2]=-1;
    assert(StudioNativeDecal::BuildGroup(mesh,identity,1,1,false,true,out) && out.empty());
    mesh.vertices[0].vertex.bones[0]=1;
    assert(!StudioNativeDecal::BuildGroup(mesh,identity,1,1,false,true,out) && out.empty());
}
