#include "../mdl44_ik_contact.h"
#include <cassert>
#include <cstdio>

static Mdl44Binding::Matrix Transform(float x,float y,float angle)
{
    Mdl44Binding::Matrix m={}; const float c=std::cos(angle),s=std::sin(angle);
    m.m[0][0]=c; m.m[0][1]=-s; m.m[1][0]=s; m.m[1][1]=c; m.m[2][2]=1;
    m.m[0][3]=x; m.m[1][3]=y; return m;
}
static bool Near(float a,float b) { return std::fabs(a-b)<0.0001f; }
int main()
{
    Mdl44IK::ContactLatch latch; Mdl44Binding::Matrix out={};
    Mdl44Binding::Matrix platform=Transform(10,0,0), contact=Transform(11,0,0);
    assert(latch.Update(1,12,&platform,contact,true,out));
    assert(latch.IsActive() && Near(out.m[0][3],11));
    platform=Transform(20,0,1.57079632679f); contact=Transform(25,0,0);
    assert(latch.Update(2,12,&platform,contact,true,out));
    assert(Near(out.m[0][3],20) && Near(out.m[1][3],1));
    assert(Near(out.m[0][0],0) && Near(out.m[1][0],1));
    assert(latch.Update(2,12,&platform,contact,true,out)); // repeated pass, same frame
    assert(Near(out.m[0][3],20) && Near(out.m[1][3],1));
    const Mdl44Binding::Matrix decaying=Transform(21,3,0);
    assert(latch.Reanchor(12,&platform,decaying));
    platform=Transform(30,0,1.57079632679f);
    assert(latch.Update(3,12,&platform,contact,true,out));
    assert(Near(out.m[0][3],31) && Near(out.m[1][3],3));
    assert(latch.Update(3,12,&platform,contact,false,out));
    assert(!latch.IsActive() && Near(out.m[0][3],25));
    assert(latch.Update(4,-1,NULL,contact,true,out));
    const Mdl44Binding::Matrix other=Transform(30,0,0);
    assert(latch.Update(7,-1,NULL,other,true,out)); // stale latch resets
    assert(Near(out.m[0][3],30));
    assert(latch.Update(8,99,&platform,contact,true,out)); // different owner resets
    assert(Near(out.m[0][3],25));
    // A replacement entity can reuse an index with a different serial number.
    assert(latch.Update(9,0x100000063LL,&platform,other,true,out));
    assert(Near(out.m[0][3],30));
    const Mdl44Binding::Matrix before=out;
    assert(!latch.Update(10,0x100000063LL,NULL,contact,true,out));
    assert(std::memcmp(&before,&out,sizeof(out))==0);
    latch.Reset(); assert(!latch.IsActive());
    Mdl44IK::ContactRelease release;
    assert(release.Update(1.0f,false)==0);
    assert(release.Update(1.1f,true)>0);
    assert(release.Update(1.2f,true)>0.5f);
    assert(release.Update(1.5f,false)<1.0f);
    assert(release.Update(1.8f,false)==0);
    std::puts("MDL 44 IK contact: world, moving owner, rotation and reset passed");
}
