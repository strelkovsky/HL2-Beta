// Bounded native studio header and virtual model access, following CStudioHdr
// in SE2007. The model cache owns the virtual model and included-group data.
#ifndef ENGINE_STUDIO_HEADER_H
#define ENGINE_STUDIO_HEADER_H

#include "studio_model_data.h"
#include "mdl44_group_source.h"
#include <climits>

class CStudioHdr
{
public:
    CStudioHdr(const StudioModelData &data, const Mdl44Virtual::Model &model,
               const std::vector<Mdl44GroupSource> &sources)
        : m_data(data), m_model(model), m_sources(sources) {}

    const Studio44::studiohdr_t *GetRenderHdr() const { return m_data.header; }
    int GetNumSeq() const { return static_cast<int>(m_model.Sequences().size()); }
    const Mdl44Sequence::Sequence *pSeqdesc(int sequence) const
    { return sequence>=0 ? m_model.GetSequence(static_cast<size_t>(sequence)) : NULL; }
    const Mdl44Animation::Descriptor *pAnimdesc(int animation) const
    {
        if (animation<0 || static_cast<size_t>(animation)>=m_model.Animations().size()) return NULL;
        const Mdl44Virtual::Entry &where=m_model.Animations()[animation];
        if (where.group>=m_model.Groups().size()) return NULL;
        const Mdl44Animation::Animations &clips=m_model.Groups()[where.group].animations;
        return where.index<clips.clips.size() ? &clips.clips[where.index] : NULL;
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
    int FindSequence(const char *name) const
    {
        const Mdl44Virtual::Entry *entry=m_model.FindSequence(name);
        return entry ? static_cast<int>(entry-&m_model.Sequences()[0]) : -1;
    }
    int FindActivity(const char *name) const
    {
        if (!name) return -1;
        int best=-1, bestWeight=-1;
        for (size_t i=0;i<m_model.Sequences().size();++i)
        {
            const Mdl44Sequence::Sequence *seq=m_model.GetSequence(i);
            if (!seq || seq->activity.empty() || !Mdl44Sequence::EqualName(seq->activity,name)) continue;
            const int weight=seq->activityWeight>0 ? seq->activityWeight : 1;
            if (weight>bestWeight) { best=static_cast<int>(i); bestWeight=weight; }
        }
        return best;
    }
    const char *SequenceString(int sequence, bool activity) const
    {
        if (sequence<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return NULL;
        const Mdl44Virtual::Entry &where=m_model.Sequences()[sequence];
        if (where.group>=m_sources.size() || where.index>static_cast<size_t>(INT_MAX)) return NULL;
        const Mdl44GroupSource &source=m_sources[where.group];
        Studio44::studiohdr_t header; const char *text=NULL;
        if (!source.Data() || !Studio44::ReadHeader(source.Data(),source.Size(),sizeof(header),header) ||
            !Studio44::LocalSequenceString(source.Data(),source.Size(),header,static_cast<int>(where.index),activity,text)) return NULL;
        return text;
    }
    bool pBone(int index, Studio44::bone_t &bone, const char *&name, const char *&surface) const
    { return m_data.header && Studio44::Bone(m_data.bytes,m_data.length,*m_data.header,index,bone,name,surface); }
    int FindBone(const char *name) const
    {
        if (!m_data.header || !name) return -1;
        for (int i=0;i<m_data.header->numbones;++i)
        {
            Studio44::bone_t bone; const char *boneName,*surface;
            if (!pBone(i,bone,boneName,surface)) return -1;
            if (Mdl44Sequence::EqualName(boneName,name)) return i;
        }
        return -1;
    }
private:
    int Relative(int sequence, int local, bool animation) const
    {
        if (sequence<0 || local<0 || static_cast<size_t>(sequence)>=m_model.Sequences().size()) return -1;
        const Mdl44Virtual::Entry &entry=m_model.Sequences()[sequence];
        if (entry.group>=m_model.Groups().size()) return -1;
        const Mdl44Virtual::Group &group=m_model.Groups()[entry.group];
        const std::vector<size_t> &mapping=animation ? group.masterAnimation : group.masterSequence;
        const size_t total=animation ? m_model.Animations().size() : m_model.Sequences().size();
        if (static_cast<size_t>(local)>=mapping.size() || mapping[local]>=total || mapping[local]>INT_MAX) return -1;
        return static_cast<int>(mapping[local]);
    }
    StudioModelData m_data;
    const Mdl44Virtual::Model &m_model;
    const std::vector<Mdl44GroupSource> &m_sources;
};
#endif
