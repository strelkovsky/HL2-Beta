// Validated MDL 44 local sequence and included-model metadata.
// Sequence blending and event playback consume this shared metadata.
#ifndef ENGINE_MDL44_SEQUENCE_H
#define ENGINE_MDL44_SEQUENCE_H
#include <string>
#include "mdl44_animation.h"
#include "studio_model_buffer.h"
#include <memory>
#include "../game_shared/studio_bone_sequence.h"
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
    // SE2007 mstudioautolayer_t records use a 24-byte local table.
    struct LayerTable
    {
        LayerTable() : data(NULL), count(0) {}
        LayerTable(const unsigned char *bytes,size_t size) : data(bytes), count(size) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        Layer operator[](size_t index) const
        {
            const unsigned char *p=data+index*24; Layer layer;
            std::memcpy(&layer.sequence,p,2); std::memcpy(&layer.pose,p+2,2);
            std::memcpy(&layer.flags,p+4,4); std::memcpy(&layer.start,p+8,4);
            std::memcpy(&layer.peak,p+12,4); std::memcpy(&layer.tail,p+16,4); std::memcpy(&layer.end,p+20,4);
            layer.validTiming=std::isfinite(layer.start) && std::isfinite(layer.peak) &&
                std::isfinite(layer.tail) && std::isfinite(layer.end);
            return layer;
        }
        const unsigned char *data; size_t count;
    };
    // poseValue is the unnormalized value of the child's shared pose parameter.
    inline bool LayerTiming(const Layer &layer,float cycle,float weight,float poseValue,bool local,float &childCycle,float &childWeight)
    {
        childWeight=0; childCycle=cycle;
        return layer.validTiming && StudioBoneSequence::LayerTiming(layer.start,layer.peak,layer.tail,layer.end,
            cycle,weight,poseValue,true,(layer.flags & 0x40)!=0,(layer.flags & 0x80)!=0,
            (layer.flags & 0x200)!=0,!local && (layer.flags & 0x4000)!=0,childCycle,childWeight);
    }
    struct IKLock { int32_t chain, flags; float positionWeight, localRotationWeight; };
    // SE2007 mstudioiklock_t records are 32 bytes and sequence-relative.
    struct IKLockTable
    {
        IKLockTable() : data(NULL), count(0) {}
        IKLockTable(const unsigned char *bytes,size_t size) : data(bytes), count(size) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        IKLock operator[](size_t index) const
        {
            const unsigned char *p=data+index*32; IKLock lock;
            std::memcpy(&lock.chain,p,4); std::memcpy(&lock.positionWeight,p+4,4);
            std::memcpy(&lock.localRotationWeight,p+8,4); std::memcpy(&lock.flags,p+12,4);
            return lock;
        }
        const unsigned char *data; size_t count;
    };
    struct Event { size_t offset; };
    struct EventData { float cycle; int32_t event, type; const char *options, *name; };
    // Records with non-finite cycles are skipped, as in the original parser.
    // The usual all-finite table has constant-time indexing.
    struct EventTable
    {
        EventTable() : data(NULL), offset(0), rawCount(0), validCount(0) {}
        size_t size() const { return validCount; }
        bool empty() const { return validCount==0; }
        Event operator[](size_t index) const
        {
            size_t raw=index;
            if (validCount!=rawCount)
            {
                size_t valid=0;
                for (raw=0;raw<rawCount;++raw)
                {
                    float cycle; std::memcpy(&cycle,data+raw*80,sizeof(cycle));
                    if (std::isfinite(cycle) && valid++==index) break;
                }
            }
            Event event={offset+raw*80}; return event;
        }
        const unsigned char *data; size_t offset,rawCount,validCount;
    };
    // SE2007 stores animation indices as possibly unaligned 16-bit values.
    struct AnimationIndices
    {
        AnimationIndices() : data(NULL), count(0), localCount(0) {}
        AnimationIndices(const unsigned char *bytes,size_t size,size_t animations=32768)
            : data(bytes), count(size), localCount(animations) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        unsigned int operator[](size_t index) const
        {
            int16_t value;
            std::memcpy(&value,data+index*2,sizeof(value));
            // SE2007 pLocalAnimdesc falls back to clip zero for a bad reference.
            // Retail Smokestack's fall sequence refers to clip 1 in a one-clip MDL.
            return value>=0 && static_cast<size_t>(value)<localCount ? static_cast<unsigned int>(value) : 0;
        }
        const unsigned char *data; size_t count, localCount;
    };
    // Bone weights are float values in the source MDL and may be unaligned.
    struct BoneWeights
    {
        BoneWeights() : data(NULL), count(0) {}
        BoneWeights(const unsigned char *bytes,size_t size) : data(bytes), count(size) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        float operator[](size_t index) const
        { float value; std::memcpy(&value,data+index*sizeof(value),sizeof(value)); return value; }
        const unsigned char *data; size_t count;
    };
    struct Sequence
    {
        const char *label; // Points into Data::owner, or the caller-owned input.
        int32_t flags;
        int32_t entryNode, exitNode, nodeFlags, ikRuleCount;
        float exitPhase;
        AnimationIndices animations; // Borrows the validated MDL blend table.
        BoneWeights boneWeights; // Borrows the validated MDL weight table.
        LayerTable layers; // Borrows the validated MDL layer table.
        IKLockTable ikLocks; // Borrows the validated MDL lock table.
        EventTable events; // Borrows the validated MDL event table.
    };
    // SE2007 uses the shorter of the old sequence fade-out and the new
    // sequence fade-in. STUDIO_SNAP bypasses interpolation entirely.
    inline bool TransitionTime(float fadeOut,float fadeIn,int nextFlags,float &seconds)
    {
        if (nextFlags & 0x0002) { seconds=0.0f; return true; }
        if (!std::isfinite(fadeOut) || fadeOut<0.0f || !std::isfinite(fadeIn) || fadeIn<0.0f) return false;
        seconds=fadeOut<fadeIn ? fadeOut : fadeIn; return true;
    }
    struct Include { const char *label, *name; };
    // Records and strings borrow the pinned MDL; offsets are record-relative.
    struct IncludeTable
    {
        IncludeTable() : data(NULL), length(0), offset(0), count(0) {}
        IncludeTable(const unsigned char *bytes,size_t size,size_t start,size_t entries)
            : data(bytes), length(size), offset(start), count(entries) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        bool Read(size_t index,Include &out) const
        {
            if (!data || offset>length || count>(length-offset)/8 || index>=count) return false;
            const size_t at=offset+index*8; int32_t labelOffset,nameOffset;
            std::memcpy(&labelOffset,data+at,4); std::memcpy(&nameOffset,data+at+4,4);
            const int64_t labelAt=static_cast<int64_t>(at)+labelOffset, nameAt=static_cast<int64_t>(at)+nameOffset;
            if (labelAt<0 || nameAt<0 || static_cast<uint64_t>(labelAt)>=length || static_cast<uint64_t>(nameAt)>=length) return false;
            Include item={reinterpret_cast<const char *>(data+static_cast<size_t>(labelAt)),reinterpret_cast<const char *>(data+static_cast<size_t>(nameAt))};
            if (!std::memchr(item.label,0,length-static_cast<size_t>(labelAt)) || !*item.name ||
                !std::memchr(item.name,0,length-static_cast<size_t>(nameAt))) return false;
            out=item; return true;
        }
        Include operator[](size_t index) const { Include item={NULL,NULL}; Read(index,item); return item; }
        const unsigned char *data; size_t length,offset,count;
    };
    struct TransitionTable
    {
        TransitionTable() : data(NULL), size(0) {}
        TransitionTable(const unsigned char *bytes,size_t count) : data(bytes), size(count) {}
        const unsigned char *data; size_t size;
    };
    struct Data
    {
        std::shared_ptr<const StudioModelBuffer> owner;
        std::vector<Sequence> sequences;
        IncludeTable includes;
        std::vector<const char *> nodes; // Names borrow the pinned MDL.
        TransitionTable transitions; // Bytes borrow the pinned MDL.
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
    // Views point into the pinned source MDL; the index retains only its offset.
    inline bool ReadEvent(const unsigned char *p, size_t length, size_t pos, EventData &out)
    {
        if (!p || pos>length || length-pos<80) return false;
        EventData e; std::memcpy(&e.cycle,p+pos,4);
        if (!std::isfinite(e.cycle)) return false;
        e.event=StudioFormat::ReadI32(p,pos+4); e.type=StudioFormat::ReadI32(p,pos+8);
        e.options=reinterpret_cast<const char *>(p+pos+12);
        if (!std::memchr(e.options,0,64)) return false;
        const int32_t offset=StudioFormat::ReadI32(p,pos+76);
        e.name="";
        if (offset)
        {
            const int64_t nameAt=static_cast<int64_t>(pos)+offset;
            if (nameAt<0 || static_cast<uint64_t>(nameAt)>=length) return false;
            e.name=reinterpret_cast<const char *>(p+static_cast<size_t>(nameAt));
            if (!std::memchr(e.name,0,length-static_cast<size_t>(nameAt))) return false;
        }
        if ((e.type & (1 << 10)) && !*e.name) return false;
        out=e; return true;
    }
    // When supplied, owner must be the same allocation as the parsed bytes.
    // Otherwise sequence labels borrow the caller's buffer.
    inline bool Parse(const unsigned char *p, size_t size, Data &out,
                      const std::shared_ptr<const StudioModelBuffer> &owner = std::shared_ptr<const StudioModelBuffer>())
    {
        if (owner && (owner->Data()!=p || owner->Size()!=size)) return false;
        using StudioFormat::ReadI32;
        using StudioFormat::ReadU32;
        StudioFormat::Header header;
        if (!StudioFormat::ReadHeader(p,size,344,header)) return false;
        const size_t length=static_cast<size_t>(header.length), seqCount=static_cast<uint32_t>(header.numlocalseq), seqStart=static_cast<uint32_t>(header.localseqindex);
        const size_t includeCount=static_cast<uint32_t>(header.numincludemodels), includeStart=static_cast<uint32_t>(header.includemodelindex), animCount=static_cast<uint32_t>(header.numlocalanim);
        const size_t seqSize=212;
        if (length<344 || length>size || seqStart>length || seqCount>(length-seqStart)/seqSize ||
            includeStart>length || includeCount>(length-includeStart)/8) return false;
        Data parsed; parsed.owner=owner;
        // Node names are header-relative; transitions are a square byte table.
        if(header.numlocalnodes<0 || header.numlocalnodes>255 || header.localnodeindex<0 || header.localnodenameindex<0) return false;
        const size_t nodeCount=static_cast<size_t>(header.numlocalnodes);
        const size_t nodeStart=static_cast<size_t>(header.localnodeindex), nameStart=static_cast<size_t>(header.localnodenameindex);
        if(nodeStart>length || nodeCount*nodeCount>length-nodeStart || nameStart>length || nodeCount>(length-nameStart)/4) return false;
        for(size_t i=0;i<nodeCount;++i)
        {
            const int32_t nameOffset=ReadI32(p,nameStart+i*4);
            if (nameOffset<0 || static_cast<size_t>(nameOffset)>=length) return false;
            const char *name=reinterpret_cast<const char *>(p+static_cast<size_t>(nameOffset));
            if (!*name || !std::memchr(name,0,length-static_cast<size_t>(nameOffset))) return false;
            parsed.nodes.push_back(name);
        }
        for(size_t i=0;i<nodeCount*nodeCount;++i)
            if(p[nodeStart+i]>nodeCount) return false;
        parsed.transitions=TransitionTable(nodeCount ? p+nodeStart : NULL,nodeCount*nodeCount);
        for(size_t i=0;i<seqCount;++i)
        {
            const size_t at=seqStart+i*seqSize;
            Sequence seq; seq.flags=ReadI32(p,at+12);
            const int32_t width=ReadI32(p,at+68), height=ReadI32(p,at+72);
            seq.ikRuleCount=ReadI32(p,at+144);
            if (seq.ikRuleCount<0 || seq.ikRuleCount>256) return false;
            seq.entryNode=ReadI32(p,at+112); seq.exitNode=ReadI32(p,at+116); seq.nodeFlags=ReadI32(p,at+120);
            std::memcpy(&seq.exitPhase,p+at+128,sizeof(seq.exitPhase));
            if(seq.entryNode<0 || seq.exitNode<0 || static_cast<size_t>(seq.entryNode)>nodeCount || static_cast<size_t>(seq.exitNode)>nodeCount) return false;
            const char *activity=NULL;
            if (!StudioFormat::LocalSequenceString(p,size,header,static_cast<int>(i),true,activity)) return false;
            const int32_t blendCount=ReadI32(p,at+56), blendOffset=ReadI32(p,at+60);
            // STUDIO_OVERRIDE marks an empty forward declaration in SE2007.
            // Its actual animation may be supplied by another included model.
            const bool forwardDeclaration=(seq.flags & 0x0800) && width==0 && height==0 && blendCount==0;
            if (!StudioFormat::LocalSequenceString(p,size,header,static_cast<int>(i),false,seq.label) ||
                (!forwardDeclaration && (width<=0 || height<=0 || blendCount<=0 ||
                 static_cast<int64_t>(width)*height!=blendCount)) || blendOffset<0 ||
                static_cast<size_t>(blendOffset)>length-at) return false;
            const size_t blendStart=at+static_cast<size_t>(blendOffset);
            if (static_cast<size_t>(blendCount)>(length-blendStart)/2) return false;
            if (header.numlocalanim<0 || (blendCount && !animCount)) return false;
            seq.animations=AnimationIndices(p+blendStart,static_cast<size_t>(blendCount),animCount);
            const int32_t eventCount=ReadI32(p,at+24), eventOffset=ReadI32(p,at+28);
            if (eventCount<0 || eventOffset<0 || static_cast<size_t>(eventOffset)>length-at) return false;
            const size_t eventStart=at+static_cast<size_t>(eventOffset);
            if (static_cast<size_t>(eventCount)>(length-eventStart)/80) return false;
            seq.events.data=eventCount ? p+eventStart : NULL;
            seq.events.offset=eventStart; seq.events.rawCount=static_cast<size_t>(eventCount);
            for(int32_t j=0;j<eventCount;++j)
            {
                const size_t pos=eventStart+static_cast<size_t>(j)*80;
                float cycle; std::memcpy(&cycle,p+pos,4);
                // Retail APC contains NaN cycles; omit them without rejecting the model.
                if (!std::isfinite(cycle)) continue;
                EventData event;
                if (!ReadEvent(p,length,pos,event)) return false;
                ++seq.events.validCount;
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
            }
            seq.boneWeights=BoneWeights(boneCount ? p+weightStart : NULL,boneCount);
            seq.layers=LayerTable(layerCount ? p+layerStart : NULL,static_cast<size_t>(layerCount));
            for(int32_t j=0;j<layerCount;++j)
            {
                const Layer layer=seq.layers[static_cast<size_t>(j)];
                // Non-finite timing stays loadable but is never evaluated.
                if (layer.sequence<0 || static_cast<size_t>(layer.sequence)>=seqCount) return false;
            }
            // mstudioiklock_t is a 32-byte sequence-relative record in v44.
            const int32_t lockCount=ReadI32(p,at+164), lockOffset=ReadI32(p,at+168);
            if (lockCount<0 || lockCount>256 || lockOffset<0 || static_cast<size_t>(lockOffset)>length-at) return false;
            const size_t lockStart=at+static_cast<size_t>(lockOffset);
            if (static_cast<size_t>(lockCount)>(length-lockStart)/32) return false;
            seq.ikLocks=IKLockTable(lockCount ? p+lockStart : NULL,static_cast<size_t>(lockCount));
            for (int32_t j=0;j<lockCount;++j)
            {
                const IKLock lock=seq.ikLocks[static_cast<size_t>(j)];
                if (lock.chain<0 || !std::isfinite(lock.positionWeight) || !std::isfinite(lock.localRotationWeight) ||
                    lock.positionWeight<0 || lock.positionWeight>1 || lock.localRotationWeight<0 || lock.localRotationWeight>1) return false;
            }
            parsed.sequences.push_back(seq);
        }
        parsed.includes=IncludeTable(p,length,includeStart,includeCount);
        for(size_t i=0;i<includeCount;++i)
        {
            Include item;
            if (!parsed.includes.Read(i,item)) return false;
        }
        out=parsed; return true;
    }
    inline bool EqualName(const char *a, const char *b)
    {
        if (!a || !b) return false;
        while (*a && *b)
        {
            if (std::tolower(static_cast<unsigned char>(*a))!=std::tolower(static_cast<unsigned char>(*b))) return false;
            ++a; ++b;
        }
        return *a==*b;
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
    inline bool MapBones(const StudioFormat::BoneTable &master, const StudioFormat::BoneTable &local,
                         std::vector<int> &out)
    {
        if(master.empty() || local.empty()) return false;
        std::vector<int> result(local.size(),-1);
        for(size_t i=0;i<local.size();++i)
            for(size_t j=0;j<master.size();++j)
                if(EqualName(local[i].Name(),master[j].Name())) { result[i]=static_cast<int>(j); break; }
        out.swap(result); return true;
    }
}
#endif
