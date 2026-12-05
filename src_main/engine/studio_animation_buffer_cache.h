// Shared, content-checked ownership for external animation block files.
#ifndef ENGINE_STUDIO_ANIMATION_BUFFER_CACHE_H
#define ENGINE_STUDIO_ANIMATION_BUFFER_CACHE_H

#include "studio_cache_path.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class StudioAnimationBufferCache
{
public:
    typedef std::vector<unsigned char> Buffer;
    std::shared_ptr<const Buffer> Acquire(const std::string &name, Buffer &&bytes)
    {
        if (name.empty() || bytes.empty()) return std::shared_ptr<const Buffer>();
        const std::string key=StudioCachePathKey(name);
        EntryMap::iterator found=m_entries.find(key);
        if (found!=m_entries.end())
        {
            const std::shared_ptr<const Buffer> previous=found->second.lock();
            if (previous && *previous==bytes) return previous;
        }
        std::shared_ptr<Buffer> buffer(new Buffer(std::move(bytes)));
        m_entries[key]=buffer;
        return buffer;
    }
    void Prune()
    {
        for (EntryMap::iterator it=m_entries.begin();it!=m_entries.end();)
            if (it->second.expired()) it=m_entries.erase(it); else ++it;
    }
private:
    typedef std::unordered_map<std::string,std::weak_ptr<const Buffer> > EntryMap;
    EntryMap m_entries;
};
#endif
