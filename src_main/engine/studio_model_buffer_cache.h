// Weakly indexed, content-checked ownership for included studio model buffers.
#ifndef ENGINE_STUDIO_MODEL_BUFFER_CACHE_H
#define ENGINE_STUDIO_MODEL_BUFFER_CACHE_H

#include "studio_model_buffer.h"
#include <cctype>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

class StudioModelBufferCache
{
public:
    std::shared_ptr<const StudioModelBuffer> Acquire(const std::string &name,
        const unsigned char *bytes, size_t size)
    {
        Studio44::studiohdr_t header;
        if (name.empty() || !Studio44::ReadHeader(bytes,size,sizeof(header),header) ||
            static_cast<size_t>(header.length)!=size)
            return std::shared_ptr<const StudioModelBuffer>();
        std::string key=name;
        for (size_t i=0;i<key.size();++i)
            key[i]=static_cast<char>(std::tolower(static_cast<unsigned char>(key[i])));
        EntryMap::iterator found=m_entries.find(key);
        if (found!=m_entries.end())
        {
            const std::shared_ptr<const StudioModelBuffer> previous=found->second.lock();
            if (previous && previous->Size()==size && !std::memcmp(previous->Data(),bytes,size))
                return previous;
        }
        std::shared_ptr<StudioModelBuffer> buffer(new StudioModelBuffer);
        if (!buffer->Assign(bytes,size)) return std::shared_ptr<const StudioModelBuffer>();
        m_entries[key]=buffer;
        return buffer;
    }

    void Prune()
    {
        for (EntryMap::iterator it=m_entries.begin();it!=m_entries.end();)
            if (it->second.expired()) it=m_entries.erase(it); else ++it;
    }

private:
    typedef std::unordered_map<std::string,std::weak_ptr<const StudioModelBuffer> > EntryMap;
    EntryMap m_entries;
};
#endif
