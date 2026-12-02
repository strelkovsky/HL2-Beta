#include "../studio_mesh_lod.h"
#include <cassert>
#include <limits>
int main()
{
    const float switches[]={0,7,14,24,35,60,-1};
    unsigned int lod=99; float metric=-1;
    assert(StudioMeshLod::Select(switches,7,100,lod,metric) && lod==0 && metric==1);
    assert(StudioMeshLod::Select(switches,7,100.0f/7,lod,metric) && lod==1 && metric==7);
    assert(StudioMeshLod::Select(switches,7,5,lod,metric) && lod==2 && metric==20);
    assert(StudioMeshLod::Select(switches,7,1,lod,metric) && lod==5 && metric==100);
    assert(StudioMeshLod::Select(switches,7,0,lod,metric) && lod==0 && metric==0);
    const float shadowOnly[]={-1};
    assert(!StudioMeshLod::Select(shadowOnly,1,1,lod,metric));
    assert(!StudioMeshLod::Select(switches,0,1,lod,metric));
    assert(!StudioMeshLod::Select(switches,7,-1,lod,metric));
    assert(!StudioMeshLod::Select(switches,7,std::numeric_limits<float>::quiet_NaN(),lod,metric));
    const float invalid[]={0,std::numeric_limits<float>::quiet_NaN()};
    assert(!StudioMeshLod::Select(invalid,2,1,lod,metric));
}
