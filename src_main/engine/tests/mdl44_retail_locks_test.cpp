#include "../mdl44_group_source.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
static std::vector<unsigned char> Read(const char *p) { std::ifstream f(p,std::ios::binary); return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>()); }
int main(int argc,char **argv)
{
 if(argc!=3) return 2;
 std::vector<unsigned char> mdl=Read(argv[1]),ani=Read(argv[2]); StudioVirtual::Group group;
 assert(Mdl44Skeleton::Parse(mdl.data(),mdl.size(),group.skeleton));
 assert(Mdl44Animation::Parse(mdl.data(),mdl.size(),group.animations));
 assert(Mdl44Sequence::Parse(mdl.data(),mdl.size(),group.sequences));
 assert(Mdl44IK::Parse(mdl.data(),mdl.size(),group.ikChains));
 assert(Mdl44Sequence::MapBones(group.skeleton,group.skeleton,group.masterBone));
 assert(Mdl44Blend::ParseParameters(mdl.data(),mdl.size(),group.poseDescriptions));
 group.masterIKChain.resize(group.ikChains.size()); for(size_t i=0;i<group.ikChains.size();++i) group.masterIKChain[i]=static_cast<int>(i);
 const Mdl44Sequence::Sequence *seq=Mdl44Sequence::Find(group.sequences,"idle_noise"); assert(seq && seq->ikLocks.size()==2);
 std::shared_ptr<StudioModelBuffer> modelBuffer(new StudioModelBuffer); assert(modelBuffer->Assign(mdl.data(),mdl.size()));
 Mdl44GroupSource groupSource; groupSource.buffer=modelBuffer; groupSource.animationBuffer.reset(new std::vector<unsigned char>(ani));
 std::vector<float> params(group.poseDescriptions.size(),.5f);
 Mdl44Pose::Source src=groupSource.PoseSource(group,params); src.masterSkeleton=&group.skeleton;
 src.masterIKChains=&group.ikChains; src.masterIKChainMap=&group.masterIKChain;
 std::vector<Mdl44Animation::LocalPose> pose(group.skeleton.bones.size());
 for(size_t i=0;i<pose.size();++i) { std::memcpy(pose[i].position,group.skeleton.bones[i].position,sizeof(pose[i].position)); std::memcpy(pose[i].rotation,group.skeleton.bones[i].quaternion,sizeof(pose[i].rotation)); }
 std::vector<Mdl44Pose::SequenceLockTarget> locks;
 assert(Mdl44Pose::CaptureSequenceLocks(src,*seq,pose,locks) && locks.size()==2);
 assert(locks[0].hasKneeDirection && locks[1].hasKneeDirection);
 assert(Mdl44Pose::Accumulate(src,seq-&group.sequences.sequences[0],.35f,1,pose));
 std::vector<Mdl44Binding::Matrix> skin,bones; assert(Mdl44Binding::BuildSkinMatrices(group.skeleton,pose,skin,&bones));
 // Reject corrupt sequence-relative lock tables without replacing parsed data.
 std::vector<unsigned char> broken=mdl; const int32_t sequenceStart=Mdl44Skeleton::ReadI32(broken.data(),192);
 const size_t lockCountOffset=static_cast<size_t>(sequenceStart)+(seq-&group.sequences.sequences[0])*212+164;
 const int32_t invalid=0x7fffffff; std::memcpy(broken.data()+lockCountOffset,&invalid,sizeof(invalid));
 Mdl44Sequence::Data unchanged=group.sequences; assert(!Mdl44Sequence::Parse(broken.data(),broken.size(),unchanged));
 assert(unchanged.sequences.size()==group.sequences.sequences.size());
 broken=mdl; const size_t seqAt=static_cast<size_t>(sequenceStart)+(seq-&group.sequences.sequences[0])*212;
 const int32_t lockOffset=Mdl44Skeleton::ReadI32(mdl.data(),seqAt+168);
 const float invalidWeight=std::numeric_limits<float>::quiet_NaN();
 std::memcpy(broken.data()+seqAt+static_cast<size_t>(lockOffset)+4,&invalidWeight,sizeof(invalidWeight));
 assert(!Mdl44Sequence::Parse(broken.data(),broken.size(),unchanged));
 std::printf("retail idle_noise: %u IK locks, %u bones\n",unsigned(seq->ikLocks.size()),unsigned(bones.size()));
}
