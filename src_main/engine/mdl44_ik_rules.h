// IK rule metadata in retail MDL 44 animation descriptors.
#ifndef ENGINE_MDL44_IK_RULES_H
#define ENGINE_MDL44_IK_RULES_H
#include "mdl44_animation.h"

namespace Mdl44IK
{
    struct Rule
    {
        int32_t index, type, chain, bone, slot;
        float height, radius, floor, position[3], rotation[4];
        int32_t compressedErrorOffset, firstFrame, errorOffset;
        float start, peak, tail, end, contact, drop, top;
        std::string attachment;
    };

    // Error samples are intentionally left as offsets until their decoder is
    // implemented. No pointers to borrowed MDL/ANI storage escape this call.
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
}
#endif
