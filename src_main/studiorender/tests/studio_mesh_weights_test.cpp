#include "../studio_mesh_weights.h"
#include <cassert>
#include <cmath>
#include <limits>

int main()
{
    StudioVertexView::Vertex v = {}; v.boneCount=3;
    v.weights[0]=0.2f; v.weights[1]=0.3f; v.weights[2]=0.5f;
    const unsigned char indices[3]={2,0,1}; const signed char bones[3]={4,2,-1};
    StudioMeshWeights::Result out;
    assert(StudioMeshWeights::Prepare(v,indices,bones,2,true,false,out));
    assert(std::fabs(out.weights[0]-0.5f/0.7f)<1e-6f && std::fabs(out.weights[1]-0.2f/0.7f)<1e-6f);
    assert(out.bones[0]==4 && out.bones[1]==2 && out.bones[2]==-1);
    assert(StudioMeshWeights::Prepare(v,indices,bones,2,true,true,out) && !out.valid);
    assert(std::fabs(out.weights[0]-0.5f)<1e-6f);
    assert(StudioMeshWeights::Prepare(v,indices,bones,3,true,false,out) && out.weights[2]==0 && out.bones[2]==-1);
    assert(StudioMeshWeights::Prepare(v,indices,bones,0,false,false,out) && out.weights[0]==1 && out.bones[0]==-1);
    const unsigned char invalid[1]={3};
    assert(!StudioMeshWeights::Prepare(v,invalid,bones,1,true,false,out));
    v.weights[2]=std::numeric_limits<float>::quiet_NaN();
    assert(!StudioMeshWeights::Prepare(v,indices,bones,1,true,false,out));
    v.boneCount=4; v.weights[0]=0.1f; v.weights[1]=0.2f; v.weights[2]=0.3f; v.weights[3]=0.4f;
    const unsigned char fourIndices[4]={0,1,2,3}; const short fourBones[4]={0,1,2,3};
    assert(StudioMeshWeights::Prepare(v,fourIndices,fourBones,4,true,true,out) && out.valid && out.bones[3]==3);
}
