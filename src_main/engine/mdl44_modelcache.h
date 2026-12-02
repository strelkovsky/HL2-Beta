#ifndef ENGINE_MDL44_MODELCACHE_H
#define ENGINE_MDL44_MODELCACHE_H
#include "studio44.h"
#include <cstddef>
#include <memory>
class StudioModelBuffer;
struct model_t;
struct StudioModelData;
// The optional v44 metadata is attached to the lifetime of the engine model.
// Copies the root MDL bytes: the loader buffer may be released after this call.
void Mdl44ModelCacheAttach(model_t *model, const char *name, const unsigned char *bytes, size_t size);
void Mdl44ModelCacheDetach(model_t *model);
bool Mdl44ModelCacheHas(const model_t *model);
bool Mdl44ModelCacheGetData(const model_t *model, StudioModelData &out);
// Keeps the native buffer alive even if its model-cache entry is detached.
std::shared_ptr<const StudioModelBuffer> Mdl44ModelCacheGetBuffer(const model_t *model);
#endif
