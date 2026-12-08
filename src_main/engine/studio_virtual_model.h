// Virtual model composition and queries, following SE2007 virtualmodel_t.
// Format-specific readers and model-buffer lifetime are supplied by the caller.
#ifndef ENGINE_STUDIO_VIRTUAL_MODEL_H
#define ENGINE_STUDIO_VIRTUAL_MODEL_H
#include "studio_virtual_types.h"

namespace StudioVirtual
{
    inline bool SpanInBuffer(const std::shared_ptr<const StudioModelBuffer> &buffer,const void *data,size_t size)
    {
        if (!buffer || (size && !data)) return false;
        const uintptr_t base=reinterpret_cast<uintptr_t>(buffer->Data()), at=reinterpret_cast<uintptr_t>(data);
        return at>=base && at-base<=buffer->Size() && size<=buffer->Size()-static_cast<size_t>(at-base);
    }
    // Validate the relative bone name before resolving it through the record.
    inline bool BoneNameInBuffer(const std::shared_ptr<const StudioModelBuffer> &buffer,const unsigned char *record)
    {
        if (!SpanInBuffer(buffer,record,sizeof(Studio44::bone_t))) return false;
        int32_t offset; std::memcpy(&offset,record,sizeof(offset));
        const Studio44::studiohdr_t *header=buffer->Header();
        if (!header || header->length<0 || static_cast<size_t>(header->length)>buffer->Size()) return false;
        const size_t length=static_cast<size_t>(header->length), start=static_cast<size_t>(record-buffer->Data());
        if (start>length || sizeof(Studio44::bone_t)>length-start) return false;
        const int64_t name=static_cast<int64_t>(start)+offset;
        if (name<0 || static_cast<uint64_t>(name)>=length) return false;
        const char *begin=reinterpret_cast<const char *>(buffer->Data()+static_cast<size_t>(name));
        const char *end=static_cast<const char *>(std::memchr(begin,0,length-static_cast<size_t>(name)));
        return end && end!=begin;
    }
    // Names in parsed group records must point into the retained MDL buffer.
    inline bool NameInBuffer(const std::shared_ptr<const StudioModelBuffer> &buffer,const char *name)
    {
        if (!buffer || !name) return false;
        const uintptr_t base=reinterpret_cast<uintptr_t>(buffer->Data()), at=reinterpret_cast<uintptr_t>(name);
        return at>=base && at-base<buffer->Size() &&
            std::memchr(name,0,buffer->Size()-static_cast<size_t>(at-base))!=NULL;
    }
    class Model
    {
    public:
        bool Append(const char *name, const Mdl44Skeleton::Skeleton &skeleton,
                    const Mdl44Animation::Animations &animations, const Mdl44Sequence::Data &sequences,
                    const std::vector<Mdl44Blend::PoseParameter> *poses = NULL,
                    const std::vector<Attachment> *attachments = NULL,
                    const std::vector<Mdl44IK::Chain> *ikChains = NULL,
                    const std::vector<Mdl44Sequence::IKLock> *autoplayLocks = NULL,
                    const std::shared_ptr<const StudioModelBuffer> &sourceOwner = std::shared_ptr<const StudioModelBuffer>())
        {
            if (!name || !*name || skeleton.bones.empty() || sequences.nodes.size()>255 ||
                sequences.transitions.size!=sequences.nodes.size()*sequences.nodes.size() ||
                (sequences.transitions.size && !sequences.transitions.data)) return false;
            if (sourceOwner)
            {
                const Studio44::studiohdr_t *header=sourceOwner->Header();
                if (!header || header->boneindex<0 || header->numbones<0 ||
                    static_cast<size_t>(header->numbones)!=skeleton.bones.size() ||
                    skeleton.bones.stride!=sizeof(Studio44::bone_t) ||
                    static_cast<size_t>(header->boneindex)>sourceOwner->Size() ||
                    skeleton.bones.records!=sourceOwner->Data()+static_cast<size_t>(header->boneindex)) return false;
                for (size_t i=0;i<skeleton.bones.size();++i)
                    if (!BoneNameInBuffer(sourceOwner,skeleton.bones[i].record)) return false;
            }
            if (sourceOwner && sequences.transitions.size &&
                !SpanInBuffer(sourceOwner,sequences.transitions.data,sequences.transitions.size)) return false;
            if (sourceOwner && sequences.includes.size() &&
                (sequences.includes.data!=sourceOwner->Data() || sequences.includes.length!=sourceOwner->Size() ||
                 sequences.includes.offset>sequences.includes.length ||
                 sequences.includes.size()>(sequences.includes.length-sequences.includes.offset)/8)) return false;
            for(size_t i=0;i<sequences.transitions.size;++i)
                if(sequences.transitions.data[i]>sequences.nodes.size()) return false;
            for(size_t i=0;i<sequences.sequences.size();++i)
            {
                const Mdl44Sequence::Sequence &seq=sequences.sequences[i];
                if(seq.entryNode<0 || seq.exitNode<0 || static_cast<size_t>(seq.entryNode)>sequences.nodes.size() ||
                   static_cast<size_t>(seq.exitNode)>sequences.nodes.size()) return false;
                if (seq.animations.size() && (!seq.animations.data || seq.animations.size()>SIZE_MAX/2 ||
                    (sourceOwner && !SpanInBuffer(sourceOwner,seq.animations.data,seq.animations.size()*2)))) return false;
                if (seq.boneWeights.size() && (!seq.boneWeights.data || seq.boneWeights.size()>SIZE_MAX/sizeof(float) ||
                    (sourceOwner && !SpanInBuffer(sourceOwner,seq.boneWeights.data,seq.boneWeights.size()*sizeof(float))))) return false;
                if (seq.layers.size() && (!seq.layers.data || seq.layers.size()>SIZE_MAX/24 ||
                    (sourceOwner && !SpanInBuffer(sourceOwner,seq.layers.data,seq.layers.size()*24)))) return false;
                if (seq.ikLocks.size() && (!seq.ikLocks.data || seq.ikLocks.size()>SIZE_MAX/32 ||
                    (sourceOwner && !SpanInBuffer(sourceOwner,seq.ikLocks.data,seq.ikLocks.size()*32)))) return false;
                if (seq.events.validCount>seq.events.rawCount || (seq.events.rawCount &&
                    (!seq.events.data || seq.events.rawCount>SIZE_MAX/80 ||
                     (sourceOwner && (!SpanInBuffer(sourceOwner,seq.events.data,seq.events.rawCount*80) ||
                      seq.events.offset!=static_cast<size_t>(reinterpret_cast<uintptr_t>(seq.events.data)-reinterpret_cast<uintptr_t>(sourceOwner->Data()))))))) return false;
                for(size_t j=0;j<seq.animations.size();++j)
                    if(seq.animations[j]>=animations.clips.size()) return false;
            }
            Group group; group.name=name; group.skeleton=skeleton; group.animations=animations; group.sequences=sequences;
            if (attachments)
            {
                if (sourceOwner)
                    for (size_t i=0;i<attachments->size();++i)
                        if ((*attachments)[i].valid && !NameInBuffer(sourceOwner,(*attachments)[i].name)) return false;
                group.attachments=*attachments;
            }
            if (sourceOwner)
                for (size_t i=0;i<sequences.nodes.size();++i)
                    if (!NameInBuffer(sourceOwner,sequences.nodes[i])) return false;
            if (poses && sourceOwner)
                for (size_t i=0;i<poses->size();++i)
                    if (!NameInBuffer(sourceOwner,(*poses)[i].name)) return false;
            if (ikChains && sourceOwner)
                for (size_t i=0;i<ikChains->size();++i)
                    if (!NameInBuffer(sourceOwner,(*ikChains)[i].name)) return false;
            group.sourceOwner=sourceOwner;
            group.ikValid=ikChains!=NULL;
            if (ikChains) group.ikChains=*ikChains;
            const Mdl44Skeleton::Skeleton &master=m_groups.empty()?skeleton:m_groups[0].skeleton;
            if(!Mdl44Sequence::MapBones(master.bones,skeleton.bones,group.masterBone)) return false;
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
            added.masterAttachment.assign(added.attachments.size(),-1);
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
                if (j==oldAttachments) { j=m_attachments.size(); Entry entry={groupIndex,i}; m_attachments.push_back(entry); }
                if (j>static_cast<size_t>(INT_MAX)) return false;
                added.masterAttachment[i]=static_cast<int>(j);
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
            UpdateAutoplaySequences();
            return true;
        }
        // Rebuild after a group changes the merged sequence table.
        void UpdateAutoplaySequences()
        {
            m_autoplaySequences.clear(); m_autoplayDynamic.clear();
            for (size_t i=0;i<m_sequences.size();++i)
            {
                const Mdl44Sequence::Sequence *seq=GetSequence(i);
                if (!seq || !(seq->flags & 0x0008)) continue;
                const Entry &where=m_sequences[i]; const Group &group=m_groups[where.group];
                bool dynamic=false;
                for (size_t j=0;j<seq->animations.size();++j)
                {
                    const unsigned int clip=seq->animations[j];
                    if (clip>=group.animations.clips.size() ||
                        (group.animations.clips[clip].frames>1 && group.animations.clips[clip].fps>0)) { dynamic=true; break; }
                }
                m_autoplaySequences.push_back(static_cast<int>(i));
                m_autoplayDynamic.push_back(dynamic ? 1 : 0);
            }
        }
        const std::vector<int> &AutoplaySequences() const { return m_autoplaySequences; }
        const std::vector<unsigned char> &AutoplayDynamic() const { return m_autoplayDynamic; }
        const char *NodeName(int node) const
        { return node>0 && static_cast<size_t>(node)<=m_nodes.size() ? m_nodes[node-1] : NULL; }
        int NodeCount() const { return static_cast<int>(m_nodes.size()); }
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
        // A virtual model uses its goal node, as in SE2007 GetTransition.
        bool GetTransition(int from,int to,int &out) const
        {
            if (from<=0 || to<=0 || m_groups.empty()) return false;
            const Mdl44Sequence::Data &root=m_groups[0].sequences;
            if (!root.includes.empty()) { out=to; return true; }
            const size_t count=root.nodes.size();
            if (static_cast<size_t>(from)>count || static_cast<size_t>(to)>count ||
                root.transitions.size!=count*count || (root.transitions.size && !root.transitions.data)) return false;
            out=root.transitions.data[(static_cast<size_t>(from)-1)*count+static_cast<size_t>(to)-1];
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
            if (!GetTransition(end,goalEntry,intermediate)) return goal;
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
        std::vector<int> m_autoplaySequences;
        std::vector<unsigned char> m_autoplayDynamic;
        std::vector<Mdl44Sequence::IKLock> m_autoplayLocks;
        std::vector<Mdl44Blend::PoseParameter> m_poseParameters;
        std::vector<const char *> m_nodes;
        std::vector<Group> m_groups;
        std::vector<Entry> m_sequences, m_animations, m_attachments;
    };
}
#endif
