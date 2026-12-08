// mdl44_group_source_test <model.mdl> <model.ani> <sequence>
#include "../mdl44_group_source.h"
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
    if(argc!=4) return 2;
    const std::vector<unsigned char> bytes=Read(argv[1]), ani=Read(argv[2]);
    StudioVirtual::Group group;
    assert(Mdl44Skeleton::Parse(bytes.data(),bytes.size(),group.skeleton));
    assert(Mdl44Animation::Parse(bytes.data(),bytes.size(),group.animations));
    assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),group.sequences));
    assert(Mdl44IK::Parse(bytes.data(),bytes.size(),group.ikChains));
    assert(Mdl44Blend::ParseParameters(bytes.data(),bytes.size(),group.poseDescriptions));
    assert(Mdl44Sequence::MapBones(group.skeleton,group.skeleton,group.masterBone));
    group.masterIKChain.resize(group.ikChains.size());
    for(size_t i=0;i<group.ikChains.size();++i) group.masterIKChain[i]=static_cast<int>(i);
    const Mdl44Sequence::Sequence *seq=Mdl44Sequence::Find(group.sequences,argv[3]);
    if(!seq) { std::fprintf(stderr,"missing sequence %s\n",argv[3]); return 3; }
    const size_t sequence=seq-&group.sequences.sequences[0];
    std::vector<float> local(32,0.0f);
    std::shared_ptr<StudioModelBuffer> buffer(new StudioModelBuffer);
    assert(buffer->Assign(bytes.data(),bytes.size()));
    std::shared_ptr<const std::vector<unsigned char> > sharedAni(new std::vector<unsigned char>(ani));
    Mdl44GroupSource emptyAni;
    emptyAni.animationBuffer.reset(new std::vector<unsigned char>);
    assert(!emptyAni.Data() && emptyAni.Size()==0 && !emptyAni.AnimationData() && emptyAni.AnimationSize()==0);
    Mdl44GroupSource borrowed; borrowed.buffer=buffer; borrowed.animationBuffer=sharedAni;
    std::shared_ptr<StudioModelBuffer> otherBuffer(new StudioModelBuffer);
    assert(otherBuffer->Assign(bytes.data(),bytes.size()));
    std::shared_ptr<const std::vector<unsigned char> > otherAni(new std::vector<unsigned char>(ani));
    Mdl44GroupSource owned; owned.buffer=otherBuffer; owned.animationBuffer=otherAni;
    Mdl44Pose::Source root=borrowed.PoseSource(group,local), included=owned.PoseSource(group,local);
    root.masterSkeleton=included.masterSkeleton=&group.skeleton;
    root.masterIKChains=included.masterIKChains=&group.ikChains;
    root.masterIKChainMap=included.masterIKChainMap=&group.masterIKChain;
    assert(root.mdl==buffer->Data() && root.mdlSize==buffer->Size());
    assert(included.mdl==otherBuffer->Data() && included.mdlSize==bytes.size());
    assert(root.ani==sharedAni->data() && root.aniSize==sharedAni->size());
    assert(included.ani==otherAni->data() && included.aniSize==otherAni->size());
    std::weak_ptr<StudioModelBuffer> lifetime=buffer;
    buffer.reset();
    assert(!lifetime.expired() && borrowed.Data()==root.mdl);
    std::vector<Mdl44Animation::LocalPose> bind(group.skeleton.bones.size());
    for(size_t i=0;i<bind.size();++i)
    {
        std::memcpy(bind[i].position,group.skeleton.bones[i].position,sizeof(bind[i].position));
        std::memcpy(bind[i].rotation,group.skeleton.bones[i].quaternion,sizeof(bind[i].rotation));
    }
    std::vector<Mdl44Animation::LocalPose> a=bind,b=bind;
    if(!Mdl44Pose::Accumulate(root,sequence,0.35f,1.0f,a) || !Mdl44Pose::Accumulate(included,sequence,0.35f,1.0f,b))
    { std::fprintf(stderr,"could not sample %s\n",argv[3]); return 4; }
    for(size_t i=0;i<a.size();++i)
    {
        for(int j=0;j<3;++j) assert(std::fabs(a[i].position[j]-b[i].position[j])<0.00001f);
        for(int j=0;j<4;++j) assert(std::fabs(a[i].rotation[j]-b[i].rotation[j])<0.00001f);
    }
    borrowed.buffer.reset();
    assert(lifetime.expired());
    std::printf("%s: two shared model buffers sampled %u bones\n",argv[3],unsigned(a.size()));
    return 0;
}
