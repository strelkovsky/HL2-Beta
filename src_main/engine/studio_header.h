// Bounded native studio header and virtual model access, following CStudioHdr
// in SE2007. A snapshot retains the virtual model and included-group data.
#ifndef ENGINE_STUDIO_HEADER_H
#define ENGINE_STUDIO_HEADER_H

#include "studio_model_data.h"
#include "studio_virtual_model_data.h"
#include "studio44_bone_queries.h"
#include "../game_shared/studio_bone_mapping.h"
#include <climits>

class CStudioHdr
{
public:
    explicit CStudioHdr(const std::shared_ptr<const StudioVirtualModelData> &virtualData)
        : m_data(virtualData->RootBuffer()), m_virtualData(virtualData), m_model(virtualData->model), m_sources(virtualData->sources) {}
    CStudioHdr(const CStudioHdr &) = default;

    const StudioFormat::Header *GetRenderHdr() const { return m_data.header; }
    const StudioFormat::BoneTable *RootBones() const
    { return m_model.Groups().empty() ? NULL : &m_model.Groups()[0].bones; }
    const std::vector<int> &AutoplaySequences() const { return m_model.AutoplaySequences(); }
    const std::vector<unsigned char> &AutoplayDynamic() const { return m_model.AutoplayDynamic(); }
    const std::vector<Mdl44Sequence::IKLock> &AutoplayLocks() const { return m_model.AutoplayLocks(); }
    bool HasIK() const { return !m_model.Groups().empty() && m_model.Groups()[0].ikValid; }
    const std::vector<Mdl44IK::Chain> &IKChains() const
    {
        static const std::vector<Mdl44IK::Chain> empty;
        return m_model.Groups().empty() ? empty : m_model.Groups()[0].ikChains;
    }
    // Returned snapshots pin their group allocation even if the cache entry is
    // replaced; sequence and animation indices refer to the merged model.
    StudioModelData GroupStudioHeader(size_t group) const
    {
        if (group>=m_sources.size() || group>=m_model.Groups().size()) return StudioModelData();
        StudioModelData data(m_sources[group].buffer);
        return data.header && data.Buffer()==m_model.Groups()[group].sourceOwner ? data : StudioModelData();
    }
    StudioModelData pSeqStudioHdr(int sequence) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return StudioModelData();
        return GroupStudioHeader(m_model.Sequences()[sequence].group);
    }
    StudioModelData pAnimStudioHdr(int animation) const
    {
        if (animation<0 || static_cast<size_t>(animation)>=m_model.Animations().size()) return StudioModelData();
        return GroupStudioHeader(m_model.Animations()[animation].group);
    }
    int GetNumNodes() const { return m_model.NodeCount(); }
    const char *NodeName(int node) const { return m_model.NodeName(node); }
    bool GetTransition(int from,int to,int &out) const { return m_model.GetTransition(from,to,out); }
    int GetNumSeq() const { return static_cast<int>(m_model.Sequences().size()); }
    const Mdl44Sequence::Sequence *pSeqdesc(int sequence) const
    { return sequence>=0 ? m_model.GetSequence(static_cast<size_t>(sequence)) : NULL; }
    const Mdl44Animation::Descriptor *pAnimdesc(int animation) const
    {
        if (animation<0 || static_cast<size_t>(animation)>=m_model.Animations().size()) return NULL;
        const StudioVirtual::Entry &where=m_model.Animations()[animation];
        if (where.group>=m_model.Groups().size()) return NULL;
        const Mdl44Animation::Animations &clips=m_model.Groups()[where.group].animations;
        return where.index<clips.clips.size() ? &clips.clips[where.index] : NULL;
    }
    bool SequenceActivityWeight(int sequence,int &weight) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return false;
        const StudioVirtual::Entry &where=m_model.Sequences()[sequence];
        if (where.index>INT_MAX) return false;
        const StudioModelData group=GroupStudioHeader(where.group);
        return group.header && StudioFormat::LocalSequenceActivityWeight(group.bytes,group.length,*group.header,static_cast<int>(where.index),weight);
    }
    bool SequenceFade(int sequence,float &fadeIn,float &fadeOut) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return false;
        const StudioVirtual::Entry &where=m_model.Sequences()[sequence];
        if (where.index>INT_MAX) return false;
        const StudioModelData group=GroupStudioHeader(where.group);
        return group.header && StudioFormat::LocalSequenceFade(group.bytes,group.length,*group.header,static_cast<int>(where.index),fadeIn,fadeOut);
    }
    bool SequenceBounds(int sequence,float *mins,float *maxs) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return false;
        const StudioVirtual::Entry &where=m_model.Sequences()[sequence];
        if (where.index>INT_MAX) return false;
        const StudioModelData group=GroupStudioHeader(where.group);
        return group.header && StudioFormat::LocalSequenceBounds(group.bytes,group.length,*group.header,static_cast<int>(where.index),mins,maxs);
    }
    bool SequenceEvent(int sequence,int index,Mdl44Sequence::EventData &event) const
    {
        const Mdl44Sequence::Sequence *desc=pSeqdesc(sequence);
        if (!desc || index<0 || static_cast<size_t>(index)>=desc->events.size()) return false;
        const StudioModelData group=pSeqStudioHdr(sequence);
        return group.header && Mdl44Sequence::ReadEvent(group.bytes,group.length,desc->events[index].offset,event);
    }
    bool AnimationSummary(int &count, bool &singleFrame) const
    {
        if (m_model.Groups().empty() || m_model.Animations().size()>static_cast<size_t>(INT_MAX)) return false;
        const int result=static_cast<int>(m_model.Animations().size());
        bool oneFrame=false;
        if (result==1)
        {
            const Mdl44Animation::Descriptor *clip=pAnimdesc(0);
            if (!clip || clip->frames<=0) return false;
            oneFrame=clip->frames==1;
        }
        count=result; singleFrame=oneFrame; return true;
    }
    // SE2007 resolves local sequence and animation indices through the
    // virtual group containing the base sequence.
    int iRelativeSeq(int sequence, int local) const { return Relative(sequence,local,false); }
    int iRelativeAnim(int sequence, int local) const { return Relative(sequence,local,true); }
    // Layer recursion can start from a local group sequence whose public
    // sequence entry was overridden by another group.
    int GroupSequence(size_t groupIndex,int local) const
    {
        if (groupIndex>=m_model.Groups().size() || local<0) return -1;
        const std::vector<size_t> &map=m_model.Groups()[groupIndex].masterSequence;
        if (static_cast<size_t>(local)>=map.size() || map[local]>INT_MAX || map[local]>=m_model.Sequences().size()) return -1;
        return static_cast<int>(map[local]);
    }
    int GroupLocalSequence(size_t groupIndex,int sequence) const
    {
        if (groupIndex>=m_model.Groups().size() || sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return -1;
        const StudioVirtual::Entry &entry=m_model.Sequences()[sequence];
        return entry.group==groupIndex && entry.index<=INT_MAX &&
            entry.index<m_model.Groups()[groupIndex].sequences.sequences.size() ? static_cast<int>(entry.index) : -1;
    }
    int RemapSeqBone(int sequence,int local) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        return SequenceGroup(sequence,groupIndex,localSequence,group,desc) ? StudioBoneMapping::Remap(group->masterBone,local) : -1;
    }
    int RemapSeqIKChain(int sequence,int local) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        return SequenceGroup(sequence,groupIndex,localSequence,group,desc) && group->ikValid ?
            StudioBoneMapping::Remap(group->masterIKChain,local) : -1;
    }
    int GetNumAttachments() const { return static_cast<int>(m_model.Attachments().size()); }
    bool pAttachment(int attachment,const StudioVirtual::Attachment *&record,int &rootBone) const
    { return attachment>=0 && m_model.GetAttachment(static_cast<size_t>(attachment),record,rootBone); }
    bool AttachmentFlags(int attachment,int &flags) const
    {
        const StudioVirtual::Attachment *record; int rootBone;
        if (!pAttachment(attachment,record,rootBone)) return false;
        const StudioVirtual::Entry &where=m_model.Attachments()[attachment];
        if (where.index>INT_MAX) return false;
        const StudioModelData data=GroupStudioHeader(where.group);
        return data.header && StudioFormat::AttachmentFlags(data.bytes,data.length,*data.header,static_cast<int>(where.index),flags);
    }
    bool AttachmentLocalTransform(int attachment,float *matrix) const
    {
        const StudioVirtual::Attachment *record; int rootBone;
        if (!matrix || !pAttachment(attachment,record,rootBone)) return false;
        const StudioVirtual::Entry &where=m_model.Attachments()[attachment];
        if (where.index>INT_MAX) return false;
        const StudioModelData data=GroupStudioHeader(where.group);
        return data.header && StudioFormat::AttachmentLocalTransform(data.bytes,data.length,*data.header,static_cast<int>(where.index),matrix);
    }
    int RemapGroupAttachment(size_t group,int local) const
    { return group<m_model.Groups().size() ? StudioBoneMapping::Remap(m_model.Groups()[group].masterAttachment,local) : -1; }
    bool SequenceGroup(int sequence, size_t &groupIndex, size_t &localSequence,
                       const StudioVirtual::Group *&group, const Mdl44Sequence::Sequence *&desc) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return false;
        const StudioVirtual::Entry &entry=m_model.Sequences()[sequence];
        if (entry.group>=m_model.Groups().size()) return false;
        const StudioVirtual::Group &found=m_model.Groups()[entry.group];
        if (entry.index>=found.sequences.sequences.size()) return false;
        groupIndex=entry.group; localSequence=entry.index; group=&found; desc=&found.sequences.sequences[entry.index];
        return true;
    }
    int GetNumPoseParameters() const { return static_cast<int>(m_model.PoseParameters().size()); }
    const Mdl44Blend::PoseParameter *pPoseParameter(int index) const
    {
        return index>=0 && static_cast<size_t>(index)<m_model.PoseParameters().size() ? &m_model.PoseParameters()[index] : NULL;
    }
    int GetSharedPoseParameter(int sequence, int local) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        if (local<0 || !SequenceGroup(sequence,groupIndex,localSequence,group,desc) ||
            static_cast<size_t>(local)>=group->masterPose.size()) return -1;
        return group->masterPose[local];
    }
    bool LocalPoseParameters(int sequence, const float *pose, unsigned int count, std::vector<float> &out) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        if (!SequenceGroup(sequence,groupIndex,localSequence,group,desc)) return false;
        std::vector<float> local(group->masterPose.size(),0.0f);
        for (size_t i=0;i<local.size();++i)
        {
            const int shared=group->masterPose[i];
            if (pose && shared>=0 && static_cast<unsigned int>(shared)<count) local[i]=pose[shared];
        }
        out.swap(local); return true;
    }
    bool SequenceInfoForPose(int sequence, const Mdl44Blend::Grid &grid, const float *pose,
                             unsigned int count, int &flags, float &duration) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        if (!SequenceGroup(sequence,groupIndex,localSequence,group,desc)) return false;
        flags=desc->flags;
        std::vector<float> local;
        if (!LocalPoseParameters(sequence,pose,count,local)) return false;
        Mdl44Blend::Weights weights;
        if (!Mdl44Blend::Calculate(grid,local.empty()?NULL:local.data(),local.size(),weights)) return false;
        float cps=0.0f;
        for (int i=0;i<4;++i) if (weights.weight[i]>0)
        {
            if (weights.animation[i]>=desc->animations.size() || desc->animations[weights.animation[i]]>=group->animations.clips.size()) return false;
            const Mdl44Animation::Descriptor &clip=group->animations.clips[desc->animations[weights.animation[i]]];
            if (clip.frames>1 && clip.fps>0) cps+=weights.weight[i]*clip.fps/(clip.frames-1);
        }
        duration=cps>0 ? 1.0f/cps : 0.0f; return true;
    }
    // The source is resolved by the model cache; all borrowed data and local
    // parameters remain alive for the synchronous bone-setup operation.
    bool AccumulatePose(int sequence, Mdl44GroupSource &source,
                        float cycle, float weight, const float *parameters, unsigned int parameterCount,
                        std::vector<Mdl44Animation::LocalPose> &pose,
                        const Mdl44Pose::LayerResolver *resolver=NULL, unsigned int depth=0) const
    {
        size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
        if (!SequenceGroup(sequence,groupIndex,localSequence,group,desc) || m_model.Groups().empty() ||
            groupIndex>=m_sources.size() || &m_sources[groupIndex]!=&source) return false;
        std::vector<float> local;
        if (!LocalPoseParameters(sequence,parameters,parameterCount,local)) return false;
        Mdl44Pose::Source setup=source.PoseSource(*group,local);
        setup.masterSkeleton=RootBones();
        setup.masterIKChains=&IKChains(); setup.masterIKChainMap=&group->masterIKChain;
        setup.layerResolver=resolver;
        const float safeCycle=cycle>1.0f ? 1.0f : (cycle<0.0f ? 0.0f : cycle);
        const float safeWeight=weight>1.0f ? 1.0f : (weight<0.0f ? 0.0f : weight);
        return Mdl44Pose::Accumulate(setup,localSequence,safeCycle,safeWeight,pose,depth);
    }
    int FindSequence(const char *name) const
    {
        const StudioVirtual::Entry *entry=m_model.FindSequence(name);
        return entry ? static_cast<int>(entry-&m_model.Sequences()[0]) : -1;
    }
    int FindActivity(const char *name) const
    {
        if (!name) return -1;
        int best=-1, bestWeight=-1;
        for (size_t i=0;i<m_model.Sequences().size();++i)
        {
            const char *activity=SequenceString(static_cast<int>(i),true); int rawWeight;
            if (!activity || !Mdl44Sequence::EqualName(activity,name) || !SequenceActivityWeight(static_cast<int>(i),rawWeight)) continue;
            const int weight=rawWeight>0 ? rawWeight : 1;
            if (weight>bestWeight) { best=static_cast<int>(i); bestWeight=weight; }
        }
        return best;
    }
    const char *SequenceString(int sequence, bool activity) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return NULL;
        const StudioVirtual::Entry &where=m_model.Sequences()[sequence];
        if (where.group>=m_sources.size() || where.index>static_cast<size_t>(INT_MAX)) return NULL;
        const StudioModelData data=GroupStudioHeader(where.group); const char *text=NULL;
        if (!data.header || !StudioFormat::LocalSequenceString(data.bytes,data.length,*data.header,static_cast<int>(where.index),activity,text)) return NULL;
        return text;
    }
    bool BoneToBoneTransform(int inputBone,int outputBone,float *matrix) const
    {
        StudioFormat::BoneView input,output;
        if (!matrix || !pBoneView(inputBone,input) || !pBoneView(outputBone,output)) return false;
        return Studio44BoneQueries::BoneToBone(*RootBones(),inputBone,outputBone,matrix);
    }
    bool pBone(int index, StudioFormat::bone_t &bone, const char *&name, const char *&surface) const
    { return m_data.header && StudioFormat::Bone(m_data.bytes,m_data.length,*m_data.header,index,bone,name,surface); }
    // The returned view borrows the allocation retained by this CStudioHdr.
    bool pBoneView(int index,StudioFormat::BoneView &out) const
    {
        if (!m_data.header || m_model.Groups().empty() || m_model.Groups()[0].sourceOwner!=m_data.Buffer()) return false;
        const StudioFormat::BoneTable &bones=m_model.Groups()[0].bones;
        if (index<0 || static_cast<size_t>(index)>=bones.size()) return false;
        const StudioFormat::BoneView view=bones[static_cast<size_t>(index)];
        if (!view.record) return false;
        out=view; return true;
    }
    int FindBone(const char *name) const
    {
        if (!m_data.header || !name) return -1;
        for (int i=0;i<m_data.header->numbones;++i)
        {
            StudioFormat::BoneView bone;
            if (!pBoneView(i,bone)) return -1;
            if (Mdl44Sequence::EqualName(bone.Name(),name)) return i;
        }
        return -1;
    }
private:
    int Relative(int sequence, int local, bool animation) const
    {
        if (sequence<0 || local<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return -1;
        const StudioVirtual::Entry &entry=m_model.Sequences()[sequence];
        if (entry.group>=m_model.Groups().size()) return -1;
        const StudioVirtual::Group &group=m_model.Groups()[entry.group];
        const std::vector<size_t> &mapping=animation ? group.masterAnimation : group.masterSequence;
        const size_t total=animation ? m_model.Animations().size() : m_model.Sequences().size();
        if (static_cast<size_t>(local)>=mapping.size() || mapping[local]>=total || mapping[local]>INT_MAX) return -1;
        return static_cast<int>(mapping[local]);
    }
    StudioModelData m_data;
    std::shared_ptr<const StudioVirtualModelData> m_virtualData;
    const StudioVirtual::Model &m_model;
    const std::vector<Mdl44GroupSource> &m_sources;
};
#endif
