// Validated IK chains from the retail MDL 44 studio header.
#ifndef ENGINE_MDL44_IK_H
#define ENGINE_MDL44_IK_H

#include "../public/studio.h"
#include <vector>
#include <cmath>
#include <cctype>

namespace Mdl44IK
{
    struct Link
    {
        int32_t bone;
        float kneeDirection[3];
    };

    struct Chain
    {
        const char *name;
        int32_t linkType;
        std::vector<Link> links;
    };

    // SE2007: chain offsets are relative to the header; the name and links
    // are relative to the chain record. Names borrow the source MDL buffer.
    inline bool Parse(const unsigned char *data, size_t size, std::vector<Chain> &out)
    {
        StudioFormat::Header header;
        if (!StudioFormat::ReadHeader(data, size, offsetof(StudioFormat::Header, ikchainindex) + sizeof(int32_t), header)) return false;
        if (header.numikchains < 0 || header.ikchainindex < 0 || header.numbones < 0) return false;
        const size_t length = static_cast<size_t>(header.length);
        const size_t start = static_cast<size_t>(header.ikchainindex);
        const size_t count = static_cast<size_t>(header.numikchains);
        const size_t chainSize = 16, linkSize = 28;
        if (start > length || count > (length - start) / chainSize) return false;

        std::vector<Chain> parsed;
        parsed.reserve(count);
        for (size_t i = 0; i < count; ++i)
        {
            const size_t base = start + i * chainSize;
            const int32_t nameOffset = StudioFormat::ReadI32(data, base);
            const int32_t linkType = StudioFormat::ReadI32(data, base + 4);
            const int32_t linkCount = StudioFormat::ReadI32(data, base + 8);
            const int32_t linkOffset = StudioFormat::ReadI32(data, base + 12);
            const int64_t namePos = static_cast<int64_t>(base) + nameOffset;
            const int64_t linkPos = static_cast<int64_t>(base) + linkOffset;
            if (nameOffset <= 0 || namePos < 0 || static_cast<uint64_t>(namePos) >= length ||
                linkCount < 0 || linkOffset < 0 || linkPos < 0 || static_cast<uint64_t>(linkPos) > length ||
                static_cast<size_t>(linkCount) > (length - static_cast<size_t>(linkPos)) / linkSize) return false;
            const char *name = reinterpret_cast<const char *>(data + static_cast<size_t>(namePos));
            const char *end = static_cast<const char *>(std::memchr(name, 0, length - static_cast<size_t>(namePos)));
            if (!end || end == name) return false;
            Chain chain;
            chain.name=name;
            chain.linkType = linkType;
            chain.links.reserve(static_cast<size_t>(linkCount));
            for (int32_t j = 0; j < linkCount; ++j)
            {
                const size_t at = static_cast<size_t>(linkPos) + static_cast<size_t>(j) * linkSize;
                Link link;
                link.bone = StudioFormat::ReadI32(data, at);
                std::memcpy(link.kneeDirection, data + at + sizeof(int32_t), sizeof(link.kneeDirection));
                if (link.bone < 0 || link.bone >= header.numbones) return false;
                for (int k = 0; k < 3; ++k) if (!std::isfinite(link.kneeDirection[k])) return false;
                chain.links.push_back(link);
            }
            parsed.push_back(chain);
        }
        out.swap(parsed);
        return true;
    }

    inline bool SameName(const char *a, const char *b)
    {
        if (!a || !b) return false;
        while (*a && *b)
        {
            if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
            ++a; ++b;
        }
        return *a==*b;
    }

    // SE2007 passes animation-local chain indices through unchanged (with a
    // FIXME). Match names and remapped bones to avoid binding another limb if
    // a group's chain order differs. Missing or ambiguous chains stay -1.
    inline void MapChains(const std::vector<Chain> &master, const std::vector<Chain> &local,
                          const std::vector<int> &masterBone, std::vector<int> &out)
    {
        std::vector<int> mapped(local.size(),-1);
        for (size_t i=0;i<local.size();++i)
        {
            int match=-1;
            for (size_t j=0;j<master.size();++j)
            {
                if (!SameName(local[i].name,master[j].name)) continue;
                if (match!=-1) { match=-2; break; }
                match=static_cast<int>(j);
            }
            if (match<0) continue;
            const Chain &a=local[i], &b=master[match];
            if (a.linkType!=b.linkType || a.links.size()!=b.links.size()) continue;
            bool compatible=true;
            for (size_t j=0;j<a.links.size();++j)
            {
                const int bone=a.links[j].bone;
                if (bone<0 || static_cast<size_t>(bone)>=masterBone.size() ||
                    masterBone[bone]<0 || masterBone[bone]!=b.links[j].bone) { compatible=false; break; }
            }
            if (compatible) mapped[i]=match;
        }
        out.swap(mapped);
    }
}
#endif
