// GPU collections keyed by model and CPU-geometry generation.
#ifndef ENGINE_STUDIO_GPU_CACHE_H
#define ENGINE_STUDIO_GPU_CACHE_H
#include <memory>
#include <unordered_map>

template <typename Key, typename Source, typename Gpu>
class StudioGpuCache
{
public:
    typedef std::shared_ptr<const Source> SourcePtr;
    typedef std::shared_ptr<Gpu> GpuPtr;
    GpuPtr Get(Key key, const SourcePtr &expected, bool animated) const
    {
        typename EntryMap::const_iterator it=m_entries.find(key);
        if (!expected || it==m_entries.end() || it->second.source.lock()!=expected) return GpuPtr();
        return animated ? it->second.animated : it->second.rigid.lock();
    }
    bool Store(Key key, const SourcePtr &expected, const SourcePtr &current, const GpuPtr &gpu, bool animated)
    {
        if (!key || !expected || expected!=current || !gpu) return false;
        Entry &entry=m_entries[key];
        if (entry.source.lock()!=expected) entry=Entry();
        entry.source=expected;
        if (animated) entry.animated=gpu; else entry.rigid=gpu;
        return true;
    }
    void Invalidate(Key key) { m_entries.erase(key); }
    void Clear() { m_entries.clear(); }
private:
    struct Entry { std::weak_ptr<const Source> source; std::weak_ptr<Gpu> rigid; GpuPtr animated; };
    typedef std::unordered_map<Key,Entry> EntryMap;
    EntryMap m_entries;
};
#endif
