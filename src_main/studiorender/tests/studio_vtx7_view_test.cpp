#include "../../public/studio_vtx7_view.h"
#include <cassert>
#include <cstring>

static void Write32(unsigned char *p,size_t at,uint32_t value) { std::memcpy(p+at,&value,4); }
int main()
{
    unsigned char bytes[80]={};
    Write32(bytes,offsetof(Vtx7::FileHeader,numLODs),2);
    Write32(bytes,offsetof(Vtx7::FileHeader,materialReplacementListOffset),36);
    Write32(bytes,36,1); Write32(bytes,40,16); // list -> record at 52
    int16_t index=1; std::memcpy(bytes+52,&index,2); Write32(bytes,54,6);
    std::memcpy(bytes+58,"skin",5);
    StudioVtx7View view(bytes,sizeof(bytes));
    uint32_t lods=0,count=0; size_t entries=0; uint16_t material=0; const char *name=NULL;
    assert(view.LodCount(lods) && lods==2);
    assert(view.ReplacementList(0,entries,count) && entries==52 && count==1);
    assert(view.Replacement(0,0,2,material,name) && material==1 && !std::strcmp(name,"skin"));
    assert(view.ReplacementList(1,entries,count) && count==0);
    assert(!view.Replacement(0,0,1,material,name) && !view.Replacement(0,1,2,material,name));
    Write32(bytes,54,0x80000000u); assert(!view.Replacement(0,0,2,material,name));
    Write32(bytes,54,6); std::memset(bytes+58,'x',sizeof(bytes)-58);
    assert(!view.Replacement(0,0,2,material,name));
    Write32(bytes,40,0x7fffffffu); assert(!view.ReplacementList(0,entries,count));
    Write32(bytes,offsetof(Vtx7::FileHeader,numLODs),9); assert(!view.LodCount(lods));
    StudioVtx7View truncated(bytes,10); assert(!truncated.LodCount(lods));
    StudioVtx7View empty(NULL,0); assert(!empty.LodCount(lods) && !empty.GroupList(0,0,0,0,entries,count));
}
