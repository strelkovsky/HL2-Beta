#include "../mdl44_pose.h"
#include <cassert>
#include <cmath>
#include <cstdio>
static Mdl44Animation::LocalPose Pose(float x,float y,float a)
{ Mdl44Animation::LocalPose p={}; p.position[0]=x; p.position[1]=y; p.rotation[2]=std::sin(a/2); p.rotation[3]=std::cos(a/2); return p; }
int main()
{
    Mdl44Skeleton::Skeleton sk; sk.bones.resize(3); Studio44::bone_t records[3]={};
    records[0].parent=-1; records[1].parent=0; records[2].parent=1;
    for (int i=0;i<3;++i) {
        sk.bones[i].record=reinterpret_cast<const unsigned char *>(&records[i]);
        sk.bones[i].poseToBone.data=reinterpret_cast<const unsigned char *>(records[i].poseToBone);
        for (int j=0;j<3;++j) records[i].poseToBone[j][j]=1;
    }
    std::vector<Mdl44Animation::LocalPose> pose; pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,1,0)); pose.push_back(Pose(1,-1,0));
    std::vector<Mdl44Animation::LocalPose> sampled=pose; sampled[0]=Pose(0,0,1.0f); sampled[2]=Pose(1,-1,1.0f);
    std::vector<int> map={0,1,2}; std::vector<float> weights={1,0,1};
    assert(Mdl44Pose::BlendWorld(sk,map,weights,sampled,0.5f,pose));
    std::vector<Mdl44Animation::LocalPose> world; assert(Mdl44Pose::WorldRotations(sk,pose,world));
    // The unweighted child follows its parent; the weighted grandchild is blended in model space.
    assert(std::fabs(world[0].rotation[2]-std::sin(.25f))<.001f);
    assert(std::fabs(world[2].rotation[2]-std::sin(.5f))<.001f);
    pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,1,0)); pose.push_back(Pose(1,-1,0));
    Mdl44IK::Chain chain; chain.links.resize(3); for(int i=0;i<3;++i) chain.links[i].bone=i;
    std::vector<Mdl44IK::Chain> chains(1,chain); std::vector<int> chainMap(1,0);
    Mdl44Pose::Source src={}; src.masterSkeleton=&sk; src.masterIKChains=&chains; src.masterIKChainMap=&chainMap;
    Mdl44Sequence::Sequence seq={}; Mdl44Sequence::IKLock lock={}; lock.chain=0; lock.positionWeight=1; lock.localRotationWeight=0;
    unsigned char lockBytes[32]={};
    const auto writeLock=[&]() { std::memcpy(lockBytes,&lock.chain,4); std::memcpy(lockBytes+4,&lock.positionWeight,4);
        std::memcpy(lockBytes+8,&lock.localRotationWeight,4); std::memcpy(lockBytes+12,&lock.flags,4); };
    writeLock(); seq.ikLocks=Mdl44Sequence::IKLockTable(lockBytes,1); std::vector<Mdl44Pose::SequenceLockTarget> locks;
    assert(Mdl44Pose::CaptureSequenceLocks(src,seq,pose,locks) && locks.size()==1);
    pose[0]=Pose(0,0,.25f);
    assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
    std::vector<Mdl44Binding::Matrix> skin,bones; assert(Mdl44Binding::BuildSkinMatrices(sk,pose,skin,&bones));
    assert(std::fabs(bones[2].m[0][3]-locks[0].target.m[0][3])<.01f);
    assert(std::fabs(bones[2].m[1][3]-locks[0].target.m[1][3])<.01f);
    float q[4]; assert(Mdl44Pose::MatrixQuaternion(bones[2],q)); assert(std::fabs(q[3]-1)<.01f);
    // A fully local-rotation-weighted lock keeps the animated local rotation.
    lock.localRotationWeight=1; writeLock(); locks.clear();
    pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,1,0)); pose.push_back(Pose(1,-1,0));
    assert(Mdl44Pose::CaptureSequenceLocks(src,seq,pose,locks));
    pose[0]=Pose(0,0,.25f); pose[2]=Pose(1,-1,.3f);
    assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
    assert(std::fabs(pose[2].rotation[2]-std::sin(.15f))<.001f);
    // Lock captures the knee direction before the sequence changes the thigh.
    chains[0].links[0].kneeDirection[1]=1; locks.clear();
    pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,1,0)); pose.push_back(Pose(1,-1,0));
    assert(Mdl44Pose::CaptureSequenceLocks(src,seq,pose,locks));
    assert(locks[0].hasKneeDirection && std::fabs(locks[0].kneeDirection.y-1)<.001f);
    pose[0]=Pose(0,0,.25f); assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
    // Selective lock-chain matrices must match the full skeleton path.
    std::vector<int> selectedTargets; selectedTargets.push_back(2);
    std::vector<Mdl44Binding::Matrix> selected,fullSkin,fullWorld;
    assert(Mdl44Pose::BuildLockWorld(sk,pose,selectedTargets,selected));
    assert(Mdl44Binding::BuildSkinMatrices(sk,pose,fullSkin,&fullWorld));
    for(int i=0;i<3;++i) for(int r=0;r<3;++r) for(int c=0;c<4;++c)
        assert(std::fabs(selected[i].m[r][c]-fullWorld[i].m[r][c])<0.00001f);
    // Global locks use root chain indices and bracket the entire autoplay pass.
    lock.localRotationWeight=0; writeLock(); locks.clear();
    pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,1,0)); pose.push_back(Pose(1,-1,0));
    assert(Mdl44Pose::CaptureAutoplayLocks(sk,chains,seq.ikLocks,pose,locks) && locks.size()==1);
    pose[0]=Pose(0,0,.25f); assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
    assert(Mdl44Binding::BuildSkinMatrices(sk,pose,skin,&bones));
    assert(std::fabs(bones[2].m[0][3]-locks[0].target.m[0][3])<.01f);
    assert(std::fabs(bones[2].m[1][3]-locks[0].target.m[1][3])<.01f);
    // A perfectly straight chain without a preferred knee direction cannot
    // solve position, but SE2007 still restores the end orientation.
    chains[0].links[0].kneeDirection[1]=0; locks.clear();
    lock.localRotationWeight=0; writeLock();
    pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,0,0)); pose.push_back(Pose(1,0,0));
    assert(Mdl44Pose::CaptureAutoplayLocks(sk,chains,seq.ikLocks,pose,locks));
    assert(locks.size()==1 && !locks[0].hasKneeDirection);
    pose[2]=Pose(1,0,.6f);
    assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
    assert(std::fabs(pose[2].rotation[2])<.0001f && std::fabs(pose[2].rotation[3]-1.0f)<.0001f);
    for (int step=1;step<=2;++step)
    {
        lock.localRotationWeight=step==1 ? .25f : 1.0f; writeLock(); locks.clear();
        pose.clear(); pose.push_back(Pose(0,0,0)); pose.push_back(Pose(1,0,0)); pose.push_back(Pose(1,0,0));
        assert(Mdl44Pose::CaptureAutoplayLocks(sk,chains,seq.ikLocks,pose,locks));
        pose[2]=Pose(1,0,.6f); assert(Mdl44Pose::SolveSequenceLocks(src,locks,pose));
        const float expected=step==1 ? .15f : .6f;
        assert(std::fabs(pose[2].rotation[2]-std::sin(expected/2))<.0001f);
    }
    std::puts("MDL 44 world-space blending and sequence IK locks passed");
}
