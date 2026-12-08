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
 // An included sequence can replace a forward declaration and change autoplay.
 Mdl44Skeleton::Skeleton sk; Mdl44Skeleton::Bone bone={}; bone.name="root"; bone.parent=-1; sk.bones.push_back(bone);
 Mdl44Animation::Animations still,moving; Mdl44Animation::Descriptor clip={}; clip.name="idle"; clip.frames=1; clip.fps=1; still.clips.push_back(clip);
 clip.frames=5; moving.clips.push_back(clip);
 const unsigned char animationIndex[3]={255,0,0}; // Deliberately unaligned 16-bit index.
 Mdl44Sequence::Data declaration,replacement; Mdl44Sequence::Sequence seq={}; seq.label="test"; seq.flags=0x0808; seq.animations=Mdl44Sequence::AnimationIndices(animationIndex+1,1); declaration.sequences.push_back(seq);
 seq.flags=0x0008; replacement.sequences.push_back(seq);
 StudioVirtual::Model overrideModel; assert(overrideModel.Append("root",sk,still,declaration));
 assert(overrideModel.AutoplaySequences().size()==1 && overrideModel.AutoplayDynamic()[0]==0);
 assert(overrideModel.Append("child",sk,moving,replacement));
 assert(overrideModel.AutoplaySequences().size()==1 && overrideModel.AutoplayDynamic()[0]==1);
 replacement.sequences[0].flags=0; StudioVirtual::Model removed;
 assert(removed.Append("root",sk,still,declaration) && removed.AutoplaySequences().size()==1);
 assert(removed.Append("child",sk,moving,replacement) && removed.AutoplaySequences().empty() && removed.AutoplayDynamic().empty());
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
