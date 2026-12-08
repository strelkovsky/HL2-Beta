// Standalone: mdl44_skeleton_test <retail gman_high.mdl>
#include "../studio_model_data.h"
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
    Studio44::BoneTable result;
    assert(Studio44::ReadBoneTable(data.data(), data.size(), result));
    assert(result.size() == 70);
    Studio44::studiohdr_t sourceHeader={};
    assert(Studio44::ReadHeader(data.data(),data.size(),sizeof(sourceHeader),sourceHeader));
    assert(result.records==data.data()+sourceHeader.boneindex);
    assert(result.stride==sizeof(Studio44::bone_t));
    Studio44::BoneTable direct;
    assert(Studio44::ReadBoneTable(data.data(),data.size(),direct));
    assert(direct.records==result.records && direct.size()==result.size());
    const unsigned char *originalRecords=direct.records;
    assert(!Studio44::ReadBoneTable(data.data(),data.size()-1,direct));
    assert(direct.records==originalRecords && direct.size()==result.size());
    assert(!result[result.size()].record);
    std::vector<unsigned char> unaligned(data.size()+1);
    std::memcpy(unaligned.data()+1,data.data(),data.size());
    Studio44::BoneTable unalignedSkeleton;
    assert(Studio44::ReadBoneTable(unaligned.data()+1,data.size(),unalignedSkeleton));
    assert(unalignedSkeleton[6].Parent()==5 && !std::strcmp(unalignedSkeleton[6].Name(),"ValveBiped.Bip01_Head1"));
    float alignedMatrix[3][4],unalignedMatrix[3][4];
    assert(result[6].ReadPoseToBone(alignedMatrix) && unalignedSkeleton[6].ReadPoseToBone(unalignedMatrix));
    assert(!std::memcmp(alignedMatrix,unalignedMatrix,sizeof(alignedMatrix)));
    std::shared_ptr<StudioModelBuffer> pinned(new StudioModelBuffer); assert(pinned->Assign(data.data(),data.size()));
    std::weak_ptr<StudioModelBuffer> lifetime=pinned;
    StudioModelData owner(pinned), copy=owner; Studio44::BoneTable borrowed;
    assert(Studio44::ReadBoneTable(copy.bytes,copy.length,borrowed));
    pinned.reset(); owner=StudioModelData();
    assert(!lifetime.expired() && !std::strcmp(borrowed[0].Name(),"ValveBiped.Bip01_Pelvis"));
    const uintptr_t base=reinterpret_cast<uintptr_t>(copy.bytes), name=reinterpret_cast<uintptr_t>(borrowed[0].Name());
    assert(name>=base && name-base<copy.length);
    float pinnedMatrix[3][4]; assert(borrowed[0].ReadPoseToBone(pinnedMatrix));
    assert(borrowed[0].record>=copy.bytes && borrowed[0].record+sizeof(Studio44::bone_t)<=copy.bytes+copy.length);
    copy=StudioModelData(); assert(lifetime.expired());
    assert(!std::strcmp(result[0].Name(),"ValveBiped.Bip01_Pelvis"));
    assert(result[0].Parent() == -1);
    assert(!std::strcmp(result[1].Name(),"ValveBiped.Bip01_Spine"));
    assert(result[1].Parent() == 0);
    assert(!std::strcmp(result[6].Name(),"ValveBiped.Bip01_Head1"));
    assert(result[6].Parent() == 5);
    Studio44::studiohdr_t header={}; Studio44::bone_t rawBone={}; const char *rawName=NULL,*surface=NULL;
    assert(Studio44::ReadHeader(data.data(),data.size(),sizeof(header),header));
    assert(Studio44::Bone(data.data(),data.size(),header,6,rawBone,rawName,surface) && !std::strcmp(surface,"flesh"));
    assert(rawBone.contents == 1);

    const size_t boneOffset = Studio44::ReadU32(data.data(), 160);
    const Studio44::BoneTable original = result;
    assert(!Studio44::ReadBoneTable(data.data(), data.size() - 1, result));
    assert(result.size() == original.size());
    std::vector<unsigned char> bad = data;
    WriteI32(bad, 160, 0x7fffffff);
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 176, 0x7fffffff);
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    assert(!std::strcmp(surface,"flesh"));
    bad = data; WriteI32(bad, boneOffset, 0x7fffffff);
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 4, 1); // 0 -> 1 -> 0
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, boneOffset + 216 + 4, 70);
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    bad = data; WriteI32(bad, 4, 37);
    assert(!Studio44::ReadBoneTable(bad.data(), bad.size(), result));
    std::printf("MDL 44 skeleton: %u bones; malformed inputs rejected\n", static_cast<unsigned>(result.size()));
}
