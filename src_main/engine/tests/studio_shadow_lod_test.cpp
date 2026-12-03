#include "../studio_shadow_lod.h"
#include <cassert>
struct Collection {
    unsigned int count; bool hasSkin; mutable unsigned int checked;
    unsigned int LodCount() const { return count; }
    bool HasSkinAtLod(unsigned int, int, unsigned int lod) const { checked=lod; return hasSkin; }
};
int main() {
    Collection c={4,true,0};
    assert(StudioShadowLod::Select(c,true,0,0,0)==3);
    assert(StudioShadowLod::Select(c,false,-2,0,0)==3);
    assert(StudioShadowLod::Select(c,false,-1,0,0)==2);
    assert(StudioShadowLod::Select(c,false,1,0,0)==1);
    assert(StudioShadowLod::Select(c,false,50,0,0)==3);
    c.hasSkin=false; assert(StudioShadowLod::Select(c,true,0,0,0)==0 && c.checked==3);
    c.count=1; c.hasSkin=true; assert(StudioShadowLod::Select(c,false,-1,0,0)==0);
    c.count=0; assert(StudioShadowLod::Select(c,false,-1,0,0)==0);
}
