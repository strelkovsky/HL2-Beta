#include "../../game_shared/studio_bone_hierarchy.h"
#include <cassert>

int main()
{
    int parents[4]={-1,0,1,1}, path[4], values[4]={};
    unsigned char ready[4]={}; int built=0;
    auto parent=[&](int bone) { return parents[bone]; };
    auto build=[&](int bone,int ancestor) {
        values[bone]=(ancestor<0 ? 0 : values[ancestor])+1; ++built; return true;
    };
    assert(StudioBoneHierarchy::BuildChain(4,2,ready,path,parent,build));
    assert(values[0]==1 && values[1]==2 && values[2]==3 && built==3);
    assert(StudioBoneHierarchy::BuildChain(4,3,ready,path,parent,build));
    assert(values[3]==3 && built==4);
    assert(!StudioBoneHierarchy::BuildChain(4,4,ready,path,parent,build));
    unsigned char fresh[4]={}; parents[1]=2; parents[2]=1; built=0;
    assert(!StudioBoneHierarchy::BuildChain(4,2,fresh,path,parent,build) && built==0);
    parents[1]=-2;
    assert(!StudioBoneHierarchy::BuildChain(4,1,fresh,path,parent,build) && built==0);
}
