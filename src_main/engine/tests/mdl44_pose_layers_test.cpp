#include "../mdl44_pose.h"
#include <cassert>
#include <cstdio>
static bool Sample(const Mdl44Pose::Source &,size_t seq,float,const float *,size_t,std::vector<Mdl44Animation::LocalPose> &out)
{
    Mdl44Animation::LocalPose p={}; p.position[0]=seq ? 20 : 10; p.rotation[3]=1;
    out.assign(1,p); return true;
}
int main()
{
    unsigned char data=0; Mdl44Skeleton::Skeleton skeleton; skeleton.bones.resize(1);
    Mdl44Animation::Animations animations; animations.clips.resize(2); animations.clips[0].flags=0;
    Mdl44Sequence::Data seqs; seqs.sequences.resize(2);
    for (int i=0;i<2;++i) { seqs.sequences[i].flags=0; seqs.sequences[i].animations.assign(2,0); seqs.sequences[i].boneWeights.assign(1,1); }
    Mdl44Sequence::Layer layer={}; layer.validTiming=true; layer.sequence=1; layer.flags=0x1000;
    layer.start=0; layer.peak=.5f; layer.tail=.5f; layer.end=1;
    seqs.sequences[0].flags=0x0200; seqs.sequences[0].layers.push_back(layer);
    std::vector<int> mapping(1,0); float parameter=.25f;
    std::vector<Mdl44Blend::PoseParameter> descriptions(1); descriptions[0].start=-1; descriptions[0].end=1;
    Mdl44Pose::Source src={&data,NULL,1,0,&skeleton,&animations,&seqs,&mapping,&parameter,1,&Sample,&descriptions};
    Mdl44Animation::LocalPose bind={}; bind.rotation[3]=1;
    std::vector<Mdl44Animation::LocalPose> result(1,bind);
    assert(Mdl44Pose::Accumulate(src,0,.25f,.5f,result));
    assert(std::fabs(result[0].position[0]-7.5f)<0.001f);
    seqs.sequences[0].flags=0; seqs.sequences[0].layers[0].flags=0x4000;
    seqs.sequences[0].layers[0].pose=0; seqs.sequences[0].layers[0].start=-1;
    seqs.sequences[0].layers[0].peak=0; seqs.sequences[0].layers[0].tail=0; seqs.sequences[0].layers[0].end=1;
    result.assign(1,bind); assert(Mdl44Pose::Accumulate(src,0,.25f,1,result));
    assert(std::fabs(result[0].position[0]-15)<0.001f);
    float childCycle,childWeight;
    assert(Mdl44Sequence::LayerTiming(seqs.sequences[0].layers[0],.25f,1,-.5f,false,childCycle,childWeight));
    assert(std::fabs(childWeight-.5f)<0.001f && std::fabs(childCycle-.25f)<0.001f);
    std::puts("MDL 44 local and pose-parameter layers passed");
}
