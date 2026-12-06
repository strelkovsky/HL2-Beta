#include "../studio_mesh_flex_blend.h"
#include <cassert>
#include <cmath>
#include <cstring>
struct Source : IStudioMeshFlexSource
{
    StudioMeshFlex flex;
    unsigned int vertices;
    virtual unsigned int VertexCount() const { return vertices; }
    virtual unsigned int FlexCount() const { return 1; }
    virtual bool Flex(unsigned int i, StudioMeshFlex &out) const { if(i) return false; out=flex; return true; }
};
int main()
{
    StudioFlexVertexDelta inputs[2] = {};
    inputs[0].index=0; inputs[0].side=0; inputs[0].position[0]=4; inputs[0].normal[1]=2;
    inputs[1].index=1; inputs[1].side=255; inputs[1].position[0]=8; inputs[1].normal[1]=4;
    Source source = {}; source.vertices=2;
    const float targets[]={0,0.5f,1,1.5f}; std::memcpy(source.flex.target,targets,sizeof(targets));
    source.flex.leftWeight=0.25f; source.flex.rightWeight=0.75f; source.flex.deltas=inputs; source.flex.deltaCount=2;
    std::vector<StudioMeshVertexDelta> out;
    assert(StudioMeshFlexBlend::Build(source,out));
    assert(out.size()==2 && std::fabs(out[0].position[0]-2)<0.0001f && std::fabs(out[1].position[0]-8)<0.0001f);
    assert(std::fabs(out[0].normal[1]-1)<0.0001f && std::fabs(out[1].normal[1]-4)<0.0001f);
    // Zero speed follows delayed weights; full speed follows current weights.
    source.flex.hasDelayedWeights=true;
    source.flex.delayedLeftWeight=0.0f; source.flex.delayedRightWeight=0.25f;
    inputs[0].speed=0; inputs[1].speed=255;
    assert(StudioMeshFlexBlend::Build(source,out));
    assert(std::fabs(out[0].position[0])<0.0001f && std::fabs(out[1].position[0]-8)<0.0001f);
    inputs[0].speed=255; inputs[1].speed=0;
    assert(StudioMeshFlexBlend::Build(source,out));
    assert(std::fabs(out[0].position[0]-2)<0.0001f && std::fabs(out[1].position[0]-4)<0.0001f);
    source.flex.hasDelayedWeights=false;
    assert(StudioMeshFlexBlend::Build(source,out));
    inputs[1].index=2; assert(!StudioMeshFlexBlend::Build(source,out));
    assert(out.size()==2 && std::fabs(out[1].position[0]-8)<0.0001f);
    inputs[1].index=1; source.flex.target[1]=-1;
    assert(!StudioMeshFlexBlend::Build(source,out));
    source.flex.target[1]=0.5f; source.flex.deltas=0;
    assert(!StudioMeshFlexBlend::Build(source,out));
}
