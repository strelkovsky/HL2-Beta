// Resolve release studio models through the model loader.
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
    // HasModel resolves evicted metadata through the loader. Never request a
    // v37 header as a fallback for a release studio model.
    return nativeInfo && nativeInfo->HasModel(model);
}
// The old studio.h layout must never be exposed for a native model.
template <typename ModelInfo, typename NativeInfo>
studiohdr_t *ResolveLegacyStudioModelHeader(const model_t *model, ModelInfo *modelInfo, NativeInfo *nativeInfo)
{
    studiohdr_t *legacyHeader=nullptr;
    if (ResolveStudioModelHeader(model,modelInfo,nativeInfo,legacyHeader)) return nullptr;
    return legacyHeader;
}
// Check availability without materializing a legacy header.
template <typename ModelInfo, typename NativeInfo>
bool StudioModelIsAvailable(const model_t *model, ModelInfo *modelInfo, NativeInfo *nativeInfo)
{
    studiohdr_t *legacyHeader=nullptr;
    return ResolveStudioModelHeader(model,modelInfo,nativeInfo,legacyHeader) || legacyHeader != nullptr;
}
#endif
