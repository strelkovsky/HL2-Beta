// Exercise section selection across MDL 48 animation block boundaries.
#include "../mdl44_animation.h"
#include <cassert>
#include <cstring>
#include <vector>

int main()
{
    std::vector<unsigned char> mdl(1024,0), ani(128,0);
    StudioFormat::Header h={}; std::memcpy(&h.id,"IDST",4); h.version=48; h.length=(int)mdl.size();
    h.numanimblocks=2; h.animblockindex=500;
    std::memcpy(mdl.data(),&h,sizeof(h));
    int32_t begin=8,end=128; std::memcpy(mdl.data()+508,&begin,4); std::memcpy(mdl.data()+512,&end,4);
    std::memcpy(ani.data(),"IDAG",4); int32_t ver=48; std::memcpy(ani.data()+4,&ver,4);
    Mdl44Animation::Descriptor clip={}; clip.offset=400; clip.frames=61; clip.sectionOffset=40; clip.sectionFrames=30;
    for(int i=0;i<4;i++){int32_t block=1,index=i*12; std::memcpy(mdl.data()+440+i*8,&block,4); std::memcpy(mdl.data()+444+i*8,&index,4);}
    Mdl44Animation::Data out; unsigned int frame=29;
    assert(Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),ani.size(),clip,frame,out) && frame==29 && out.start==8);
    frame=30; assert(Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),ani.size(),clip,frame,out) && frame==0 && out.start==20);
    frame=60; assert(Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),ani.size(),clip,frame,out) && frame==0 && out.start==44);
    frame=61; assert(!Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),ani.size(),clip,frame,out));
    frame=30; assert(!Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),16,clip,frame,out));
    h.version=45; std::memcpy(mdl.data(),&h,sizeof(h)); frame=30;
    assert(!Mdl44Animation::ResolveFrame(mdl.data(),mdl.size(),ani.data(),ani.size(),clip,frame,out));
    h.version=49; std::memcpy(mdl.data(),&h,sizeof(h)); StudioFormat::Header parsed;
    assert(!StudioFormat::ReadHeader(mdl.data(),mdl.size(),sizeof(parsed),parsed));
    return 0;
}
