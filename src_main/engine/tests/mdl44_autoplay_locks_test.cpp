#include "../mdl44_virtual.h"
#include "../mdl44_pose.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
static std::vector<unsigned char> Read(const char *p) { std::ifstream f(p,std::ios::binary); return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),{}); }
static bool Load(const std::vector<unsigned char> &bytes,StudioVirtual::Model &model,const char *name)
{
 Mdl44Skeleton::Skeleton sk; Mdl44Animation::Animations an; Mdl44Sequence::Data seq; std::vector<Mdl44IK::Chain> chains;
 std::vector<Mdl44Sequence::IKLock> locks; std::vector<Mdl44Blend::PoseParameter> params; std::vector<StudioVirtual::Attachment> attachments;
 return Mdl44Skeleton::Parse(bytes.data(),bytes.size(),sk) && Mdl44Animation::Parse(bytes.data(),bytes.size(),an) &&
  Mdl44Sequence::Parse(bytes.data(),bytes.size(),seq) && Mdl44IK::Parse(bytes.data(),bytes.size(),chains) &&
  Mdl44Blend::ParseParameters(bytes.data(),bytes.size(),params) && Mdl44Virtual::ReadAttachments(bytes.data(),bytes.size(),attachments) &&
  Mdl44Virtual::ReadAutoplayLocks(bytes.data(),bytes.size(),locks) && model.Append(name,sk,an,seq,&params,&attachments,&chains,&locks);
}
int main(int argc,char **argv)
{
 if(argc!=3) return 2;
 std::vector<unsigned char> root=Read(argv[1]),included=Read(argv[2]);
 std::vector<Mdl44Sequence::IKLock> locks,shared;
 assert(Mdl44Virtual::ReadAutoplayLocks(root.data(),root.size(),locks) && locks.size()==2);
 assert(Mdl44Virtual::ReadAutoplayLocks(included.data(),included.size(),shared) && shared.size()==4);
 assert(locks[0].chain==2 && locks[1].chain==3);
 StudioVirtual::Model model; assert(Load(root,model,"root")); assert(Load(included,model,"shared"));
 assert(model.AutoplayLocks().size()==2);
 // SE2007 only deduplicates against earlier groups, not within a group.
 StudioVirtual::Model localDuplicates; assert(Load(included,localDuplicates,"shared-first"));
 assert(localDuplicates.AutoplayLocks().size()==4);
 assert(Load(root,localDuplicates,"root-second") && localDuplicates.AutoplayLocks().size()==4);
 const StudioVirtual::Group &group=model.Groups()[0];
 std::vector<Mdl44Animation::LocalPose> pose(group.skeleton.bones.size());
 for(size_t i=0;i<pose.size();++i) { std::memcpy(pose[i].position,group.skeleton.bones[i].position,sizeof(pose[i].position)); std::memcpy(pose[i].rotation,group.skeleton.bones[i].quaternion,sizeof(pose[i].rotation)); }
 std::vector<Mdl44Pose::SequenceLockTarget> targets;
 assert(Mdl44Pose::CaptureAutoplayLocks(group.skeleton,group.ikChains,model.AutoplayLocks(),pose,targets) && targets.size()==2);
 assert(targets[0].hasKneeDirection && targets[1].hasKneeDirection);
 std::vector<unsigned char> broken=root; int32_t invalid=0x7fffffff; std::memcpy(broken.data()+320,&invalid,4);
 assert(!Mdl44Virtual::ReadAutoplayLocks(broken.data(),broken.size(),locks) && locks.size()==2);
 broken=root; int32_t start=Mdl44Skeleton::ReadI32(broken.data(),324); const float nan=std::numeric_limits<float>::quiet_NaN();
 std::memcpy(broken.data()+start+4,&nan,4); assert(!Mdl44Virtual::ReadAutoplayLocks(broken.data(),broken.size(),locks) && locks.size()==2);
 std::puts("retail autoplay IK locks: root and included groups validated");
}
