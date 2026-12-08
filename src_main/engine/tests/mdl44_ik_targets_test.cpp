// Standalone: <retail male_01.mdl> <retail male_shared.mdl> <male_shared.ani>
#include "../mdl44_ik_targets.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

static std::vector<unsigned char> Read(const char *path)
{
    std::ifstream file(path,std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
}
int main(int argc,char **argv)
{
    if (argc!=4) return 2;
    const std::vector<unsigned char> root=Read(argv[1]), mdl=Read(argv[2]), ani=Read(argv[3]);
    Mdl44Skeleton::Skeleton master;
    StudioVirtual::Group group={}; std::vector<Mdl44IK::Chain> rootChains;
    assert(Mdl44Skeleton::Parse(root.data(),root.size(),master));
    assert(Mdl44Skeleton::Parse(mdl.data(),mdl.size(),group.skeleton));
    assert(Mdl44IK::Parse(root.data(),root.size(),rootChains));
    assert(Mdl44IK::Parse(mdl.data(),mdl.size(),group.ikChains));
    assert(Mdl44Sequence::MapBones(master.bones,group.skeleton.bones,group.masterBone));
    group.ikValid=true;
    Mdl44IK::MapChains(rootChains,group.ikChains,group.masterBone,group.masterIKChain);
    assert(Mdl44Animation::Parse(mdl.data(),mdl.size(),group.animations));
    assert(Mdl44Sequence::Parse(mdl.data(),mdl.size(),group.sequences));
    const Mdl44Sequence::Sequence *seq=Mdl44Sequence::Find(group.sequences,"idle_subtle");
    assert(seq && seq->ikRuleCount==4);
    Mdl44Blend::Weights weights={}; weights.weight[0]=1;
    std::vector<Mdl44IK::Target> targets;
    assert(Mdl44IK::CollectSequenceTargets(mdl.data(),mdl.size(),NULL,0,group,*seq,weights,0.5f,targets));
    assert(targets.size()==4 && targets[0].type==Mdl44IK::Ground && targets[0].chain==3);
    assert(targets[1].type==Mdl44IK::Ground && targets[1].chain==2);
    assert(std::fabs(targets[0].weight-1.0f)<0.0001f && targets[0].height==20.0f);
    assert(std::fabs(targets[0].error.position[0]-(-3.277f))<0.002f);
    assert(targets[2].type==Mdl44IK::Release && targets[3].type==Mdl44IK::Release);
    const std::vector<Mdl44IK::Target> saved=targets;
    weights.weight[0]=0.5f; weights.weight[1]=0.5f; weights.animation[1]=0;
    assert(Mdl44IK::CollectSequenceTargets(mdl.data(),mdl.size(),NULL,0,group,*seq,weights,0.5f,targets));
    assert(targets.size()==4 && std::fabs(targets[0].error.position[0]-saved[0].error.position[0])<0.0001f);
    weights.animation[1]=static_cast<unsigned>(seq->animations.size());
    assert(!Mdl44IK::CollectSequenceTargets(mdl.data(),mdl.size(),NULL,0,group,*seq,weights,0.5f,targets));
    assert(targets.size()==4 && targets[0].chain==3);
    // Blend two distinct retail clips with compatible rule layouts.
    Mdl44Sequence::Sequence mixed=*seq;
    const unsigned char mixedIndices[4]={0,0,1,0};
    mixed.animations=Mdl44Sequence::AnimationIndices(mixedIndices,2);
    weights.animation[0]=0; weights.animation[1]=1; weights.weight[0]=weights.weight[1]=0.5f;
    assert(Mdl44IK::CollectSequenceTargets(mdl.data(),mdl.size(),ani.data(),ani.size(),group,mixed,weights,0.5f,targets));
    assert(!targets.empty() && targets[0].chain==3 && targets[0].type==Mdl44IK::Ground);
    std::puts("MDL 44 sequence IK targets: retail and blend validation passed");
}
