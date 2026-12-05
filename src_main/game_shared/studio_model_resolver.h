// Resolve a native model again after a legacy lookup, which may reload it.
#ifndef GAME_SHARED_STUDIO_MODEL_RESOLVER_H
#define GAME_SHARED_STUDIO_MODEL_RESOLVER_H

#include "model_types.h"

struct model_t;
struct studiohdr_t;

template <typename ModelInfo, typename NativeInfo>
bool ResolveStudioModelHeader(const model_t *model, ModelInfo *modelInfo,
    NativeInfo *nativeInfo, studiohdr_t *&legacyHeader)
{
    legacyHeader=nullptr;
    if (!model || !modelInfo || modelInfo->GetModelType(model)!=mod_studio) return false;
    if (nativeInfo && nativeInfo->HasModel(model)) return true;
    legacyHeader=static_cast<studiohdr_t *>(modelInfo->GetModelExtraData(model));
    if (nativeInfo && nativeInfo->HasModel(model))
    {
        legacyHeader=nullptr;
        return true;
    }
    return false;
}
// The old studio.h layout must never be exposed for a native model.
template <typename ModelInfo, typename NativeInfo>
studiohdr_t *ResolveLegacyStudioModelHeader(const model_t *model, ModelInfo *modelInfo, NativeInfo *nativeInfo)
{
    studiohdr_t *legacyHeader=nullptr;
    if (ResolveStudioModelHeader(model,modelInfo,nativeInfo,legacyHeader)) return nullptr;
    return legacyHeader;
}
// Check model availability without materializing a v37 header for native MDL 44.
template <typename ModelInfo, typename NativeInfo>
bool StudioModelIsAvailable(const model_t *model, ModelInfo *modelInfo, NativeInfo *nativeInfo)
{
    studiohdr_t *legacyHeader=nullptr;
    return ResolveStudioModelHeader(model,modelInfo,nativeInfo,legacyHeader) || legacyHeader != nullptr;
}
#endif
