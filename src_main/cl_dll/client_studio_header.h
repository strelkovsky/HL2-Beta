// Resolve the native model after a legacy lookup, which may reload the model cache.
#ifndef CLIENT_STUDIO_HEADER_H
#define CLIENT_STUDIO_HEADER_H

#include "engine/ivmodelinfo.h"
#include "imdl44modelinfo.h"
#include "../game_shared/studio_model_resolver.h"

inline bool ResolveClientStudioHeader( const model_t *model, IVModelInfo *modelInfo,
    IMdl44ModelInfo *nativeInfo, studiohdr_t *&legacyHeader )
{
    return ResolveStudioModelHeader( model, modelInfo, nativeInfo, legacyHeader );
}

#endif
