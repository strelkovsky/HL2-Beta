#include "../studio_model_resolver.h"
#include <cassert>

struct model_t {};
struct studiohdr_t {};
struct NativeInfo
{
    bool loaded, canReload; int calls;
    bool HasModel(const model_t *) { ++calls; if (canReload) loaded=true; return loaded; }
};
struct ModelInfo
{
    int calls, type;
    int GetModelType(const model_t *) { return type; }
    void *GetModelExtraData(const model_t *) { ++calls; return reinterpret_cast<void *>(1); }
};

int main()
{
    model_t model; studiohdr_t old, *legacy=&old;
    NativeInfo native={true,false,0}; ModelInfo info={0,mod_studio};
    assert(ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==0);
    native.loaded=false; legacy=&old;
    assert(!ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==0);
    native.canReload=true;
    assert(ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==0);
    native.loaded=false; native.canReload=false;
    assert(!StudioModelIsAvailable(&model,&info,&native) && info.calls==0);
    native.canReload=true;
    assert(StudioModelIsAvailable(&model,&info,&native) && info.calls==0);
    assert(!ResolveLegacyStudioModelHeader(&model,&info,&native) && info.calls==0);
    native.loaded=false; native.canReload=false;
    assert(!ResolveLegacyStudioModelHeader(&model,&info,&native) && info.calls==0);
    legacy=&old;
    assert(!ResolveStudioModelHeader(&model,&info,static_cast<NativeInfo *>(nullptr),legacy) && !legacy);
    assert(!ResolveStudioModelHeader(static_cast<const model_t *>(nullptr),&info,&native,legacy) && !legacy);
    info.type=mod_brush; native.loaded=true;
    const int calls=native.calls;
    assert(!StudioModelIsAvailable(&model,&info,&native) && native.calls==calls && info.calls==0);
}
