#include "../../public/studio_decal_projection.h"
#include <cassert>
#include <cmath>
#include <limits>
static bool Near(float a,float b) { return std::fabs(a-b)<0.00001f; }
int main()
{
    const float matrices[24]={1,0,0,0, 0,1,0,0, 0,0,1,0,
                              1,0,0,2, 0,1,0,-2, 0,0,1,4};
    StudioVertexView::Vertex vertex={}; vertex.boneCount=1; vertex.bones[0]=0;
    vertex.position[0]=1; vertex.position[1]=-1; vertex.position[2]=0.5f; vertex.normal[2]=1;
    StudioDecalProjection::Result result={};
    assert(StudioDecalProjection::Project(vertex,matrices,2,2,true,result));
    assert(Near(result.uv[0],0.75f) && Near(result.uv[1],0.25f) && Near(result.depth,0.5f));
    assert(result.frontFacing && result.insideDepth);
    vertex.boneCount=2; vertex.bones[1]=1; vertex.weights[0]=0.25f; vertex.weights[1]=0.75f;
    assert(StudioDecalProjection::Project(vertex,matrices,2,2,true,result));
    assert(Near(result.uv[0],1.125f) && Near(result.uv[1],-0.125f) && Near(result.depth,3.5f));
    assert(result.frontFacing && !result.insideDepth);
    vertex.normal[2]=-1; assert(StudioDecalProjection::Project(vertex,matrices,2,2,false,result));
    assert(!result.frontFacing && result.insideDepth);
    const StudioDecalProjection::Result before=result;
    vertex.bones[1]=2; assert(!StudioDecalProjection::Project(vertex,matrices,2,2,false,result));
    assert(result.uv[0]==before.uv[0] && result.depth==before.depth);
    vertex.bones[1]=1; vertex.weights[0]=std::numeric_limits<float>::quiet_NaN();
    assert(!StudioDecalProjection::Project(vertex,matrices,2,2,false,result));
    assert(!StudioDecalProjection::Project(vertex,matrices,2,-1,false,result));
}
