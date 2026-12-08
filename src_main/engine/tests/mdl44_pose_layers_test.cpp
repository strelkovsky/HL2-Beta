#include "../mdl44_pose.h"
#include <cassert>
#include <cstdio>
static bool Sample(const Mdl44Pose::Source &,size_t seq,float,const float *,size_t,std::vector<Mdl44Animation::LocalPose> &out)
{
    Mdl44Animation::LocalPose p={}; p.position[0]=seq ? 20 : 10; p.rotation[3]=1;
    out.assign(1,p); return true;
}
static bool SampleIncluded(const Mdl44Pose::Source &,size_t,float,const float *,size_t,std::vector<Mdl44Animation::LocalPose> &out)
{
    Mdl44Animation::LocalPose p={}; p.position[0]=30; p.rotation[3]=1;
    out.assign(1,p); return true;
}
struct VirtualTest { Mdl44Pose::Source *included; int calls; bool reject; };
static int Resolve(void *opaque,int local)
{ VirtualTest &v=*static_cast<VirtualTest *>(opaque); return !v.reject && local==1 ? 7 : -1; }
static float PoseValue(void *,int sequence,int local)
{ assert(sequence==7 && local==0); return .5f; }
static int SameGroup(void *,int sequence) { return sequence==7 ? 1 : -1; }
static bool AccumulateIncluded(void *opaque,int sequence,float cycle,float weight,
                               std::vector<Mdl44Animation::LocalPose> &pose,unsigned int depth)
{
    VirtualTest &v=*static_cast<VirtualTest *>(opaque); assert(sequence==7 && depth==1); ++v.calls;
    return Mdl44Pose::Accumulate(*v.included,0,cycle,weight,pose,depth);
}
int main()
{
    unsigned char data=0; Mdl44Skeleton::Skeleton skeleton; skeleton.bones.resize(1);
    Studio44::bone_t boneRecord={}; skeleton.bones[0].record=reinterpret_cast<const unsigned char *>(&boneRecord);
    Mdl44Animation::Animations animations; animations.clips.resize(2); animations.clips[0].flags=0;
    Mdl44Sequence::Data seqs; seqs.sequences.resize(2);
    const unsigned char animationIndices[4]={0,0,0,0}; const float boneWeight=1.0f;
    for (int i=0;i<2;++i) { seqs.sequences[i].flags=0; seqs.sequences[i].animations=Mdl44Sequence::AnimationIndices(animationIndices,2); seqs.sequences[i].boneWeights=Mdl44Sequence::BoneWeights(reinterpret_cast<const unsigned char *>(&boneWeight),1); }
    Mdl44Sequence::Layer layer={}; layer.validTiming=true; layer.sequence=1; layer.flags=0x1000;
    layer.start=0; layer.peak=.5f; layer.tail=.5f; layer.end=1;
    unsigned char layerBytes[24]={};
    const auto writeLayer=[&]() {
        std::memcpy(layerBytes,&layer.sequence,2); std::memcpy(layerBytes+2,&layer.pose,2);
        std::memcpy(layerBytes+4,&layer.flags,4); std::memcpy(layerBytes+8,&layer.start,4);
        std::memcpy(layerBytes+12,&layer.peak,4); std::memcpy(layerBytes+16,&layer.tail,4); std::memcpy(layerBytes+20,&layer.end,4);
    };
    writeLayer(); seqs.sequences[0].flags=0x0200; seqs.sequences[0].layers=Mdl44Sequence::LayerTable(layerBytes,1);
    std::vector<int> mapping(1,0); float parameter=.25f;
    std::vector<Mdl44Blend::PoseParameter> descriptions(1); descriptions[0].start=-1; descriptions[0].end=1;
    Mdl44Pose::Source src={&data,NULL,1,0,&skeleton,&animations,&seqs,&mapping,&parameter,1,&Sample,&descriptions};
    Mdl44Animation::LocalPose bind={}; bind.rotation[3]=1;
    std::vector<Mdl44Animation::LocalPose> result(1,bind);
    assert(Mdl44Pose::Accumulate(src,0,.25f,.5f,result));
    assert(std::fabs(result[0].position[0]-7.5f)<0.001f);
    seqs.sequences[0].flags=0; layer.flags=0x4000;
    layer.pose=0; layer.start=-1; layer.peak=0; layer.tail=0; layer.end=1; writeLayer();
    result.assign(1,bind); assert(Mdl44Pose::Accumulate(src,0,.25f,1,result));
    assert(std::fabs(result[0].position[0]-15)<0.001f);
    float childCycle,childWeight;
    assert(Mdl44Sequence::LayerTiming(seqs.sequences[0].layers[0],.25f,1,-.5f,false,childCycle,childWeight));
    assert(std::fabs(childWeight-.5f)<0.001f && std::fabs(childCycle-.25f)<0.001f);
    // An included group overrides local layer 1. Its pose parameter is in
    // the child's group and must not be read from the parent's parameters.
    Mdl44Sequence::Data childSeqs; childSeqs.sequences.push_back(seqs.sequences[1]);
    Mdl44Pose::Source child=src; child.sequences=&childSeqs; child.sampleBlend=&SampleIncluded;
    VirtualTest virtualTest={&child,0,false};
    Mdl44Pose::LayerResolver resolver={&virtualTest,Resolve,PoseValue,AccumulateIncluded};
    src.layerResolver=&resolver; result.assign(1,bind);
    assert(Mdl44Pose::Accumulate(src,0,.25f,1,result) && virtualTest.calls==1);
    assert(std::fabs(result[0].position[0]-20)<0.001f);
    virtualTest.reject=true; result.assign(1,bind);
    assert(!Mdl44Pose::Accumulate(src,0,.25f,1,result) && result[0].position[0]==0);
    virtualTest.reject=false; virtualTest.calls=0;
    resolver.localIndex=SameGroup; result.assign(1,bind);
    assert(Mdl44Pose::Accumulate(src,0,.25f,1,result) && virtualTest.calls==0);
    assert(std::fabs(result[0].position[0]-15)<0.001f);
    resolver.localIndex=NULL;
    seqs.sequences[0].flags=0x0200; layer.flags=0x1000;
    layer.start=0; layer.peak=.5f; layer.tail=.5f; layer.end=1; writeLayer();
    result.assign(1,bind); assert(Mdl44Pose::Accumulate(src,0,.25f,.5f,result) && virtualTest.calls==1);
    assert(std::fabs(result[0].position[0]-10)<0.001f);
    std::puts("MDL 44 local and pose-parameter layers passed");
}
