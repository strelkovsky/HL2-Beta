// Resolve the native model after a legacy lookup, which may reload the model cache.
#ifndef CLIENT_STUDIO_HEADER_H
#define CLIENT_STUDIO_HEADER_H

#include "engine/ivmodelinfo.h"
#include "imdl44modelinfo.h"

inline bool ResolveClientStudioHeader( const model_t *model, IVModelInfo *modelInfo,
    IMdl44ModelInfo *nativeInfo, studiohdr_t *&legacyHeader )
{
    legacyHeader = NULL;
    if ( !model || !modelInfo )
        return false;

    if ( nativeInfo && nativeInfo->HasModel( model ) )
        return true;

    legacyHeader = modelInfo->GetStudiomodel( model );
    if ( nativeInfo && nativeInfo->HasModel( model ) )
    {
        legacyHeader = NULL;
        return true;
    }
    return false;
}

#endif
