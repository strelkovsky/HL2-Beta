// mdl44_vehicle_hitboxes_test <retail airboat.mdl>
#include "../../public/studio.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc,char **argv)
{
    if(argc!=2) return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    StudioFormat::Header header={};
    assert(StudioFormat::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header));
    int entry=-1, count=0;
    for(int i=0;i<header.numhitboxsets;++i)
    {
        const char *name; int boxes;
        assert(StudioFormat::HitboxSet(bytes.data(),bytes.size(),header,i,name,boxes));
        if(!std::strcmp(name,"entryboxes")) { entry=i; count=boxes; break; }
    }
    assert(entry>=0 && count==8);
    for(int i=0;i<count;++i)
    {
        StudioFormat::hitbox_t box={}; const char *name=NULL;
        assert(StudioFormat::Hitbox(bytes.data(),bytes.size(),header,entry,i,box,name));
        assert(box.bone>=0 && box.bone<header.numbones && box.group==i);
        for(int axis=0;axis<3;++axis) assert(box.mins[axis]<=box.maxs[axis]);
    }
    StudioFormat::hitbox_t box={}; const char *name=NULL;
    assert(!StudioFormat::Hitbox(bytes.data(),bytes.size(),header,entry,count,box,name));
    assert(!StudioFormat::HitboxSet(bytes.data(),bytes.size(),header,header.numhitboxsets,name,count));
    std::printf("retail airboat: %d entry boxes with valid bones and groups\n",8);
    return 0;
}
