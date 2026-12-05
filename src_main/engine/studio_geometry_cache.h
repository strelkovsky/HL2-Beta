// Loader-owned geometry indexed by model identity and header generation.
#ifndef ENGINE_STUDIO_GEOMETRY_CACHE_H
#define ENGINE_STUDIO_GEOMETRY_CACHE_H
#include <memory>
#include <unordered_map>

template <typename Key, typename Source, typename Geometry>
class StudioGeometryCache
{
public:
    typedef std::shared_ptr<const Source> SourcePtr;
    typedef std::shared_ptr<const Geometry> GeometryPtr;

    GeometryPtr Get(Key key, const SourcePtr &expected) const
    {
        typename EntryMap::const_iterator it=m_entries.find(key);
        return expected && it!=m_entries.end() && it->second.source.lock()==expected ? it->second.geometry : GeometryPtr();
    }
    bool Store(Key key, const SourcePtr &expected, const SourcePtr &current, const GeometryPtr &geometry)
    {
        if (!key || !expected || expected!=current || !geometry) return false;
        Entry entry; entry.source=expected; entry.geometry=geometry; m_entries[key]=entry; return true;
    }
    void Invalidate(Key key) { m_entries.erase(key); }
    void Clear() { m_entries.clear(); }
private:
    struct Entry { std::weak_ptr<const Source> source; GeometryPtr geometry; };
    typedef std::unordered_map<Key,Entry> EntryMap;
    EntryMap m_entries;
};
#endif
