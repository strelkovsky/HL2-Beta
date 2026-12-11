// Local sequence and additive layer evaluation for MDL 44.
// Equations follow SE2007 SlerpBones, AddLocalLayers and AddSequenceLayers.
// Sequence locks use the mapped root skeleton and the shared two-bone solver.
#ifndef ENGINE_MDL44_POSE_H
#define ENGINE_MDL44_POSE_H
#include "mdl44_blend.h"
#include "mdl44_ik_contact.h"
#include "mdl44_ik.h"
#include "../game_shared/studio_bone_mapping.h"
#include "../game_shared/studio_bone_blend.h"
#include <cfloat>
#include <unordered_map>

namespace Mdl44Pose
{
    using StudioBoneBlend::Normalize;
    using StudioBoneBlend::BlendQuaternion;
    using StudioBoneBlend::SlerpQuaternion;
    using StudioBoneBlend::ScaleDelta;
    using StudioBoneBlend::Multiply;
    struct LayerResolver
    {
        void *context;
        int (*resolve)(void *context,int localSequence);
        float (*poseValue)(void *context,int sequence,int localParameter);
        bool (*accumulate)(void *context,int sequence,float cycle,float weight,
                           std::vector<Mdl44Animation::LocalPose> &pose,unsigned int depth);
        // A non-negative local index permits the current source to be reused.
        int (*localIndex)(void *context,int sequence);
    };
    struct Source
    {
        const unsigned char *mdl, *ani;
        size_t mdlSize, aniSize;
        const StudioFormat::BoneTable *skeleton;
        const Mdl44Animation::Animations *animations;
        const Mdl44Sequence::Data *sequences;
        const std::vector<int> *masterBone;
        const float *localPoseParameters;
        size_t localPoseParameterCount;
        bool (*sampleBlend)(const Source &,size_t,float,const float *,size_t,std::vector<Mdl44Animation::LocalPose> &);
        const std::vector<Mdl44Blend::PoseParameter> *poseDescriptions;
        const StudioFormat::BoneTable *masterSkeleton;
        const std::vector<Mdl44IK::Chain> *masterIKChains;
        const std::vector<int> *masterIKChainMap;
        // Per-group caches are tied to the immutable MDL/ANI generation.
        std::unordered_map<size_t,std::vector<Mdl44Animation::LocalPose> > *staticPoseCache;
        std::unordered_map<size_t,Mdl44Blend::Grid> *blendGridCache;
        const LayerResolver *layerResolver;
    };
    // Build model-space orientations in parent order, including unmapped bones.
    inline bool WorldRotations(const StudioFormat::BoneTable &skeleton,
        const std::vector<Mdl44Animation::LocalPose> &pose,std::vector<Mdl44Animation::LocalPose> &world)
    {
        if (pose.size()!=skeleton.size()) return false;
        world=pose; std::vector<unsigned char> ready(pose.size(),0);
        for (size_t i=0;i<pose.size();++i)
        {
            std::vector<int> path; int bone=static_cast<int>(i);
            while (bone>=0 && static_cast<size_t>(bone)<pose.size() && !ready[bone])
            { if(path.size()>=pose.size()) return false; path.push_back(bone); bone=skeleton[bone].Parent(); }
            if (bone < -1 || (bone>=0 && static_cast<size_t>(bone)>=pose.size())) return false;
            while (!path.empty())
            {
                const int item=path.back(); path.pop_back(); const int parent=skeleton[item].Parent();
                if (parent>=0)
                { float q[4]; if(!Multiply(world[parent].rotation,pose[item].rotation,q)) return false; std::memcpy(world[item].rotation,q,sizeof(q)); }
                else if(!Normalize(world[item].rotation)) return false;
                ready[item]=1;
            }
        }
        return true;
    }
    template <typename Weights>
    inline bool BlendWorld(const StudioFormat::BoneTable &skeleton,const std::vector<int> &map,
        const Weights &weights,const std::vector<Mdl44Animation::LocalPose> &sampled,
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
            { if(path.size()>=pose.size()) return false; path.push_back(bone); bone=skeleton[bone].Parent(); }
            if(bone < -1 || (bone>=0 && static_cast<size_t>(bone)>=pose.size())) return false;
            while(!path.empty())
            {
                int current=path.back(); path.pop_back(); int parent=skeleton[current].Parent();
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
    inline bool BuildLockWorld(const StudioFormat::BoneTable &skeleton,
        const std::vector<Mdl44Animation::LocalPose> &pose,const std::vector<int> &targets,
        std::vector<Mdl44Binding::Matrix> &world)
    {
        const size_t count=skeleton.size();
        if (!count || count>128 || pose.size()!=count) return false;
        std::vector<Mdl44Binding::Matrix> result(count); unsigned char ready[128]={}; int path[128];
        for (size_t i=0;i<targets.size();++i)
        {
            if (!StudioBoneHierarchy::BuildChain(count,targets[i],ready,path,
                [&](int bone) { return skeleton[bone].Parent(); },
                [&](int current,int parent) {
                    Mdl44Binding::Matrix local; if (!Mdl44Binding::LocalMatrix(pose[current],local)) return false;
                    result[current]=parent<0 ? local : Mdl44Binding::Multiply(result[parent],local); return true;
                })) return false;
        }
        world.swap(result); return true;
    }
    template <typename Locks>
    inline bool CaptureLocks(const Source &src,const Locks &sourceLocks,
        const std::vector<Mdl44Animation::LocalPose> &pose,std::vector<SequenceLockTarget> &locks)
    {
        if (sourceLocks.empty()) return true;
        if (!src.masterSkeleton || !src.masterIKChains || !src.masterIKChainMap) return false;
        std::vector<int> targets;
        for (size_t i=0;i<sourceLocks.size();++i)
        {
            const int local=sourceLocks[i].chain;
            if (local<0 || static_cast<size_t>(local)>=src.masterIKChainMap->size()) return false;
            const int chain=StudioBoneMapping::Remap(*src.masterIKChainMap,local);
            if (chain<0 || static_cast<size_t>(chain)>=src.masterIKChains->size()) continue;
            const Mdl44IK::Chain &mapped=(*src.masterIKChains)[chain];
            if (mapped.links.size()==3) for (int j=0;j<3;++j) targets.push_back(mapped.links[j].bone);
        }
        if (targets.empty()) return true;
        std::vector<Mdl44Binding::Matrix> world;
        if (!BuildLockWorld(*src.masterSkeleton,pose,targets,world)) return false;
        for(size_t i=0;i<sourceLocks.size();++i)
        {
            const Mdl44Sequence::IKLock &lock=sourceLocks[i];
            if(lock.chain<0 || static_cast<size_t>(lock.chain)>=src.masterIKChainMap->size()) return false;
            int chain=StudioBoneMapping::Remap(*src.masterIKChainMap,lock.chain);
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
    inline bool CaptureSequenceLocks(const Source &src,const Mdl44Sequence::Sequence &seq,
        const std::vector<Mdl44Animation::LocalPose> &pose,std::vector<SequenceLockTarget> &locks)
    { return CaptureLocks(src,seq.ikLocks,pose,locks); }
    // Global autoplay locks use root chain indices, unlike local sequence locks.
    template <typename Locks>
    inline bool CaptureAutoplayLocks(const StudioFormat::BoneTable &skeleton, const std::vector<Mdl44IK::Chain> &chains,
        const Locks &globalLocks, const std::vector<Mdl44Animation::LocalPose> &pose,
        std::vector<SequenceLockTarget> &locks)
    {
        std::vector<Mdl44Sequence::IKLock> validLocks; std::vector<int> identity(chains.size());
        for (size_t i=0;i<chains.size();++i) identity[i]=static_cast<int>(i);
        // Ignore invalid root chain references, just as other missing mappings.
        for (size_t i=0;i<globalLocks.size();++i)
        {
            const Mdl44Sequence::IKLock lock=globalLocks[i];
            if (lock.chain>=0 && static_cast<size_t>(lock.chain)<chains.size()) validLocks.push_back(lock);
        }
        Source source={}; source.masterSkeleton=&skeleton; source.masterIKChains=&chains; source.masterIKChainMap=&identity;
        return CaptureLocks(source,validLocks,pose,locks);
    }
    inline bool SolveSequenceLocks(const Source &src,const std::vector<SequenceLockTarget> &locks,
        std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if (locks.empty()) return true;
        const StudioFormat::BoneTable &skeleton=*src.masterSkeleton;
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
                const int bone=lock.bones[j],parent=skeleton[bone].Parent();
                if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent)>=world.size())) return false;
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
        const float frame=cycle*(clip.frames-1); const unsigned int a=static_cast<unsigned int>(frame);
        const unsigned int b=a+1<static_cast<unsigned int>(clip.frames)?a+1:a;
        std::vector<Mdl44Animation::LocalPose> first,second;
        const bool delta=(clip.flags & 4)!=0;
        unsigned int localFrame=a;
        if(!Mdl44Animation::ResolveFrame(src.mdl,src.mdlSize,src.ani,src.aniSize,clip,localFrame,data)) return false;
        if(!(delta ? Mdl44Animation::SampleDeltaPose(data,clip,*src.skeleton,localFrame,first) :
                     Mdl44Animation::SamplePose(data,clip,*src.skeleton,localFrame,first))) return false;
        const float fraction=frame-a;
        if(b!=a && fraction>0.00001f)
        {
            localFrame=b;
            if(!Mdl44Animation::ResolveFrame(src.mdl,src.mdlSize,src.ani,src.aniSize,clip,localFrame,data)) return false;
            if(!(delta ? Mdl44Animation::SampleDeltaPose(data,clip,*src.skeleton,localFrame,second) :
                         Mdl44Animation::SamplePose(data,clip,*src.skeleton,localFrame,second))) return false;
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
           seq.boneWeights.size()!=src.skeleton->size() || src.masterBone->size()!=seq.boneWeights.size()) return false;
        std::vector<SequenceLockTarget> sequenceLocks;
        return StudioBoneIK::WithLocks(!seq.ikLocks.empty(),
            [&]() { return CaptureSequenceLocks(src,seq,pose,sequenceLocks); },
            [&]() {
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
                    if (childWeight>0)
                    {
                        if (src.layerResolver)
                        {
                            const int child=src.layerResolver->resolve(src.layerResolver->context,layer.sequence);
                            if (child<0) return false;
                            const int local=src.layerResolver->localIndex ? src.layerResolver->localIndex(src.layerResolver->context,child) : -1;
                            if (local>=0 ? !AccumulateImpl(src,static_cast<size_t>(local),childCycle,childWeight,localPose,depth+1) :
                                !src.layerResolver->accumulate(src.layerResolver->context,child,childCycle,childWeight,localPose,depth+1)) return false;
                        }
                        else if (!AccumulateImpl(src,static_cast<size_t>(layer.sequence),childCycle,childWeight,localPose,depth+1)) return false;
                    }
                }
                for(size_t i=0;i<sampled.size();++i)
                { int bone=(*src.masterBone)[i]; if(bone>=0 && static_cast<size_t>(bone)<localPose.size()) sampled[i]=localPose[bone]; }
            }
            if (seq.flags & 0x4000)
            {
                const StudioFormat::BoneTable *master=src.masterSkeleton ? src.masterSkeleton : src.skeleton;
                if (!BlendWorld(*master,*src.masterBone,seq.boneWeights,sampled,weight,pose)) return false;
            }
            else
            {
                if (!StudioBoneBlend::SlerpBones(*src.skeleton,src.masterSkeleton,*src.masterBone,seq.boneWeights,sampled,weight,
                                                (seq.flags & 4)!=0,(seq.flags & 16)!=0,pose)) return false;
            }
        }
        for(size_t i=0;i<seq.layers.size();++i)
        {
            const Mdl44Sequence::Layer &layer=seq.layers[i];
            if(!layer.validTiming) continue;
            if(layer.flags & 0x1000) continue;
            float value=0;
            int virtualChild=-1;
            if (src.layerResolver && (layer.flags & 0x4000))
            {
                virtualChild=src.layerResolver->resolve(src.layerResolver->context,layer.sequence);
                if (virtualChild<0) return false;
                value=src.layerResolver->poseValue(src.layerResolver->context,virtualChild,layer.pose);
            }
            else if ((layer.flags & 0x4000) && layer.pose>=0 && src.poseDescriptions &&
                static_cast<size_t>(layer.pose)<src.poseDescriptions->size())
            {
                const Mdl44Blend::PoseParameter &desc=(*src.poseDescriptions)[layer.pose];
                float normalized=src.localPoseParameters && static_cast<size_t>(layer.pose)<src.localPoseParameterCount ? src.localPoseParameters[layer.pose] : 0;
                value=normalized*(desc.end-desc.start)+desc.start;
            }
            float childCycle,childWeight;
            if (!Mdl44Sequence::LayerTiming(layer,cycle,weight,value,false,childCycle,childWeight)) return false;
            if (childWeight>0)
            {
                if (src.layerResolver)
                {
                    if (virtualChild<0) virtualChild=src.layerResolver->resolve(src.layerResolver->context,layer.sequence);
                    if (virtualChild<0) return false;
                    const int local=src.layerResolver->localIndex ? src.layerResolver->localIndex(src.layerResolver->context,virtualChild) : -1;
                    if (local>=0 ? !AccumulateImpl(src,static_cast<size_t>(local),childCycle,childWeight,pose,depth+1) :
                        !src.layerResolver->accumulate(src.layerResolver->context,virtualChild,childCycle,childWeight,pose,depth+1)) return false;
                }
                else if (!AccumulateImpl(src,static_cast<size_t>(layer.sequence),childCycle,childWeight,pose,depth+1)) return false;
            }
        }
        return true;
            },
            [&]() { return SolveSequenceLocks(src,sequenceLocks,pose); });
    }
    // Transactional: invalid or unsupported data leaves the input pose unchanged.
    inline bool Accumulate(const Source &src,size_t seq,float cycle,float weight,
                           std::vector<Mdl44Animation::LocalPose> &pose,unsigned int depth=0)
    {
        if(!src.mdl || !src.skeleton || !src.animations || !src.sequences || !src.masterBone) return false;
        std::vector<Mdl44Animation::LocalPose> result=pose;
        if(!AccumulateImpl(src,seq,cycle,weight,result,depth)) return false;
        pose.swap(result); return true;
    }
}
#endif
