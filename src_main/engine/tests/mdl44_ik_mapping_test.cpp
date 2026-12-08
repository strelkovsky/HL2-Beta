// Standalone: root male.mdl, male_shared.mdl, root female.mdl, female_shared.mdl
#include "../mdl44_ik_mapping.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

static std::vector<unsigned char> Read(const char *path)
{
    std::ifstream file(path,std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
}
static void Check(const char *rootPath,const char *groupPath)
{
    const std::vector<unsigned char> root=Read(rootPath), local=Read(groupPath);
    Mdl44Skeleton::Skeleton rootSkeleton, localSkeleton;
    std::vector<Mdl44IK::Chain> rootChains;
    StudioVirtual::Group group={};
    assert(Mdl44Skeleton::Parse(root.data(),root.size(),rootSkeleton));
    assert(Mdl44Skeleton::Parse(local.data(),local.size(),localSkeleton));
    assert(Mdl44IK::Parse(root.data(),root.size(),rootChains));
    assert(Mdl44IK::Parse(local.data(),local.size(),group.ikChains));
    assert(Mdl44Sequence::MapBones(rootSkeleton.bones,localSkeleton.bones,group.masterBone));
    Mdl44Animation::Animations rootAnimations, localAnimations;
    Mdl44Sequence::Data rootSequences, localSequences;
    assert(Mdl44Animation::Parse(root.data(),root.size(),rootAnimations));
    assert(Mdl44Animation::Parse(local.data(),local.size(),localAnimations));
    assert(Mdl44Sequence::Parse(root.data(),root.size(),rootSequences));
    assert(Mdl44Sequence::Parse(local.data(),local.size(),localSequences));
    StudioVirtual::Model model;
    assert(model.Append("root",rootSkeleton.bones,rootAnimations,rootSequences,NULL,NULL,&rootChains));
    assert(model.Append("group",localSkeleton.bones,localAnimations,localSequences,NULL,NULL,&group.ikChains));
    assert(model.Groups().size()==2 && model.Groups()[1].ikValid && model.Groups()[1].masterIKChain.size()==4);
    for (int i=0;i<4;++i) assert(model.Groups()[1].masterIKChain[i]==i);
    group.ikValid=true;
    Mdl44IK::MapChains(rootChains,group.ikChains,group.masterBone,group.masterIKChain);
    assert(group.masterIKChain.size()==4);
    for (int i=0;i<4;++i) assert(group.masterIKChain[i]==i);

    Mdl44Animation::Animations animations;
    assert(Mdl44Animation::Parse(local.data(),local.size(),animations));
    std::vector<Mdl44IK::Rule> rules;
    assert(Mdl44IK::ParseRules(local.data(),local.size(),NULL,0,animations.clips[0],rules));
    Mdl44IK::Rule result={};
    assert(Mdl44IK::MapRule(group,rules[0],result));
    assert(result.chain==rules[0].chain && result.slot==rules[0].slot);

    // Reordering a valid included model's chains must not silently swap feet.
    std::swap(group.ikChains[2],group.ikChains[3]);
    Mdl44IK::MapChains(rootChains,group.ikChains,group.masterBone,group.masterIKChain);
    assert(group.masterIKChain[2]==3 && group.masterIKChain[3]==2);
    Mdl44IK::Rule localRule=rules[0]; localRule.chain=2; localRule.slot=7; localRule.bone=-1;
    assert(Mdl44IK::MapRule(group,localRule,result));
    assert(result.chain==3 && result.slot==7 && result.bone==-1);
    group.ikChains[2].links[0].bone=-1;
    Mdl44IK::MapChains(rootChains,group.ikChains,group.masterBone,group.masterIKChain);
    assert(!Mdl44IK::MapRule(group,localRule,result));
    assert(result.chain==3 && result.slot==7); // failure leaves output unchanged
}
int main(int argc,char **argv)
{
    if (argc!=5) return 2;
    Check(argv[1],argv[2]); Check(argv[3],argv[4]);
    std::puts("MDL 44 IK group mapping: retail and reordered chains passed");
}
