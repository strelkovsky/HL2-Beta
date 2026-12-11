// mdl44_hitgroup_bone_test <retail model.mdl> [additional models...]
#include "../../public/studio.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc,char **argv)
{
    if(argc<2) return 2;
    for(int model=1;model<argc;++model)
    {
        std::ifstream f(argv[model],std::ios::binary);
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
        StudioFormat::Header header={}; StudioFormat::BoneTable skeleton;
        assert(StudioFormat::ReadHeader(data.data(),data.size(),sizeof(header),header));
        assert(StudioFormat::ReadBoneTable(data.data(),data.size(),skeleton));
        const char *name=NULL; int count=0;
        assert(StudioFormat::HitboxSet(data.data(),data.size(),header,0,name,count));
        int head=-1;
        for(int i=0;i<count;++i)
        {
            StudioFormat::hitbox_t box={};
            assert(StudioFormat::Hitbox(data.data(),data.size(),header,0,i,box,name));
            if(box.group==1) { head=box.bone; break; }
        }
        assert(head>=0 && static_cast<size_t>(head)<skeleton.size());
        assert(!std::strcmp(skeleton[head].Name(),"ValveBiped.Bip01_Head1"));
        StudioFormat::bone_t bone={}; const char *boneName=NULL,*surface=NULL;
        assert(StudioFormat::Bone(data.data(),data.size(),header,head,bone,boneName,surface));
        assert(bone.physicsBone==10);
        StudioFormat::hitbox_t box={}; assert(!StudioFormat::Hitbox(data.data(),data.size(),header,0,count,box,name));
        std::printf("%s: head bone %d, physics bone %d\n",argv[model],head,bone.physicsBone);
    }
}
