#ifndef ENGINE_MDL44_MODELCACHE_H
#define ENGINE_MDL44_MODELCACHE_H
#include "studio44.h"
#include <cstddef>
#include <memory>
class StudioModelBuffer;
struct model_t;
namespace Mdl44 { class StudioModel; }
// The optional v44 metadata is attached to the lifetime of the engine model.
// Copies the root MDL bytes: the loader buffer may be released after this call.
void Mdl44ModelCacheAttach(model_t *model, const char *name, const unsigned char *bytes, size_t size);
void Mdl44ModelCacheDetach(model_t *model);
bool Mdl44ModelCacheHas(const model_t *model);
// Keeps the native buffer alive even if its model-cache entry is detached.
std::shared_ptr<const StudioModelBuffer> Mdl44ModelCacheGetBuffer(const model_t *model);
// Access cached geometry only for the current model-buffer generation.
const char *Mdl44ModelCacheGetName(const model_t *model);
std::shared_ptr<const Mdl44::StudioModel> Mdl44ModelCacheGetGeometry(const model_t *model, const std::shared_ptr<const StudioModelBuffer> &expected);
bool Mdl44ModelCacheSetGeometry(const model_t *model, const std::shared_ptr<const StudioModelBuffer> &expected,
                                const std::shared_ptr<const Mdl44::StudioModel> &geometry);
#endif
