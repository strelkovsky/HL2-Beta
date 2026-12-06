// Validated MDL 44 local sequence and included-model metadata.
// Sequence blending and event playback consume this shared metadata.
#ifndef ENGINE_MDL44_SEQUENCE_H
#define ENGINE_MDL44_SEQUENCE_H
#include "mdl44_animation.h"
#include <cctype>

namespace Mdl44Sequence
{
    struct Layer
    {
        int16_t sequence, pose;
        int32_t flags;
        float start, peak, tail, end;
        bool validTiming;
    };
    // poseValue is the unnormalized value of the child's shared pose parameter.
    inline bool LayerTiming(const Layer &layer,float cycle,float weight,float poseValue,bool local,float &childCycle,float &childWeight)
    {
        childWeight=0; childCycle=cycle;
        if (!layer.validTiming || !std::isfinite(cycle) || !std::isfinite(weight) || !std::isfinite(poseValue)) return false;
        if (layer.start==layer.end) { childWeight=weight; return true; }
        const bool poseDriven=!local && (layer.flags & 0x4000)!=0;
        const float index=poseDriven ? poseValue : cycle;
        if(index<layer.start || index>=layer.end) return true;
        float amount=1;
        if(index<layer.peak && layer.start!=layer.peak) amount=(index-layer.start)/(layer.peak-layer.start);
        else if(index>layer.tail && layer.end!=layer.tail) amount=(layer.end-index)/(layer.end-layer.tail);
        if (!std::isfinite(amount) || amount<0 || amount>1) return false;
        if(layer.flags & 0x40) amount=amount*amount*(3-2*amount);
        if((layer.flags & 0x80) && index>layer.tail)
        { float denom=1-weight+amount*weight; childWeight=denom>0 ? amount*weight/denom : 0; }
        else childWeight=(layer.flags & 0x200) ? amount : weight*amount;
        if(!poseDriven) childCycle=(cycle-layer.start)/(layer.end-layer.start);
        return true;
    }
    struct IKLock { int32_t chain, flags; float positionWeight, localRotationWeight; };
    struct Event { float cycle; int32_t event, type; std::string options, name; };
    struct Sequence
    {
        std::string label, activity;
        int32_t flags, width, height, activityWeight;
        int32_t entryNode, exitNode, nodeFlags, ikRuleCount;
        float entryPhase, exitPhase;
        float fadeInTime, fadeOutTime;
        float boundsMin[3], boundsMax[3];
        std::vector<unsigned int> animations;
        std::vector<float> boneWeights;
        std::vector<Layer> layers;
        std::vector<IKLock> ikLocks;
        std::vector<Event> events;
    };
    // SE2007 uses the shorter of the old sequence fade-out and the new
    // sequence fade-in. STUDIO_SNAP bypasses interpolation entirely.
    inline bool TransitionTime(const Sequence &previous,const Sequence &next,float &seconds)
    {
        if (next.flags & 0x0002) { seconds=0.0f; return true; }
        if (!std::isfinite(previous.fadeOutTime) || previous.fadeOutTime<0.0f ||
            !std::isfinite(next.fadeInTime) || next.fadeInTime<0.0f) return false;
        seconds=previous.fadeOutTime<next.fadeInTime ? previous.fadeOutTime : next.fadeInTime;
        return true;
    }
    struct Include { std::string label, name; };
    struct Data
    {
        std::vector<Sequence> sequences;
        std::vector<Include> includes;
        std::vector<std::string> nodes;
        std::vector<unsigned char> transitions;
    };

    inline bool RelativeString(const unsigned char *p, size_t size, size_t base, int32_t offset, std::string &out)
    {
        const int64_t at=static_cast<int64_t>(base)+offset;
        if (at<0 || static_cast<uint64_t>(at)>=size) return false;
        const char *start=reinterpret_cast<const char *>(p+static_cast<size_t>(at));
        const char *end=static_cast<const char *>(std::memchr(start,0,size-static_cast<size_t>(at)));
        if (!end) return false;
        out.assign(start,end); return true;
    }
    inline bool Parse(const unsigned char *p, size_t size, Data &out)
    {
        using namespace Mdl44Skeleton;
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(p,size,344,header)) return false;
        const size_t length=static_cast<size_t>(header.length), seqCount=static_cast<uint32_t>(header.numlocalseq), seqStart=static_cast<uint32_t>(header.localseqindex);
        const size_t includeCount=static_cast<uint32_t>(header.numincludemodels), includeStart=static_cast<uint32_t>(header.includemodelindex), animCount=static_cast<uint32_t>(header.numlocalanim);
        const size_t seqSize=212;
        if (length<344 || length>size || seqStart>length || seqCount>(length-seqStart)/seqSize ||
            includeStart>length || includeCount>(length-includeStart)/8) return false;
        Data parsed;
        // Node names are header-relative; transitions are a square byte table.
        if(header.numlocalnodes<0 || header.numlocalnodes>255 || header.localnodeindex<0 || header.localnodenameindex<0) return false;
        const size_t nodeCount=static_cast<size_t>(header.numlocalnodes);
        const size_t nodeStart=static_cast<size_t>(header.localnodeindex), nameStart=static_cast<size_t>(header.localnodenameindex);
        if(nodeStart>length || nodeCount*nodeCount>length-nodeStart || nameStart>length || nodeCount>(length-nameStart)/4) return false;
        for(size_t i=0;i<nodeCount;++i)
        {
            std::string name;
            if(!RelativeString(p,length,0,ReadI32(p,nameStart+i*4),name) || name.empty()) return false;
            parsed.nodes.push_back(name);
        }
        for(size_t i=0;i<nodeCount*nodeCount;++i)
        {
            const unsigned char node=p[nodeStart+i];
            if(node>nodeCount) return false;
            parsed.transitions.push_back(node);
        }
        for(size_t i=0;i<seqCount;++i)
        {
            const size_t at=seqStart+i*seqSize;
            Sequence seq; seq.flags=ReadI32(p,at+12); seq.width=ReadI32(p,at+68); seq.height=ReadI32(p,at+72); seq.activityWeight=ReadI32(p,at+20);
            seq.ikRuleCount=ReadI32(p,at+144);
            if (seq.ikRuleCount<0 || seq.ikRuleCount>256) return false;
            seq.entryNode=ReadI32(p,at+112); seq.exitNode=ReadI32(p,at+116); seq.nodeFlags=ReadI32(p,at+120);
            std::memcpy(&seq.entryPhase,p+at+124,sizeof(seq.entryPhase));
            std::memcpy(&seq.exitPhase,p+at+128,sizeof(seq.exitPhase));
            if(seq.entryNode<0 || seq.exitNode<0 || static_cast<size_t>(seq.entryNode)>nodeCount || static_cast<size_t>(seq.exitNode)>nodeCount) return false;
            // SE2007 mstudioseqdesc_t stores sequence bounds before the blend grid.
            std::memcpy(seq.boundsMin,p+at+32,sizeof(seq.boundsMin));
            std::memcpy(seq.boundsMax,p+at+44,sizeof(seq.boundsMax));
            // Fade-in and fade-out from the SE2007 212-byte sequence descriptor.
            std::memcpy(&seq.fadeInTime,p+at+104,sizeof(seq.fadeInTime));
            std::memcpy(&seq.fadeOutTime,p+at+108,sizeof(seq.fadeOutTime));
            const int32_t activityOffset=ReadI32(p,at+8);
            if(activityOffset && !RelativeString(p,length,at,activityOffset,seq.activity)) return false;
            const int32_t blendCount=ReadI32(p,at+56), blendOffset=ReadI32(p,at+60);
            if (!RelativeString(p,length,at,ReadI32(p,at+4),seq.label) || seq.label.empty() ||
                seq.width<=0 || seq.height<=0 || blendCount<=0 ||
                static_cast<int64_t>(seq.width)*seq.height!=blendCount || blendOffset<0 ||
                static_cast<size_t>(blendOffset)>length-at) return false;
            const size_t blendStart=at+static_cast<size_t>(blendOffset);
            if (static_cast<size_t>(blendCount)>(length-blendStart)/2) return false;
            for(int32_t j=0;j<blendCount;++j)
            {
                const int16_t anim=Mdl44Animation::ReadI16(p,blendStart+size_t(j)*2);
                if (anim<0 || static_cast<size_t>(anim)>=animCount) return false;
                seq.animations.push_back(static_cast<unsigned int>(anim));
            }
            const int32_t eventCount=ReadI32(p,at+24), eventOffset=ReadI32(p,at+28);
            if (eventCount<0 || eventOffset<0 || static_cast<size_t>(eventOffset)>length-at) return false;
            const size_t eventStart=at+static_cast<size_t>(eventOffset);
            if (static_cast<size_t>(eventCount)>(length-eventStart)/80) return false;
            for(int32_t j=0;j<eventCount;++j)
            {
                const size_t pos=eventStart+static_cast<size_t>(j)*80; Event e;
                std::memcpy(&e.cycle,p+pos,4); e.event=ReadI32(p,pos+4); e.type=ReadI32(p,pos+8);
                const char *options=reinterpret_cast<const char *>(p+pos+12);
                const char *end=static_cast<const char *>(std::memchr(options,0,64));
                // Some retail models contain NaN event cycles (e.g. APC).
                // Such events cannot match a cycle interval; ignore them while
                // retaining the model and all valid events.
                if (!std::isfinite(e.cycle)) continue;
                if (!end) return false;
                e.options.assign(options,end);
                // SE2007 mstudioevent_t stores a relative event-name offset
                // after options. Old numeric events can leave it at zero.
                const int32_t nameOffset=ReadI32(p,pos+76);
                if (nameOffset && !RelativeString(p,length,pos,nameOffset,e.name)) return false;
                if ((e.type & (1 << 10)) && e.name.empty()) return false;
                seq.events.push_back(e);
            }
            const int32_t layerCount=ReadI32(p,at+148), layerOffset=ReadI32(p,at+152);
            const int32_t weightOffset=ReadI32(p,at+156);
            const size_t boneCount=static_cast<uint32_t>(header.numbones);
            if (layerCount<0 || layerOffset<0 || weightOffset<0 || boneCount>128 ||
                static_cast<size_t>(layerOffset)>length-at || static_cast<size_t>(weightOffset)>length-at) return false;
            const size_t layerStart=at+static_cast<size_t>(layerOffset), weightStart=at+static_cast<size_t>(weightOffset);
            if (static_cast<size_t>(layerCount)>(length-layerStart)/24 || boneCount>(length-weightStart)/4) return false;
            for(size_t j=0;j<boneCount;++j)
            {
                float weight; std::memcpy(&weight,p+weightStart+j*4,4);
                if (!std::isfinite(weight) || weight<0.0f || weight>1.0f) return false;
                seq.boneWeights.push_back(weight);
            }
            for(int32_t j=0;j<layerCount;++j)
            {
                const size_t pos=layerStart+size_t(j)*24; Layer layer;
                layer.sequence=Mdl44Animation::ReadI16(p,pos); layer.pose=Mdl44Animation::ReadI16(p,pos+2);
                layer.flags=ReadI32(p,pos+4);
                std::memcpy(&layer.start,p+pos+8,4); std::memcpy(&layer.peak,p+pos+12,4);
                std::memcpy(&layer.tail,p+pos+16,4); std::memcpy(&layer.end,p+pos+20,4);
                if (layer.sequence<0 || static_cast<size_t>(layer.sequence)>=seqCount) return false;
                // Some retail animation groups contain non-finite editor data.
                // Keep the sequence but never evaluate an invalid layer.
                layer.validTiming=std::isfinite(layer.start) && std::isfinite(layer.peak) &&
                                  std::isfinite(layer.tail) && std::isfinite(layer.end);
                seq.layers.push_back(layer);
            }
            // mstudioiklock_t is a 32-byte sequence-relative record in v44.
            const int32_t lockCount=ReadI32(p,at+164), lockOffset=ReadI32(p,at+168);
            if (lockCount<0 || lockCount>256 || lockOffset<0 || static_cast<size_t>(lockOffset)>length-at) return false;
            const size_t lockStart=at+static_cast<size_t>(lockOffset);
            if (static_cast<size_t>(lockCount)>(length-lockStart)/32) return false;
            for (int32_t j=0;j<lockCount;++j)
            {
                const size_t pos=lockStart+size_t(j)*32; IKLock lock;
                lock.chain=ReadI32(p,pos); lock.flags=ReadI32(p,pos+12);
                std::memcpy(&lock.positionWeight,p+pos+4,4);
                std::memcpy(&lock.localRotationWeight,p+pos+8,4);
                if (lock.chain<0 || !std::isfinite(lock.positionWeight) || !std::isfinite(lock.localRotationWeight) ||
                    lock.positionWeight<0 || lock.positionWeight>1 || lock.localRotationWeight<0 || lock.localRotationWeight>1) return false;
                seq.ikLocks.push_back(lock);
            }
            parsed.sequences.push_back(seq);
        }
        for(size_t i=0;i<includeCount;++i)
        {
            const size_t at=includeStart+i*8; Include item;
            if (!RelativeString(p,length,at,ReadI32(p,at),item.label) ||
                !RelativeString(p,length,at,ReadI32(p,at+4),item.name) || item.name.empty()) return false;
            parsed.includes.push_back(item);
        }
        out=parsed; return true;
    }
    // Invalid bounds should not invalidate the entire model or overwrite callers' outputs.
    inline bool Bounds(const Sequence &sequence, float *mins, float *maxs)
    {
        if(!mins || !maxs) return false;
        for(int i=0;i<3;++i)
            if(!std::isfinite(sequence.boundsMin[i]) || !std::isfinite(sequence.boundsMax[i]) ||
               sequence.boundsMin[i]>sequence.boundsMax[i]) return false;
        std::memcpy(mins,sequence.boundsMin,sizeof(sequence.boundsMin));
        std::memcpy(maxs,sequence.boundsMax,sizeof(sequence.boundsMax));
        return true;
    }
    inline bool EqualName(const std::string &a, const std::string &b)
    {
        if(a.size()!=b.size()) return false;
        for(size_t i=0;i<a.size();++i)
            if(std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i]))) return false;
        return true;
    }
    inline const Sequence *Find(const Data &data, const char *label)
    {
        if (!label) return NULL;
        for(size_t i=0;i<data.sequences.size();++i)
            if(EqualName(data.sequences[i].label,label)) return &data.sequences[i];
        return NULL;
    }
    // SE2007 virtualgroup_t::masterBone: local included-model bone -> master bone.
    // A missing bone is represented by -1, as in the engine's virtual model.
    inline bool MapBones(const Mdl44Skeleton::Skeleton &master, const Mdl44Skeleton::Skeleton &local,
                         std::vector<int> &out)
    {
        if(master.bones.empty() || local.bones.empty()) return false;
        std::vector<int> result(local.bones.size(),-1);
        for(size_t i=0;i<local.bones.size();++i)
            for(size_t j=0;j<master.bones.size();++j)
                if(EqualName(local.bones[i].name,master.bones[j].name)) { result[i]=static_cast<int>(j); break; }
        out.swap(result); return true;
    }
}
#endif
