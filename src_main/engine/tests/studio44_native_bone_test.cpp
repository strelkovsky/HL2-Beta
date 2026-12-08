#include "../mdl44_skeleton.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main(int argc, char **argv)
{
    assert(argc==2);
    FILE *f=std::fopen(argv[1],"rb"); assert(f);
    assert(std::fseek(f,0,SEEK_END)==0); const long length=std::ftell(f); assert(length>0);
    std::rewind(f); std::vector<unsigned char> bytes(static_cast<size_t>(length));
    assert(std::fread(bytes.data(),1,bytes.size(),f)==bytes.size()); std::fclose(f);
    Studio44::studiohdr_t header;
    assert(Studio44::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header));
    Mdl44Skeleton::Skeleton skeleton; assert(Mdl44Skeleton::Parse(bytes.data(),bytes.size(),skeleton));
    assert(header.numbones>0 && static_cast<size_t>(header.numbones)==skeleton.bones.size());
    for (int i=0;i<header.numbones;++i)
    {
        Studio44::bone_t bone; const char *name=NULL,*surface=NULL;
        assert(Studio44::Bone(bytes.data(),bytes.size(),header,i,bone,name,surface));
        const Mdl44Skeleton::Bone &old=skeleton.bones[i];
        assert(old.name==name && surface);
        assert(old.Parent()==bone.parent);
        int flags=0; assert(old.ReadFlags(flags) && flags==bone.flags);
        float position[3],quaternion[4],rotation[3];
        assert(old.ReadBindPose(position,quaternion) && !std::memcmp(position,bone.position,sizeof(position)) && !std::memcmp(quaternion,bone.quaternion,sizeof(quaternion)));
        assert(old.ReadRotation(rotation) && !std::memcmp(rotation,bone.rotation,sizeof(rotation)));
        float scale[3],alignment[4];
        assert(old.ReadScale(false,scale) && !std::memcmp(scale,bone.positionScale,sizeof(scale)));
        assert(old.ReadScale(true,scale) && !std::memcmp(scale,bone.rotationScale,sizeof(scale)));
        assert(old.ReadAlignment(alignment) && !std::memcmp(alignment,bone.alignment,sizeof(alignment)));
        float matrix[3][4]; assert(old.poseToBone.Read(matrix));
        assert(!std::memcmp(matrix,bone.poseToBone,sizeof(bone.poseToBone)));
        assert(old.poseToBone.data==bytes.data()+header.boneindex+i*sizeof(Studio44::bone_t)+96);
    }
    Studio44::bone_t out={}; out.parent=1234; const char *name="unchanged",*surface="unchanged";
    assert(!Studio44::Bone(bytes.data(),bytes.size(),header,-1,out,name,surface));
    assert(out.parent==1234 && !std::strcmp(name,"unchanged") && !std::strcmp(surface,"unchanged"));
    assert(!Studio44::Bone(bytes.data(),bytes.size(),header,header.numbones,out,name,surface));
    Studio44::studiohdr_t invalid=header; invalid.boneindex=header.length;
    assert(!Studio44::Bone(bytes.data(),bytes.size(),invalid,0,out,name,surface));
    invalid=header; invalid.numbones=129;
    assert(!Studio44::Bone(bytes.data(),bytes.size(),invalid,0,out,name,surface));
    std::vector<unsigned char> corrupt=bytes;
    const int32_t badParent=0;
    std::memcpy(corrupt.data()+header.boneindex+4,&badParent,sizeof(badParent));
    assert(!Studio44::Bone(corrupt.data(),corrupt.size(),header,0,out,name,surface));
    const int32_t badOffset=INT32_MAX;
    corrupt=bytes; std::memcpy(corrupt.data()+header.boneindex,&badOffset,sizeof(badOffset));
    assert(!Studio44::Bone(corrupt.data(),corrupt.size(),header,0,out,name,surface));
    assert(out.parent==1234 && !std::strcmp(name,"unchanged") && !std::strcmp(surface,"unchanged"));
}
