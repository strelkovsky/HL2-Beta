// IK rule metadata in retail MDL 44 animation descriptors.
#ifndef ENGINE_MDL44_IK_RULES_H
#define ENGINE_MDL44_IK_RULES_H
#include "mdl44_animation.h"
#include "mdl44_pose.h"
#include <climits>

namespace Mdl44IK
{
    enum RuleType { Self=1, World=2, Ground=3, Release=4, Attachment=5, Unlatch=6 };
    struct Rule
    {
        int32_t index, type, chain, bone, slot;
        float height, radius, floor, position[3], rotation[4];
        int32_t compressedErrorOffset, firstFrame, errorOffset;
        float start, peak, tail, end, contact, drop, top;
        std::string attachment;
        size_t sourceOffset, sourceBegin, sourceEnd;
        bool external;
    };

    // Store bounded offsets, not pointers into borrowed MDL/ANI storage.
    inline bool ParseRules(const unsigned char *mdl, size_t mdlSize,
                           const unsigned char *ani, size_t aniSize,
                           const Mdl44Animation::Animations &animations,
                           const Mdl44Animation::Descriptor &clip, std::vector<Rule> &out)
    {
        using namespace Mdl44Animation;
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(mdl,mdlSize,80,header) || clip.ikRuleCount < 0 ||
            clip.ikRuleOffset < 0 || clip.blockIkRuleOffset < 0) return false;
        const size_t mdlLength = static_cast<size_t>(header.length);
        if (!Span(clip.offset,100,mdlLength)) return false;
        std::vector<Rule> parsed;
        if (!clip.ikRuleCount) { out.swap(parsed); return true; }
        const unsigned char *data = mdl;
        size_t begin = 0, end = mdlLength, offset = 0;
        if (clip.ikRuleOffset > 0)
        {
            if (static_cast<size_t>(clip.ikRuleOffset) > end - clip.offset) return false;
            offset = clip.offset + static_cast<size_t>(clip.ikRuleOffset);
        }
        else if (clip.blockIkRuleOffset > 0 && clip.block == 0)
        {
            if (static_cast<size_t>(clip.blockIkRuleOffset) > end - clip.offset) return false;
            offset = clip.offset + static_cast<size_t>(clip.blockIkRuleOffset);
        }
        else if (clip.blockIkRuleOffset > 0 && clip.block > 0)
        {
            if (!ani || aniSize < 8 || std::memcmp(ani,"IDAG",4) || Mdl44Skeleton::ReadU32(ani,4) != 44 ||
                static_cast<size_t>(clip.block) >= animations.blocks.size()) return false;
            const Block &block = animations.blocks[clip.block];
            if (block.begin > block.end || block.end > aniSize ||
                static_cast<size_t>(clip.blockIkRuleOffset) > block.end - block.begin) return false;
            data = ani; begin = block.begin; end = block.end;
            offset = begin + static_cast<size_t>(clip.blockIkRuleOffset);
        }
        else return false;

        const size_t ruleSize = 152, count = static_cast<size_t>(clip.ikRuleCount);
        if (offset > end || count > (end - offset) / ruleSize) return false;
        parsed.reserve(count);
        for (size_t i = 0; i < count; ++i)
        {
            const size_t at = offset + i * ruleSize;
            Rule rule = {};
            rule.sourceOffset=at; rule.sourceBegin=begin; rule.sourceEnd=end; rule.external=(data==ani);
            rule.index = Mdl44Skeleton::ReadI32(data,at); rule.type = Mdl44Skeleton::ReadI32(data,at+4);
            rule.chain = Mdl44Skeleton::ReadI32(data,at+8); rule.bone = Mdl44Skeleton::ReadI32(data,at+12);
            rule.slot = Mdl44Skeleton::ReadI32(data,at+16);
            float values[10]; std::memcpy(values,data+at+20,sizeof(values));
            for (int j=0;j<10;++j) if (!std::isfinite(values[j])) return false;
            rule.height=values[0]; rule.radius=values[1]; rule.floor=values[2];
            std::memcpy(rule.position,values+3,sizeof(rule.position));
            std::memcpy(rule.rotation,values+6,sizeof(rule.rotation));
            rule.compressedErrorOffset=Mdl44Skeleton::ReadI32(data,at+60);
            rule.firstFrame=Mdl44Skeleton::ReadI32(data,at+68); rule.errorOffset=Mdl44Skeleton::ReadI32(data,at+72);
            float timing[8]; std::memcpy(timing,data+at+76,sizeof(timing));
            for (int j=0;j<8;++j) if (!std::isfinite(timing[j])) return false;
            rule.start=timing[0]; rule.peak=timing[1]; rule.tail=timing[2]; rule.end=timing[3];
            rule.contact=timing[5]; rule.drop=timing[6]; rule.top=timing[7];
            const int32_t nameOffset=Mdl44Skeleton::ReadI32(data,at+120);
            if (nameOffset)
            {
                const int64_t namePos=static_cast<int64_t>(at)+nameOffset;
                if (namePos < static_cast<int64_t>(begin) || static_cast<uint64_t>(namePos) >= end) return false;
                const char *name=reinterpret_cast<const char *>(data+static_cast<size_t>(namePos));
                const char *nul=static_cast<const char *>(std::memchr(name,0,end-static_cast<size_t>(namePos)));
                if (!nul) return false;
                rule.attachment.assign(name,nul);
            }
            parsed.push_back(rule);
        }
        out.swap(parsed);
        return true;
    }

    struct ErrorPose { float position[3], rotation[4]; };

    // SE2007 Studio_IKRuleWeight: retain its wrap and spline behaviour.
    inline bool RuleFrame(const Rule &rule, int frames, float cycle, int &frame, float &fraction, float &weight)
    {
        if (frames<=0 || !std::isfinite(cycle) || !std::isfinite(rule.start) || !std::isfinite(rule.peak) ||
            !std::isfinite(rule.tail) || !std::isfinite(rule.end) || rule.start>rule.peak ||
            rule.peak>rule.tail || rule.tail>rule.end) return false;
        if (rule.end>1.0f && cycle<rule.start) cycle+=1.0f;
        float sampleCycle=cycle, value=0.0f;
        if (cycle<rule.start) sampleCycle=rule.start;
        else if (cycle<rule.peak) value=(cycle-rule.start)/(rule.peak-rule.start);
        else if (cycle<rule.tail) value=1.0f;
        else if (cycle<rule.end) value=1.0f-(cycle-rule.tail)/(rule.end-rule.tail);
        else sampleCycle=rule.end;
        const double f=static_cast<double>(frames-1)*(sampleCycle-rule.start)+rule.firstFrame;
        if (!std::isfinite(f) || f<0 || f>INT_MAX-1) return false;
        frame=static_cast<int>(f); fraction=static_cast<float>(f-frame);
        weight=value*value*(3.0f-2.0f*value);
        return true;
    }

    inline bool SampleError(const unsigned char *mdl, size_t mdlSize, const unsigned char *ani, size_t aniSize,
                            const Rule &rule, int frame, float fraction, ErrorPose &out)
    {
        if (frame<rule.firstFrame || !std::isfinite(fraction) || fraction<0 || fraction>=1) return false;
        const unsigned char *data=rule.external ? ani : mdl;
        const size_t size=rule.external ? aniSize : mdlSize;
        if (!data || rule.sourceBegin>rule.sourceEnd || rule.sourceEnd>size ||
            rule.sourceOffset<rule.sourceBegin || !Mdl44Animation::Span(rule.sourceOffset,152,rule.sourceEnd)) return false;
        ErrorPose result={};
        const uint64_t frameDelta=static_cast<uint64_t>(static_cast<int64_t>(frame)-rule.firstFrame);
        if (frameDelta>UINT_MAX) return false;
        const size_t relativeFrame=static_cast<size_t>(frameDelta);
        if (rule.errorOffset>0)
        {
            const size_t offset=static_cast<size_t>(rule.errorOffset);
            if (offset>rule.sourceEnd-rule.sourceOffset) return false;
            const size_t start=rule.sourceOffset+offset, samples=fraction>=0.001f ? 2 : 1;
            if (relativeFrame>(rule.sourceEnd-start)/28 || samples>(rule.sourceEnd-start)/28-relativeFrame) return false;
            float first[7],second[7];
            std::memcpy(first,data+start+relativeFrame*28,sizeof(first));
            if (samples==2) std::memcpy(second,data+start+(relativeFrame+1)*28,sizeof(second));
            for(int i=0;i<7;++i) if(!std::isfinite(first[i]) || (samples==2 && !std::isfinite(second[i]))) return false;
            for(int i=0;i<3;++i) result.position[i]=samples==2 ? first[i]*(1-fraction)+second[i]*fraction : first[i];
            if (samples==2) { if(!Mdl44Pose::BlendQuaternion(first+3,second+3,fraction,result.rotation)) return false; }
            else std::memcpy(result.rotation,first+3,sizeof(result.rotation));
        }
        else if (rule.compressedErrorOffset>0)
        {
            const size_t offset=static_cast<size_t>(rule.compressedErrorOffset);
            if (offset>rule.sourceEnd-rule.sourceOffset) return false;
            const size_t start=rule.sourceOffset+offset;
            if (!Mdl44Animation::Span(start,36,rule.sourceEnd)) return false;
            float scale[6], first[6]={}, second[6]={};
            std::memcpy(scale,data+start,sizeof(scale));
            for(int i=0;i<6;++i)
            {
                if (!std::isfinite(scale[i])) return false;
                const int16_t stream=Mdl44Animation::ReadI16(data,start+24+i*2);
                if (stream<=0) continue; // SE2007 pAnimvalue returns null for nonpositive offsets.
                if (stream<36 || static_cast<size_t>(stream)>rule.sourceEnd-start) return false;
                int16_t a=0,b=0;
                const size_t streamStart=start+stream;
                // SE2007 treats a single-value stream as constant when blending.
                const bool constant=fraction>0.0001f && Mdl44Animation::Span(streamStart,4,rule.sourceEnd) &&
                    data[streamStart]==1 && data[streamStart+1]==1;
                if (constant) a=Mdl44Animation::ReadI16(data,streamStart+2);
                else if (relativeFrame>UINT_MAX || !Mdl44Animation::SampleStream(data,rule.sourceEnd,streamStart,static_cast<unsigned int>(relativeFrame),a)) return false;
                first[i]=a*scale[i];
                if (fraction>0.0001f)
                {
                    if (constant) b=a;
                    else if (relativeFrame>=UINT_MAX || !Mdl44Animation::SampleStream(data,rule.sourceEnd,streamStart,static_cast<unsigned int>(relativeFrame+1),b)) return false;
                    second[i]=b*scale[i];
                }
                else second[i]=first[i];
                if (!std::isfinite(first[i]) || !std::isfinite(second[i])) return false;
            }
            for(int i=0;i<3;++i) result.position[i]=first[i]*(1-fraction)+second[i]*fraction;
            float q1[4],q2[4]; Mdl44Animation::EulerQuaternion(first+3,q1); Mdl44Animation::EulerQuaternion(second+3,q2);
            if (!Mdl44Pose::BlendQuaternion(q1,q2,fraction,result.rotation)) return false;
        }
        else return false;
        out=result; return true;
    }
}
#endif
