#ifndef ENGINE_MDL44_MODELCACHE_H
#define ENGINE_MDL44_MODELCACHE_H
#include "studio44.h"
#include <cstddef>
#include <memory>
#include <unordered_map>
class StudioModelBuffer;
struct model_t;
struct Mdl44CachedModel;
class IModelLoader;

// The loader owns these entries. Their implementation remains private to
// the model metadata code while existing model queries are migrated.
class StudioMetadataCache
{
public:
    typedef std::unordered_map<const model_t *, std::unique_ptr<Mdl44CachedModel> > Entries;
    StudioMetadataCache();
    ~StudioMetadataCache();
    Mdl44CachedModel *Find(const model_t *model) const;
    std::shared_ptr<const StudioModelBuffer> GetBuffer(const model_t *model) const;
    const char *GetName(const model_t *model) const;
    const Entries &All() const { return m_entries; }
private:
    friend class CModelLoader;
    bool Create(model_t *model, const char *name, const unsigned char *bytes, size_t size, IModelLoader &loader);
    void Erase(const model_t *model);
    void Clear();
    StudioMetadataCache(const StudioMetadataCache &);
    StudioMetadataCache &operator=(const StudioMetadataCache &);
    Entries m_entries;
};

#endif
