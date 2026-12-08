// mdl44_hitgroup_bone_test <retail model.mdl> [additional models...]
#include "../mdl44_skeleton.h"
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
        Studio44::studiohdr_t header={}; Mdl44Skeleton::Skeleton skeleton;
        assert(Studio44::ReadHeader(data.data(),data.size(),sizeof(header),header));
        assert(Mdl44Skeleton::Parse(data.data(),data.size(),skeleton));
        const char *name=NULL; int count=0;
        assert(Studio44::HitboxSet(data.data(),data.size(),header,0,name,count));
        int head=-1;
        for(int i=0;i<count;++i)
        {
            Studio44::hitbox_t box={};
            assert(Studio44::Hitbox(data.data(),data.size(),header,0,i,box,name));
            if(box.group==1) { head=box.bone; break; }
        }
        assert(head>=0 && static_cast<size_t>(head)<skeleton.bones.size());
        assert(!std::strcmp(skeleton.bones[head].Name(),"ValveBiped.Bip01_Head1"));
        Studio44::bone_t bone={}; const char *boneName=NULL,*surface=NULL;
        assert(Studio44::Bone(data.data(),data.size(),header,head,bone,boneName,surface));
        assert(bone.physicsBone==10);
        Studio44::hitbox_t box={}; assert(!Studio44::Hitbox(data.data(),data.size(),header,0,count,box,name));
        std::printf("%s: head bone %d, physics bone %d\n",argv[model],head,bone.physicsBone);
    }
}
