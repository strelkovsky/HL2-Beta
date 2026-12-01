#ifndef ENGINE_MDL44_MODELCACHE_H
#define ENGINE_MDL44_MODELCACHE_H
#include "studio44.h"
#include <cstddef>
struct model_t;
// The optional v44 metadata is attached to the lifetime of the engine model.
// Copies the root MDL bytes: the loader buffer may be released after this call.
void Mdl44ModelCacheAttach(model_t *model, const char *name, const unsigned char *bytes, size_t size);
void Mdl44ModelCacheDetach(model_t *model);
bool Mdl44ModelCacheHas(const model_t *model);
const char *Mdl44ModelCacheKeyValueText(const model_t *model);
bool Mdl44ModelCacheHeader(const model_t *model, Studio44::studiohdr_t &out);
bool Mdl44ModelCacheBodyVariations(const model_t *model, int &out);
#endif
