#include "../mdl44_blend_pose.h"
#include <cassert>
#include <cmath>

static bool Sample(const Mdl44Pose::Source &, size_t, float, const float *, size_t,
                   std::vector<Mdl44Animation::LocalPose> &out)
{
    Mdl44Animation::LocalPose sample={};
    sample.rotation[2]=0.8660254038f; sample.rotation[3]=-0.5f;
    out.assign(1,sample); return true;
}

int main()
{
    unsigned char mdl=0;
    Mdl44Skeleton::Skeleton local,root; local.bones.resize(1); root.bones.resize(2);
    Studio44::bone_t localRecord={},rootRecords[2]={};
    local.bones[0].record=reinterpret_cast<const unsigned char *>(&localRecord);
    for (int i=0;i<2;++i) root.bones[i].record=reinterpret_cast<const unsigned char *>(&rootRecords[i]);
    Mdl44Animation::Animations animations; animations.clips.resize(1);
    Mdl44Sequence::Data sequences; sequences.sequences.resize(1);
    const unsigned char animationIndices[4]={0,0,0,0};
    sequences.sequences[0].animations=Mdl44Sequence::AnimationIndices(animationIndices,2);
    const float boneWeight=1.0f;
    sequences.sequences[0].boneWeights=Mdl44Sequence::BoneWeights(reinterpret_cast<const unsigned char *>(&boneWeight),1);
    std::vector<int> mapping(1,1);
    Mdl44Pose::Source source={}; source.mdl=&mdl; source.skeleton=&local;
    source.animations=&animations; source.sequences=&sequences; source.masterBone=&mapping;
    source.masterSkeleton=&root; source.sampleBlend=&Sample;
    Mdl44Animation::LocalPose initial={}; initial.rotation[3]=1;
    std::vector<Mdl44Animation::LocalPose> pose(2,initial);
    assert(Mdl44Pose::Accumulate(source,0,0.5f,0.5f,pose));
    assert(pose[1].rotation[2]<-0.49f && pose[1].rotation[3]>0.86f);
    // The flag belongs to the root bone after virtual-group remapping.
    rootRecords[1].flags=0x00100000;
    pose.assign(2,initial);
    assert(Mdl44Pose::Accumulate(source,0,0.5f,0.5f,pose));
    assert(pose[1].rotation[2]>0.86f && pose[1].rotation[3]>0.49f);
    assert(pose[0].rotation[3]==1);
    source.masterSkeleton=NULL; localRecord.flags=0x00100000;
    pose.assign(2,initial); assert(Mdl44Pose::Accumulate(source,0,0.5f,0.5f,pose));
    assert(pose[1].rotation[2]>0.86f);
    source.masterSkeleton=&root;
    mapping[0]=2; pose.assign(2,initial);
    assert(!Mdl44Pose::Accumulate(source,0,0.5f,0.5f,pose));
    assert(pose[0].rotation[3]==1 && pose[1].rotation[3]==1 && pose[1].rotation[2]==0);
    float result[4];
    const float p[4]={0,0,0,1}, q[4]={0,0,0,-1};
    assert(StudioBoneBlend::SlerpNoAlign(p,q,0.5f,result));
    for (int i=0;i<4;++i) assert(std::isfinite(result[i]));

    // Clip blends use normalized linear interpolation, not sequence slerp.
    mapping[0]=1; rootRecords[1].flags=0;
    std::vector<Mdl44Animation::LocalPose> a(1,initial), b(1), mixed;
    b[0].rotation[2]=0.8660254038f; b[0].rotation[3]=-0.5f;
    assert(Mdl44Blend::MixPoses(a,b,0.25f,source,mixed));
    const float alignedZ=-0.2165063509f, alignedW=0.875f;
    const float alignedNorm=std::sqrt(alignedZ*alignedZ+alignedW*alignedW);
    assert(std::fabs(std::fabs(mixed[0].rotation[2])-std::fabs(alignedZ/alignedNorm))<0.00001f);
    rootRecords[1].flags=0x00100000;
    assert(Mdl44Blend::MixPoses(a,b,0.25f,source,mixed));
    const float fixedZ=0.2165063509f, fixedW=0.625f;
    const float fixedNorm=std::sqrt(fixedZ*fixedZ+fixedW*fixedW);
    assert(std::fabs(mixed[0].rotation[2]-fixedZ/fixedNorm)<0.00001f);
    assert(std::fabs(mixed[0].rotation[3]-fixedW/fixedNorm)<0.00001f);
}
