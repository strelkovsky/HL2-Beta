// Local sequence and additive layer evaluation for MDL 44.
// Equations follow SE2007 SlerpBones, AddLocalLayers and AddSequenceLayers.
// Sequence locks use the mapped root skeleton and the shared two-bone solver.
#ifndef ENGINE_MDL44_POSE_H
#define ENGINE_MDL44_POSE_H
#include "mdl44_blend.h"
#include "mdl44_ik_contact.h"
#include "mdl44_ik.h"
#include <cfloat>
#include <unordered_map>

namespace Mdl44Pose
{
    inline bool Normalize(float q[4])
    {
        float n=0; for(int i=0;i<4;++i) { if(!std::isfinite(q[i])) return false; n+=q[i]*q[i]; }
        if(!std::isfinite(n) || n<1e-12f) return false;
        n=1.0f/std::sqrt(n); for(int i=0;i<4;++i) q[i]*=n; return true;
    }
    inline bool BlendQuaternion(const float a[4],const float b[4],float t,float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i];
        const float sign=dot<0 ? -1.0f : 1.0f;
        for(int i=0;i<4;++i) out[i]=a[i]*(1-t)+b[i]*(t*sign);
        return Normalize(out);
    }
    inline bool SlerpQuaternion(const float a[4],const float b[4],float t,float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i];
        const float sign=dot<0 ? -1.0f : 1.0f; dot=std::fabs(dot); if(dot>1) dot=1;
        if(dot>0.9995f) return BlendQuaternion(a,b,t,out);
        const float angle=std::acos(dot), denom=std::sin(angle);
        const float left=std::sin((1-t)*angle)/denom, right=std::sin(t*angle)/denom*sign;
        for(int i=0;i<4;++i) out[i]=a[i]*left+b[i]*right;
        return Normalize(out);
    }
    inline bool ScaleDelta(const float input[4],float weight,float out[4])
    {
        float q[4]; std::memcpy(q,input,sizeof(q)); if(!Normalize(q)) return false;
        float sn=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]); if(sn>1) sn=1;
        const float scaled=std::sin(std::asin(sn)*weight), factor=scaled/(sn+FLT_EPSILON);
        for(int i=0;i<3;++i) out[i]=q[i]*factor;
        out[3]=std::sqrt((1-scaled*scaled)>0 ? 1-scaled*scaled : 0);
        if(q[3]<0) out[3]=-out[3]; return true;
    }
    inline bool Multiply(const float a[4],const float b[4],float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i]; const float s=dot<0 ? -1.0f : 1.0f;
        const float x=b[0]*s,y=b[1]*s,z=b[2]*s,w=b[3]*s;
        out[0]=a[0]*w+a[1]*z-a[2]*y+a[3]*x;
        out[1]=-a[0]*z+a[1]*w+a[2]*x+a[3]*y;
        out[2]=a[0]*y-a[1]*x+a[2]*w+a[3]*z;
        out[3]=-a[0]*x-a[1]*y-a[2]*z+a[3]*w;
        return Normalize(out);
    }
    struct Source
    {
        const unsigned char *mdl, *ani;
        size_t mdlSize, aniSize;
        const Mdl44Skeleton::Skeleton *skeleton;
        const Mdl44Animation::Animations *animations;
        const Mdl44Sequence::Data *sequences;
        const std::vector<int> *masterBone;
        const float *localPoseParameters;
        size_t localPoseParameterCount;
        bool (*sampleBlend)(const Source &,size_t,float,const float *,size_t,std::vector<Mdl44Animation::LocalPose> &);
        const std::vector<Mdl44Blend::PoseParameter> *poseDescriptions;
        const Mdl44Skeleton::Skeleton *masterSkeleton;
        const std::vector<Mdl44IK::Chain> *masterIKChains;
        const std::vector<int> *masterIKChainMap;
        // Per-group caches are tied to the immutable MDL/ANI generation.
        std::unordered_map<size_t,std::vector<Mdl44Animation::LocalPose> > *staticPoseCache;
        std::unordered_map<size_t,Mdl44Blend::Grid> *blendGridCache;
    };
    // Build model-space orientations in parent order, including unmapped bones.
    inline bool WorldRotations(const Mdl44Skeleton::Skeleton &skeleton,
        const std::vector<Mdl44Animation::LocalPose> &pose,std::vector<Mdl44Animation::LocalPose> &world)
    {
        if (pose.size()!=skeleton.bones.size()) return false;
        world=pose; std::vector<unsigned char> ready(pose.size(),0);
        for (size_t i=0;i<pose.size();++i)
        {
            std::vector<int> path; int bone=static_cast<int>(i);
            while (bone>=0 && static_cast<size_t>(bone)<pose.size() && !ready[bone])
            { if(path.size()>=pose.size()) return false; path.push_back(bone); bone=skeleton.bones[bone].parent; }
            if (bone < -1 || (bone>=0 && static_cast<size_t>(bone)>=pose.size())) return false;
            while (!path.empty())
            {
                const int item=path.back(); path.pop_back(); const int parent=skeleton.bones[item].parent;
                if (parent>=0)
                { float q[4]; if(!Multiply(world[parent].rotation,pose[item].rotation,q)) return false; std::memcpy(world[item].rotation,q,sizeof(q)); }
                else if(!Normalize(world[item].rotation)) return false;
                ready[item]=1;
            }
        }
        return true;
    }
    inline bool BlendWorld(const Mdl44Skeleton::Skeleton &skeleton,const std::vector<int> &map,
        const std::vector<float> &weights,const std::vector<Mdl44Animation::LocalPose> &sampled,
        float weight,std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if (sampled.size()!=map.size() || weights.size()!=map.size()) return false;
        std::vector<Mdl44Animation::LocalPose> target=pose, destWorld, srcWorld, blended=pose;
        std::vector<float> boneWeight(pose.size(),0);
        for(size_t i=0;i<map.size();++i) if(map[i]>=0)
        { if(static_cast<size_t>(map[i])>=pose.size()) return false; target[map[i]]=sampled[i]; boneWeight[map[i]]=weight*weights[i]; }
        if(!WorldRotations(skeleton,pose,destWorld) || !WorldRotations(skeleton,target,srcWorld)) return false;
        std::vector<unsigned char> ready(pose.size(),0); std::vector<Mdl44Animation::LocalPose> resultWorld=destWorld;
        for(size_t i=0;i<pose.size();++i)
        {
            std::vector<int> path; int bone=static_cast<int>(i);
            while(bone>=0 && static_cast<size_t>(bone)<pose.size() && !ready[bone])
            { if(path.size()>=pose.size()) return false; path.push_back(bone); bone=skeleton.bones[bone].parent; }
            if(bone < -1 || (bone>=0 && static_cast<size_t>(bone)>=pose.size())) return false;
            while(!path.empty())
            {
                int current=path.back(); path.pop_back(); int parent=skeleton.bones[current].parent;
                const float w=boneWeight[current];
                if(w>0)
                {
                    float worldQ[4],localQ[4];
                    if(!SlerpQuaternion(destWorld[current].rotation,srcWorld[current].rotation,w,worldQ)) return false;
                    if(parent<0) std::memcpy(localQ,worldQ,sizeof(localQ));
                    else
                    {
                        const float *p=resultWorld[parent].rotation; float inv[4]={-p[0],-p[1],-p[2],p[3]};
                        if(!Multiply(inv,worldQ,localQ)) return false;
                        for(int k=0;k<3;++k) blended[current].position[k]=pose[current].position[k]*(1-w)+target[current].position[k]*w;
                    }
                    std::memcpy(blended[current].rotation,localQ,sizeof(localQ));
                }
                if(parent>=0)
                { if(!Multiply(resultWorld[parent].rotation,blended[current].rotation,resultWorld[current].rotation)) return false; }
                else std::memcpy(resultWorld[current].rotation,blended[current].rotation,sizeof(blended[current].rotation));
                ready[current]=1;
            }
        }
        pose.swap(blended); return true;
    }
    inline bool MatrixQuaternion(const Mdl44Binding::Matrix &m,float q[4])
    {
        const float trace=m.m[0][0]+m.m[1][1]+m.m[2][2];
        if(trace>0)
        { float s=std::sqrt(trace+1.0f)*2; q[3]=0.25f*s; q[0]=(m.m[2][1]-m.m[1][2])/s; q[1]=(m.m[0][2]-m.m[2][0])/s; q[2]=(m.m[1][0]-m.m[0][1])/s; }
        else
        {
            int i=0; if(m.m[1][1]>m.m[0][0]) i=1; if(m.m[2][2]>m.m[i][i]) i=2;
            int j=(i+1)%3,k=(i+2)%3; float s=std::sqrt((std::max)(0.0f,1.0f+m.m[i][i]-m.m[j][j]-m.m[k][k]))*2;
            if(s<1e-8f) return false; q[i]=0.25f*s; q[3]=(m.m[k][j]-m.m[j][k])/s; q[j]=(m.m[j][i]+m.m[i][j])/s; q[k]=(m.m[k][i]+m.m[i][k])/s;
        }
        return Normalize(q);
    }
    struct SequenceLockTarget
    {
        int bones[3]; float positionWeight,localRotationWeight; Mdl44Binding::Matrix target;
        Mdl44IK::Point kneePosition,kneeDirection; bool hasKneeDirection;
    };
    // Build only the chains and ancestors required by IK locks, like
    // SE2007 BuildBoneChain. No inverse-bind/skin matrices are needed.
    inline bool BuildLockWorld(const Mdl44Skeleton::Skeleton &skeleton,
        const std::vector<Mdl44Animation::LocalPose> &pose,const std::vector<int> &targets,
        std::vector<Mdl44Binding::Matrix> &world)
    {
        const size_t count=skeleton.bones.size();
        if (!count || count>128 || pose.size()!=count) return false;
        std::vector<Mdl44Binding::Matrix> result(count); unsigned char ready[128]={};
        for (size_t i=0;i<targets.size();++i)
        {
            int path[128],depth=0,bone=targets[i];
            while (bone!=-1)
            {
                if (bone<0 || static_cast<size_t>(bone)>=count || depth>=static_cast<int>(count)) return false;
                if (ready[bone]) break;
                path[depth++]=bone; bone=skeleton.bones[bone].parent;
            }
            while (depth)
            {
                const int current=path[--depth],parent=skeleton.bones[current].parent; Mdl44Binding::Matrix local;
                if (!Mdl44Binding::LocalMatrix(pose[current],local)) return false;
                result[current]=parent<0 ? local : Mdl44Binding::Multiply(result[parent],local); ready[current]=1;
            }
        }
        world.swap(result); return true;
    }
    inline bool CaptureSequenceLocks(const Source &src,const Mdl44Sequence::Sequence &seq,
        const std::vector<Mdl44Animation::LocalPose> &pose,std::vector<SequenceLockTarget> &locks)
    {
        if (seq.ikLocks.empty()) return true;
        if (!src.masterSkeleton || !src.masterIKChains || !src.masterIKChainMap) return false;
        std::vector<int> targets;
        for (size_t i=0;i<seq.ikLocks.size();++i)
        {
            const int local=seq.ikLocks[i].chain;
            if (local<0 || static_cast<size_t>(local)>=src.masterIKChainMap->size()) return false;
            const int chain=(*src.masterIKChainMap)[local];
            if (chain<0 || static_cast<size_t>(chain)>=src.masterIKChains->size()) continue;
            const Mdl44IK::Chain &mapped=(*src.masterIKChains)[chain];
            if (mapped.links.size()==3) for (int j=0;j<3;++j) targets.push_back(mapped.links[j].bone);
        }
        if (targets.empty()) return true;
        std::vector<Mdl44Binding::Matrix> world;
        if (!BuildLockWorld(*src.masterSkeleton,pose,targets,world)) return false;
        for(size_t i=0;i<seq.ikLocks.size();++i)
        {
            const Mdl44Sequence::IKLock &lock=seq.ikLocks[i];
            if(lock.chain<0 || static_cast<size_t>(lock.chain)>=src.masterIKChainMap->size()) return false;
            int chain=(*src.masterIKChainMap)[lock.chain];
            if(chain<0 || static_cast<size_t>(chain)>=src.masterIKChains->size()) continue;
            const Mdl44IK::Chain &mapped=(*src.masterIKChains)[chain];
            if(mapped.links.size()!=3) continue;
            SequenceLockTarget target; target.positionWeight=lock.positionWeight; target.localRotationWeight=lock.localRotationWeight;
            for(int j=0;j<3;++j) { target.bones[j]=mapped.links[j].bone; if(target.bones[j]<0 || static_cast<size_t>(target.bones[j])>=world.size()) return false; }
            target.target=world[target.bones[2]];
            target.kneePosition=Mdl44IK::Column(world[target.bones[1]],3);
            target.kneeDirection=Mdl44IK::RotateDirection(world[target.bones[0]],mapped.links[0].kneeDirection);
            target.hasKneeDirection=Mdl44IK::Dot(target.kneeDirection,target.kneeDirection)>1e-12f;
            locks.push_back(target);
        }
        return true;
    }
    // Global autoplay locks use root chain indices, unlike local sequence locks.
    inline bool CaptureAutoplayLocks(const Mdl44Skeleton::Skeleton &skeleton, const std::vector<Mdl44IK::Chain> &chains,
        const std::vector<Mdl44Sequence::IKLock> &globalLocks, const std::vector<Mdl44Animation::LocalPose> &pose,
        std::vector<SequenceLockTarget> &locks)
    {
        Mdl44Sequence::Sequence seq={}; std::vector<int> identity(chains.size());
        for (size_t i=0;i<chains.size();++i) identity[i]=static_cast<int>(i);
        // Ignore invalid root chain references, just as other missing mappings.
        for (size_t i=0;i<globalLocks.size();++i)
            if (globalLocks[i].chain>=0 && static_cast<size_t>(globalLocks[i].chain)<chains.size()) seq.ikLocks.push_back(globalLocks[i]);
        Source source={}; source.masterSkeleton=&skeleton; source.masterIKChains=&chains; source.masterIKChainMap=&identity;
        return CaptureSequenceLocks(source,seq,pose,locks);
    }
    inline bool SolveSequenceLocks(const Source &src,const std::vector<SequenceLockTarget> &locks,
        std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if (locks.empty()) return true;
        const Mdl44Skeleton::Skeleton &skeleton=*src.masterSkeleton;
        for(size_t i=0;i<locks.size();++i)
        {
            const SequenceLockTarget &lock=locks[i]; std::vector<Mdl44Binding::Matrix> world;
            std::vector<int> targets(lock.bones,lock.bones+3);
            if(!BuildLockWorld(skeleton,pose,targets,world)) return false;
            const int end=lock.bones[2]; const Mdl44IK::Point current=Mdl44IK::Column(world[end],3),saved=Mdl44IK::Column(lock.target,3);
            const Mdl44IK::Point goal=Mdl44IK::Add(Mdl44IK::Scale(current,1-lock.positionWeight),Mdl44IK::Scale(saved,lock.positionWeight));
            // SE2007 restores the saved end orientation even when an
            // unbendable chain cannot be solved. SolveTwoBone leaves the
            // input matrices unchanged on failure.
            Mdl44IK::SolveTwoBone(lock.bones[0],lock.bones[1],end,goal,world,
                lock.hasKneeDirection ? &lock.kneePosition : NULL,
                lock.hasKneeDirection ? &lock.kneeDirection : NULL);
            for(int r=0;r<3;++r) for(int c=0;c<3;++c) world[end].m[r][c]=lock.target.m[r][c];
            for(int j=0;j<3;++j)
            {
                const int bone=lock.bones[j],parent=skeleton.bones[bone].parent;
                Mdl44Binding::Matrix local=parent<0 ? world[bone] : Mdl44Binding::Multiply(Mdl44IK::InverseRigidContact(world[parent]),world[bone]);
                float q[4]; if(!MatrixQuaternion(local,q)) return false;
                if(j==2) { float blended[4]; if(!SlerpQuaternion(q,pose[bone].rotation,lock.localRotationWeight,blended)) return false; std::memcpy(q,blended,sizeof(q)); }
                std::memcpy(pose[bone].rotation,q,sizeof(q));
                for(int k=0;k<3;++k) pose[bone].position[k]=local.m[k][3];
            }
        }
        return true;
    }
    inline bool Sample(const Source &src, const Mdl44Animation::Descriptor &clip, float cycle,
                       std::vector<Mdl44Animation::LocalPose> &out)
    {
        if(!std::isfinite(cycle) || cycle<0 || cycle>1 || clip.frames<=0) return false;
        if (clip.frames==1 && src.staticPoseCache)
        {
            auto found=src.staticPoseCache->find(clip.offset);
            if (found!=src.staticPoseCache->end()) { out=found->second; return true; }
        }
        Mdl44Animation::Data data;
        if(!Mdl44Animation::Resolve(src.mdl,src.mdlSize,src.ani,src.aniSize,*src.animations,clip,data)) return false;
        const float frame=cycle*(clip.frames-1); const unsigned int a=static_cast<unsigned int>(frame);
        const unsigned int b=a+1<static_cast<unsigned int>(clip.frames)?a+1:a;
        std::vector<Mdl44Animation::LocalPose> first,second;
        const bool delta=(clip.flags & 4)!=0;
        if(!(delta ? Mdl44Animation::SampleDeltaPose(data,clip,*src.skeleton,a,first) :
                     Mdl44Animation::SamplePose(data,clip,*src.skeleton,a,first))) return false;
        const float fraction=frame-a;
        if(b!=a && fraction>0.00001f)
        {
            if(!(delta ? Mdl44Animation::SampleDeltaPose(data,clip,*src.skeleton,b,second) :
                         Mdl44Animation::SamplePose(data,clip,*src.skeleton,b,second))) return false;
            for(size_t i=0;i<first.size();++i)
            {
                for(int k=0;k<3;++k) first[i].position[k]=first[i].position[k]*(1-fraction)+second[i].position[k]*fraction;
                float q[4]; if(!BlendQuaternion(first[i].rotation,second[i].rotation,fraction,q)) return false;
                std::memcpy(first[i].rotation,q,sizeof(q));
            }
        }
        if (clip.frames==1 && src.staticPoseCache) (*src.staticPoseCache)[clip.offset]=first;
        out.swap(first); return true;
    }
    inline bool AccumulateImpl(const Source &src,size_t seqIndex,float cycle,float weight,
                               std::vector<Mdl44Animation::LocalPose> &pose,unsigned int depth)
    {
        if(depth>16 || seqIndex>=src.sequences->sequences.size() || !std::isfinite(cycle) || !std::isfinite(weight) ||
           cycle<0 || cycle>1 || weight<0 || weight>1) return false;
        const Mdl44Sequence::Sequence &seq=src.sequences->sequences[seqIndex];
        if(seq.animations.empty() ||
           seq.boneWeights.size()!=src.skeleton->bones.size() || src.masterBone->size()!=seq.boneWeights.size()) return false;
        std::vector<SequenceLockTarget> sequenceLocks;
        if (!CaptureSequenceLocks(src,seq,pose,sequenceLocks)) return false;
        const unsigned int animation=seq.animations[0]; if(animation>=src.animations->clips.size()) return false;
        bool hasWeight=false; for(size_t i=0;i<seq.boneWeights.size();++i) if(seq.boneWeights[i]>0) {hasWeight=true;break;}
        if(hasWeight && weight>0)
        {
            const Mdl44Animation::Descriptor &clip=src.animations->clips[animation];
            if(bool(seq.flags & 4)!=bool(clip.flags & 4)) return false;
            std::vector<Mdl44Animation::LocalPose> sampled;
            if (seq.animations.size()==1)
            { if(!Sample(src,clip,cycle,sampled)) return false; }
            else if (!src.sampleBlend || !src.sampleBlend(src,seqIndex,cycle,src.localPoseParameters,src.localPoseParameterCount,sampled)) return false;
            if (seq.flags & 0x0200)
            {
                std::vector<Mdl44Animation::LocalPose> localPose=pose;
                for(size_t i=0;i<sampled.size();++i)
                { int bone=(*src.masterBone)[i]; if(bone>=0 && static_cast<size_t>(bone)<localPose.size()) localPose[bone]=sampled[i]; }
                for(size_t i=0;i<seq.layers.size();++i)
                {
                    const Mdl44Sequence::Layer &layer=seq.layers[i];
                    if (!layer.validTiming || !(layer.flags & 0x1000)) continue;
                    float childCycle,childWeight;
                    if (!Mdl44Sequence::LayerTiming(layer,cycle,1.0f,0,true,childCycle,childWeight)) return false;
                    if (childWeight>0 && !AccumulateImpl(src,static_cast<size_t>(layer.sequence),childCycle,childWeight,localPose,depth+1)) return false;
                }
                for(size_t i=0;i<sampled.size();++i)
                { int bone=(*src.masterBone)[i]; if(bone>=0 && static_cast<size_t>(bone)<localPose.size()) sampled[i]=localPose[bone]; }
            }
            if (seq.flags & 0x4000)
            {
                const Mdl44Skeleton::Skeleton *master=src.masterSkeleton ? src.masterSkeleton : src.skeleton;
                if (!BlendWorld(*master,*src.masterBone,seq.boneWeights,sampled,weight,pose)) return false;
            }
            else for(size_t i=0;i<sampled.size();++i)
            {
                int bone=(*src.masterBone)[i]; if(bone<0) continue;
                if(static_cast<size_t>(bone)>=pose.size()) return false;
                const float w=weight*seq.boneWeights[i]; if(w<=0) continue;
                Mdl44Animation::LocalPose &dst=pose[bone]; const Mdl44Animation::LocalPose &delta=sampled[i];
                for(int k=0;k<3;++k)
                {
                    dst.position[k]=(seq.flags & 4) ? dst.position[k]+delta.position[k]*w : dst.position[k]*(1-w)+delta.position[k]*w;
                    if(!std::isfinite(dst.position[k])) return false;
                }
                float q[4];
                if(seq.flags & 4)
                {
                    float scaled[4]; if(!ScaleDelta(delta.rotation,w,scaled)) return false;
                    if(!(seq.flags & 16) ? !Multiply(scaled,dst.rotation,q) : !Multiply(dst.rotation,scaled,q)) return false;
                }
                else if(!SlerpQuaternion(dst.rotation,delta.rotation,w,q)) return false;
                std::memcpy(dst.rotation,q,sizeof(q));
            }
        }
        for(size_t i=0;i<seq.layers.size();++i)
        {
            const Mdl44Sequence::Layer &layer=seq.layers[i];
            if(!layer.validTiming) continue;
            if(layer.flags & 0x1000) continue;
            float value=0;
            if ((layer.flags & 0x4000) && layer.pose>=0 && src.poseDescriptions &&
                static_cast<size_t>(layer.pose)<src.poseDescriptions->size())
            {
                const Mdl44Blend::PoseParameter &desc=(*src.poseDescriptions)[layer.pose];
                float normalized=src.localPoseParameters && static_cast<size_t>(layer.pose)<src.localPoseParameterCount ? src.localPoseParameters[layer.pose] : 0;
                value=normalized*(desc.end-desc.start)+desc.start;
            }
            float childCycle,childWeight;
            if (!Mdl44Sequence::LayerTiming(layer,cycle,weight,value,false,childCycle,childWeight)) return false;
            if(childWeight>0 && !AccumulateImpl(src,static_cast<size_t>(layer.sequence),childCycle,childWeight,pose,depth+1)) return false;
        }
        return SolveSequenceLocks(src,sequenceLocks,pose);
    }
    // Transactional: invalid or unsupported data leaves the input pose unchanged.
    inline bool Accumulate(const Source &src,size_t seq,float cycle,float weight,
                           std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if(!src.mdl || !src.skeleton || !src.animations || !src.sequences || !src.masterBone) return false;
        std::vector<Mdl44Animation::LocalPose> result=pose;
        if(!AccumulateImpl(src,seq,cycle,weight,result,0)) return false;
        pose.swap(result); return true;
    }
}
#endif
