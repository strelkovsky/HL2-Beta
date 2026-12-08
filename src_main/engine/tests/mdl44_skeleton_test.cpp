// Standalone: mdl44_skeleton_test <retail gman_high.mdl>
#include "../mdl44_skeleton.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

static void WriteI32(std::vector<unsigned char> &data, size_t offset, int32_t value)
{ std::memcpy(data.data() + offset, &value, sizeof(value)); }

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Mdl44Skeleton::Skeleton result;
    assert(Mdl44Skeleton::Parse(data.data(), data.size(), result));
    assert(result.bones.size() == 70);
    Studio44::studiohdr_t sourceHeader={};
    assert(Studio44::ReadHeader(data.data(),data.size(),sizeof(sourceHeader),sourceHeader));
    assert(result.bones.records==data.data()+sourceHeader.boneindex);
    assert(result.bones.stride==sizeof(Studio44::bone_t));
    Studio44::BoneTable direct;
    assert(Studio44::ReadBoneTable(data.data(),data.size(),direct));
    assert(direct.records==result.bones.records && direct.size()==result.bones.size());
    const unsigned char *originalRecords=direct.records;
    assert(!Studio44::ReadBoneTable(data.data(),data.size()-1,direct));
    assert(direct.records==originalRecords && direct.size()==result.bones.size());
    assert(!result.bones[result.bones.size()].record);
    std::vector<unsigned char> unaligned(data.size()+1);
    std::memcpy(unaligned.data()+1,data.data(),data.size());
    Mdl44Skeleton::Skeleton unalignedSkeleton;
    assert(Mdl44Skeleton::Parse(unaligned.data()+1,data.size(),unalignedSkeleton));
    assert(unalignedSkeleton.bones[6].Parent()==5 && !std::strcmp(unalignedSkeleton.bones[6].Name(),"ValveBiped.Bip01_Head1"));
    float alignedMatrix[3][4],unalignedMatrix[3][4];
    assert(result.bones[6].ReadPoseToBone(alignedMatrix) && unalignedSkeleton.bones[6].ReadPoseToBone(unalignedMatrix));
    assert(!std::memcmp(alignedMatrix,unalignedMatrix,sizeof(alignedMatrix)));
    std::shared_ptr<StudioModelBuffer> pinned(new StudioModelBuffer); assert(pinned->Assign(data.data(),data.size()));
    std::weak_ptr<StudioModelBuffer> lifetime=pinned; Mdl44Skeleton::Skeleton owned;
    assert(Mdl44Skeleton::Parse(pinned->Data(),pinned->Size(),owned,pinned));
    assert(!Mdl44Skeleton::Parse(data.data(),data.size(),owned,pinned) && owned.bones.size()==70);
    Mdl44Skeleton::Skeleton copy=owned; pinned.reset(); owned=Mdl44Skeleton::Skeleton();
    assert(!lifetime.expired() && !std::strcmp(copy.bones[0].Name(),"ValveBiped.Bip01_Pelvis"));
    const uintptr_t base=reinterpret_cast<uintptr_t>(copy.owner->Data()), name=reinterpret_cast<uintptr_t>(copy.bones[0].Name());
    assert(name>=base && name-base<copy.owner->Size());
    float pinnedMatrix[3][4]; assert(copy.bones[0].ReadPoseToBone(pinnedMatrix));
    assert(copy.bones[0].record>=copy.owner->Data() &&
           copy.bones[0].record+sizeof(Studio44::bone_t)<=copy.owner->Data()+copy.owner->Size());
    copy=Mdl44Skeleton::Skeleton(); assert(lifetime.expired());
    assert(!std::strcmp(result.bones[0].Name(),"ValveBiped.Bip01_Pelvis"));
    assert(result.bones[0].Parent() == -1);
    assert(!std::strcmp(result.bones[1].Name(),"ValveBiped.Bip01_Spine"));
    assert(result.bones[1].Parent() == 0);
    assert(!std::strcmp(result.bones[6].Name(),"ValveBiped.Bip01_Head1"));
    assert(result.bones[6].Parent() == 5);
    Studio44::studiohdr_t header={}; Studio44::bone_t rawBone={}; const char *rawName=NULL,*surface=NULL;
    assert(Studio44::ReadHeader(data.data(),data.size(),sizeof(header),header));
    assert(Studio44::Bone(data.data(),data.size(),header,6,rawBone,rawName,surface) && !std::strcmp(surface,"flesh"));
    assert(rawBone.contents == 1);

    const size_t boneOffset = Mdl44Skeleton::ReadU32(data.data(), 160);
    const Mdl44Skeleton::Skeleton original = result;
    assert(!Mdl44Skeleton::Parse(data.data(), data.size() - 1, result));
    assert(result.bones.size() == original.bones.size());
    std::vector<unsigned char> bad = data;
    WriteI32(bad, 160, 0x7fffffff);
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 176, 0x7fffffff);
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    assert(!std::strcmp(surface,"flesh"));
    bad = data; WriteI32(bad, boneOffset, 0x7fffffff);
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 4, 1); // 0 -> 1 -> 0
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 216 + 4, 70);
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, 4, 37);
    assert(!Mdl44Skeleton::Parse(bad.data(), bad.size(), result));
    std::printf("MDL 44 skeleton: %u bones; malformed inputs rejected\n", static_cast<unsigned>(result.bones.size()));
}
