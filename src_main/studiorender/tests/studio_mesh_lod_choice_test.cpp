#include "../../public/studio_mesh_lod_choice.h"
#include <cassert>
struct Collection
{
    unsigned int count=4; bool valid=true, selectOk=true;
    unsigned int LodCount() const { return count; }
    bool LodSwitchPoint(unsigned int,float &value) const { value=-1;return true; }
    bool LodForPixelWidth(float,unsigned int &lod,float &metric) const { lod=1;metric=10;return selectOk; }
    bool HasSkinAtLod(unsigned int,int,unsigned int) const { return valid; }
};
int main()
{
    Collection c; float metric=-1;
    assert(StudioMeshLodChoice::Select(c,10,-1,0,0,metric)==1 && metric==10);
    assert(StudioMeshLodChoice::Select(c,10,0,0,0,metric)==0);
    assert(StudioMeshLodChoice::Select(c,10,1,0,0,metric)==1);
    assert(StudioMeshLodChoice::Select(c,10,100,0,0,metric)==2);
    assert(StudioMeshLodChoice::Select(c,10,-2,0,0,metric)==0);
    c.valid=false; assert(StudioMeshLodChoice::Select(c,10,1,0,0,metric)==0);
    c.valid=true;c.selectOk=false;assert(StudioMeshLodChoice::Select(c,10,-1,0,0,metric)==0);
    c.count=0;assert(StudioMeshLodChoice::Select(c,10,1,0,0,metric)==0);
}
