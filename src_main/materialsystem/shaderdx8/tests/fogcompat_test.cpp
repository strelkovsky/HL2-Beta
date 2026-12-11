#include "../fogcompat.h"
#include <cassert>
int main() {
 FogColorCaps_t plain=GetFogColorCaps(0x10de,false,true,true,2048,1024);
 assert(!plain.specifiedInLinearSpace && !plain.alwaysLinearSpace);
 FogColorCaps_t nv=GetFogColorCaps(0x10de,true,false,true,0,0);
 assert(nv.specifiedInLinearSpace && !nv.alwaysLinearSpace);
 FogColorCaps_t modern=GetFogColorCaps(0x10de,true,true,true,0,0);
 assert(modern.specifiedInLinearSpace && modern.alwaysLinearSpace);
 FogColorCaps_t amd=GetFogColorCaps(0x1002,true,false,true,1025,513);
 assert(amd.specifiedInLinearSpace && amd.alwaysLinearSpace);
 assert(!GetFogColorCaps(0x1002,true,false,true,1024,513).alwaysLinearSpace);
 assert(!GetFogColorCaps(0x1002,true,false,false,2048,1024).alwaysLinearSpace);
 assert(FogColorForLDR(0xff808080,nv,false)==0xff808080);
 assert(FogColorForLDR(0xff808080,nv,true)==0xff373737);
 assert(FogColorForLDR(0xff808080,modern,false)==0xff808080);
 assert(FogColorForLDR(0xff28221b,modern,false)==0xff28221b);
 assert(FogColorForLDR(0xff808080,modern,true)==0xff373737);
 assert(FogColorForLDR(0xff00ffff,modern,true)==0xff00ffff);
 assert(FogColorForLDR(0x7f000000,modern,true)==0x7f000000);
}
