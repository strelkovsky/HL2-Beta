// Virtual sequence and animation tables following SE2007 virtualmodel_t.
// The caller owns file loading and determines include traversal/lifetime.
#ifndef ENGINE_MDL44_VIRTUAL_H
#define ENGINE_MDL44_VIRTUAL_H
#include "mdl44_sequence.h"
#include "mdl44_blend.h"
#include "mdl44_ik.h"

namespace Mdl44Virtual
{
    struct Entry { size_t group, index; };
    struct Attachment { std::string name; int flags, bone; float local[12]; bool valid; };
    inline bool ReadAttachments(const unsigned char *bytes, size_t size, std::vector<Attachment> &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(bytes,size,sizeof(header),header) || !Studio44::AttachmentTableValid(header)) return false;
        std::vector<Attachment> result;
        for (int i=0;i<header.numlocalattachments;++i)
        {
            Attachment item={}; const char *name=NULL;
            const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(i)*92;
            std::memcpy(&item.flags,bytes+at+4,sizeof(item.flags));
            std::memcpy(&item.bone,bytes+at+8,sizeof(item.bone));
            item.valid=item.bone>=0 && item.bone<header.numbones &&
                Studio44::AttachmentName(bytes,size,header,i,name) &&
                Studio44::AttachmentLocalTransform(bytes,size,header,i,item.local);
            if (item.valid) item.name=name;
            result.push_back(item);
        }
        out.swap(result); return true;
    }
    // Global mstudioiklock_t records are header-relative, not sequence-relative.
    inline bool ReadAutoplayLocks(const unsigned char *bytes, size_t size, std::vector<Mdl44Sequence::IKLock> &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(bytes,size,sizeof(header),header) || header.numlocalikautoplaylocks<0 ||
            header.numlocalikautoplaylocks>256 || header.localikautoplaylockindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localikautoplaylockindex), stride=32;
        const size_t count=static_cast<size_t>(header.numlocalikautoplaylocks);
        if (start>length || count>(length-start)/stride) return false;
        std::vector<Mdl44Sequence::IKLock> result; result.reserve(count);
        for (size_t i=0;i<count;++i)
        {
            const size_t at=start+i*stride; Mdl44Sequence::IKLock lock;
            lock.chain=Mdl44Skeleton::ReadI32(bytes,at); lock.flags=Mdl44Skeleton::ReadI32(bytes,at+12);
            std::memcpy(&lock.positionWeight,bytes+at+4,4); std::memcpy(&lock.localRotationWeight,bytes+at+8,4);
            if (lock.chain<0 || !std::isfinite(lock.positionWeight) || !std::isfinite(lock.localRotationWeight) ||
                lock.positionWeight<0 || lock.positionWeight>1 || lock.localRotationWeight<0 || lock.localRotationWeight>1) return false;
            result.push_back(lock);
        }
        out.swap(result); return true;
    }
    struct SequenceInfo { int flags; float duration; bool hasDuration; };
    struct Group
    {
        std::string name;
        Mdl44Skeleton::Skeleton skeleton;
        Mdl44Animation::Animations animations;
        Mdl44Sequence::Data sequences;
        std::vector<int> boneMap, masterBone;
        std::vector<Attachment> attachments;
        std::vector<Mdl44IK::Chain> ikChains;
        std::vector<int> masterIKChain;
        bool ikValid;
        std::vector<int> masterPose, masterNode;
        std::vector<Mdl44Blend::PoseParameter> poseDescriptions;
        std::vector<size_t> masterSequence, masterAnimation;
    };
    class Model
    {
    public:
        bool Append(const char *name, const Mdl44Skeleton::Skeleton &skeleton,
                    const Mdl44Animation::Animations &animations, const Mdl44Sequence::Data &sequences,
                    const std::vector<Mdl44Blend::PoseParameter> *poses = NULL,
                    const std::vector<Attachment> *attachments = NULL,
                    const std::vector<Mdl44IK::Chain> *ikChains = NULL,
                    const std::vector<Mdl44Sequence::IKLock> *autoplayLocks = NULL)
        {
            if (!name || !*name || skeleton.bones.empty() || sequences.nodes.size()>255 ||
                sequences.transitions.size()!=sequences.nodes.size()*sequences.nodes.size()) return false;
            for(size_t i=0;i<sequences.transitions.size();++i)
                if(sequences.transitions[i]>sequences.nodes.size()) return false;
            for(size_t i=0;i<sequences.sequences.size();++i)
            {
                const Mdl44Sequence::Sequence &seq=sequences.sequences[i];
                if(seq.entryNode<0 || seq.exitNode<0 || static_cast<size_t>(seq.entryNode)>sequences.nodes.size() ||
                   static_cast<size_t>(seq.exitNode)>sequences.nodes.size()) return false;
                for(size_t j=0;j<seq.animations.size();++j)
                    if(seq.animations[j]>=animations.clips.size()) return false;
            }
            Group group; group.name=name; group.skeleton=skeleton; group.animations=animations; group.sequences=sequences;
            if (attachments) group.attachments=*attachments;
            group.ikValid=ikChains!=NULL;
            if (ikChains) group.ikChains=*ikChains;
            const Mdl44Skeleton::Skeleton &master=m_groups.empty()?skeleton:m_groups[0].skeleton;
            if(!Mdl44Sequence::MapBones(master,skeleton,group.masterBone)) return false;
            group.boneMap.assign(master.bones.size(),-1);
            for(size_t i=0;i<group.masterBone.size();++i)
                if(group.masterBone[i]>=0) group.boneMap[group.masterBone[i]]=static_cast<int>(i);
            if (group.ikValid && (m_groups.empty() || m_groups[0].ikValid))
                Mdl44IK::MapChains(m_groups.empty()?group.ikChains:m_groups[0].ikChains,
                                   group.ikChains,group.masterBone,group.masterIKChain);
            if(poses)
            {
                group.poseDescriptions=*poses;
                for(size_t i=0;i<poses->size();++i)
                {
                    size_t index=0;
                    for(;index<m_poseParameters.size();++index)
                        if(Mdl44Sequence::EqualName((*poses)[i].name,m_poseParameters[index].name)) break;
                    if(index==m_poseParameters.size()) m_poseParameters.push_back((*poses)[i]);
                    group.masterPose.push_back(static_cast<int>(index));
                }
            }
            // SE2007 AppendNodes compares against previously appended groups.
            const size_t oldNodeCount=m_nodes.size();
            for(size_t i=0;i<sequences.nodes.size();++i)
            {
                size_t index=0;
                for(;index<oldNodeCount;++index)
                    if(Mdl44Sequence::EqualName(sequences.nodes[i],m_nodes[index])) break;
                if(index==oldNodeCount) { index=m_nodes.size(); m_nodes.push_back(sequences.nodes[i]); }
                group.masterNode.push_back(static_cast<int>(index));
            }
            // Match SE2007 AppendIKLocks: deduplicate only against earlier
            // groups; lock chain indices refer to the root model.
            const size_t oldLocks=m_autoplayLocks.size();
            if (autoplayLocks) for (size_t i=0;i<autoplayLocks->size();++i)
            {
                size_t j=0;
                for (;j<oldLocks;++j) if ((*autoplayLocks)[i].chain==m_autoplayLocks[j].chain) break;
                if (j==oldLocks) m_autoplayLocks.push_back((*autoplayLocks)[i]);
            }
            const size_t groupIndex=m_groups.size(), oldSeq=m_sequences.size(), oldAnim=m_animations.size();
            m_groups.push_back(group);
            Group &added=m_groups.back();
            // SE2007 compares names against attachments from earlier groups only.
            const size_t oldAttachments=m_attachments.size();
            for (size_t i=0;i<added.attachments.size();++i)
            {
                const Attachment &candidate=added.attachments[i];
                if (!candidate.valid || candidate.bone<0 || static_cast<size_t>(candidate.bone)>=added.masterBone.size() || added.masterBone[candidate.bone]<0) continue;
                size_t j=0;
                for (;j<oldAttachments;++j)
                {
                    const Entry &previous=m_attachments[j];
                    if (Mdl44Sequence::EqualName(candidate.name,m_groups[previous.group].attachments[previous.index].name)) break;
                }
                if (j==oldAttachments) { Entry entry={groupIndex,i}; m_attachments.push_back(entry); }
            }
            // As in SE2007, duplicates are looked up among previously added groups.
            for(size_t i=0;i<sequences.sequences.size();++i)
            {
                const Mdl44Sequence::Sequence &seq=sequences.sequences[i]; size_t found=oldSeq;
                for(size_t j=0;j<oldSeq;++j)
                {
                    const Entry &entry=m_sequences[j];
                    if(Mdl44Sequence::EqualName(seq.label,m_groups[entry.group].sequences.sequences[entry.index].label))
                    { found=j; break; }
                }
                if(found==oldSeq)
                {
                    found=m_sequences.size(); Entry entry={groupIndex,i}; m_sequences.push_back(entry);
                }
                else
                {
                    const Entry &old=m_sequences[found];
                    if(m_groups[old.group].sequences.sequences[old.index].flags & 0x0800)
                    { Entry entry={groupIndex,i}; m_sequences[found]=entry; }
                }
                added.masterSequence.push_back(found);
            }
            for(size_t i=0;i<animations.clips.size();++i)
            {
                size_t found=oldAnim;
                for(size_t j=0;j<oldAnim;++j)
                {
                    const Entry &entry=m_animations[j];
                    if(Mdl44Sequence::EqualName(animations.clips[i].name,m_groups[entry.group].animations.clips[entry.index].name))
                    { found=j; break; }
                }
                if(found==oldAnim)
                { found=m_animations.size(); Entry entry={groupIndex,i}; m_animations.push_back(entry); }
                added.masterAnimation.push_back(found);
            }
            return true;
        }
        const std::vector<Group> &Groups() const { return m_groups; }
        const std::vector<Mdl44Blend::PoseParameter> &PoseParameters() const { return m_poseParameters; }
        const std::vector<Entry> &Sequences() const { return m_sequences; }
        const std::vector<Entry> &Animations() const { return m_animations; }
        const std::vector<Entry> &Attachments() const { return m_attachments; }
        const std::vector<Mdl44Sequence::IKLock> &AutoplayLocks() const { return m_autoplayLocks; }
        bool GetAttachment(size_t index, const Attachment *&attachment, int &masterBone) const
        {
            if (index>=m_attachments.size()) return false;
            const Entry &entry=m_attachments[index];
            if (entry.group>=m_groups.size()) return false;
            const Group &group=m_groups[entry.group];
            if (entry.index>=group.attachments.size()) return false;
            const Attachment &item=group.attachments[entry.index];
            if (!item.valid || item.bone<0 || static_cast<size_t>(item.bone)>=group.masterBone.size() || group.masterBone[item.bone]<0) return false;
            attachment=&item; masterBone=group.masterBone[item.bone]; return true;
        }
        // A sole one-frame clip is static even when it comes from an included group.
        bool AnimationSummary(int &count, bool &singleFrame) const
        {
            if (m_groups.empty() || m_animations.size()>static_cast<size_t>(INT32_MAX)) return false;
            const int result=static_cast<int>(m_animations.size());
            bool oneFrame=false;
            if (result==1)
            {
                const Entry &where=m_animations[0];
                if (where.group>=m_groups.size() || where.index>=m_groups[where.group].animations.clips.size()) return false;
                const int frames=m_groups[where.group].animations.clips[where.index].frames;
                if (frames<=0) return false;
                oneFrame=frames==1;
            }
            count=result; singleFrame=oneFrame; return true;
        }
        const Mdl44Sequence::Sequence *GetSequence(size_t index) const
        {
            if(index>=m_sequences.size()) return NULL;
            const Entry &entry=m_sequences[index];
            if(entry.group>=m_groups.size() || entry.index>=m_groups[entry.group].sequences.sequences.size()) return NULL;
            return &m_groups[entry.group].sequences.sequences[entry.index];
        }
        bool SequenceNodes(size_t index, int &entry, int &exit, int &flags, float &exitPhase) const
        {
            if(index>=m_sequences.size()) return false;
            const Entry &where=m_sequences[index];
            const Mdl44Sequence::Sequence *seq=GetSequence(index);
            if(!seq || where.group>=m_groups.size()) return false;
            const Group &group=m_groups[where.group];
            if(seq->entryNode<0 || seq->exitNode<0 || static_cast<size_t>(seq->entryNode)>group.masterNode.size() ||
               static_cast<size_t>(seq->exitNode)>group.masterNode.size()) return false;
            entry=seq->entryNode ? group.masterNode[seq->entryNode-1]+1 : 0;
            exit=seq->exitNode ? group.masterNode[seq->exitNode-1]+1 : 0;
            flags=seq->nodeFlags;
            exitPhase=std::isfinite(seq->exitPhase) ? seq->exitPhase : 0.0f;
            return true;
        }
        // SE2007 uses the local transition table for standalone models. Its
        // virtual-model transition graph is not connected and returns the goal node.
        int FindTransitionSequence(int current, int goal, int &direction) const
        {
            if(current<0 || goal<0) return goal;
            int currentEntry,currentExit,currentFlags,goalEntry,goalExit,goalFlags;
            float currentPhase,goalPhase;
            if(!SequenceNodes(static_cast<size_t>(current),currentEntry,currentExit,currentFlags,currentPhase) ||
               !SequenceNodes(static_cast<size_t>(goal),goalEntry,goalExit,goalFlags,goalPhase)) return goal;
            if(!currentEntry || !goalEntry) { direction=1; return goal; }
            const int end=direction>0 ? currentExit : currentEntry;
            if(end==goalEntry) { direction=1; return goal; }
            if(end<=0 || m_groups.empty()) return goal;
            int intermediate=goalEntry;
            const Mdl44Sequence::Data &root=m_groups[0].sequences;
            if(root.includes.empty())
            {
                const size_t count=root.nodes.size();
                if(static_cast<size_t>(end)>count || static_cast<size_t>(goalEntry)>count) return goal;
                intermediate=root.transitions[(static_cast<size_t>(end)-1)*count+static_cast<size_t>(goalEntry)-1];
            }
            if(!intermediate) return goal;
            for(size_t i=0;i<m_sequences.size();++i)
            {
                int from,to,flags; float phase;
                if(!SequenceNodes(i,from,to,flags,phase)) continue;
                if(from==end && to==intermediate) { direction=1; return static_cast<int>(i); }
                if(flags && to==end && from==intermediate) { direction=-1; return static_cast<int>(i); }
            }
            return goal;
        }
        bool GetSequenceInfo(size_t index, SequenceInfo &out) const
        {
            if(index>=m_sequences.size()) return false;
            const Entry &entry=m_sequences[index];
            if(entry.group>=m_groups.size() || entry.index>=m_groups[entry.group].sequences.sequences.size()) return false;
            const Group &group=m_groups[entry.group];
            const Mdl44Sequence::Sequence &seq=group.sequences.sequences[entry.index];
            SequenceInfo info={seq.flags,0.0f,false};
            // SE2007 duration requires pose parameters for multi-animation blends.
            if(seq.animations.size()==1 && seq.animations[0]<group.animations.clips.size())
            {
                const Mdl44Animation::Descriptor &clip=group.animations.clips[seq.animations[0]];
                info.duration=clip.fps>0 && clip.frames>1 ? (clip.frames-1)/clip.fps : 0.0f;
                info.hasDuration=true;
            }
            out=info; return true;
        }
        const Entry *FindSequence(const char *name) const
        {
            if(!name) return NULL;
            for(size_t i=0;i<m_sequences.size();++i)
            {
                const Entry &entry=m_sequences[i];
                if(Mdl44Sequence::EqualName(m_groups[entry.group].sequences.sequences[entry.index].label,name)) return &entry;
            }
            return NULL;
        }
    private:
        std::vector<Mdl44Sequence::IKLock> m_autoplayLocks;
        std::vector<Mdl44Blend::PoseParameter> m_poseParameters;
        std::vector<std::string> m_nodes;
        std::vector<Group> m_groups;
        std::vector<Entry> m_sequences, m_animations, m_attachments;
    };
}
#endif
