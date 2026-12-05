#include "../studio_model_resolver.h"
#include <cassert>

struct model_t {};
struct studiohdr_t {};
struct NativeInfo
{
    bool loaded;
    bool HasModel(const model_t *) { return loaded; }
};
struct ModelInfo
{
    NativeInfo *native;
    studiohdr_t header;
    bool loadNative;
    int calls;
    int type;
    int GetModelType(const model_t *) { return type; }
    void *GetModelExtraData(const model_t *)
    {
        ++calls;
        if (loadNative) native->loaded=true;
        return &header;
    }
};

int main()
{
    model_t model;
    NativeInfo native={true};
    ModelInfo info={&native,studiohdr_t(),false,0,mod_studio};
    studiohdr_t *legacy=nullptr;
    assert(ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==0);
    native.loaded=false;
    assert(!ResolveStudioModelHeader(&model,&info,&native,legacy) && legacy==&info.header && info.calls==1);
    info.loadNative=true;
    assert(ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==2);
    legacy=&info.header;
    assert(!ResolveStudioModelHeader(static_cast<const model_t *>(nullptr),&info,&native,legacy) && !legacy);
    info.type=mod_brush;
    assert(!ResolveStudioModelHeader(&model,&info,&native,legacy) && !legacy && info.calls==2);
    info.type=mod_studio;
    native.loaded=false;
    assert(!ResolveStudioModelHeader(&model,&info,static_cast<NativeInfo *>(nullptr),legacy) && legacy==&info.header);
    info.calls=0; native.loaded=true;
    assert(StudioModelIsAvailable(&model,&info,&native) && info.calls==0);
    native.loaded=false; info.loadNative=false;
    assert(StudioModelIsAvailable(&model,&info,&native) && info.calls==1);
    info.loadNative=true;
    assert(StudioModelIsAvailable(&model,&info,&native) && info.calls==2);
    info.calls=0; native.loaded=true; info.loadNative=false;
    assert(!ResolveLegacyStudioModelHeader(&model,&info,&native) && info.calls==0);
    native.loaded=false;
    assert(ResolveLegacyStudioModelHeader(&model,&info,&native)==&info.header && info.calls==1);
    info.loadNative=true;
    assert(!ResolveLegacyStudioModelHeader(&model,&info,&native) && info.calls==2);
    assert(!ResolveLegacyStudioModelHeader(static_cast<const model_t *>(nullptr),&info,&native));
    assert(!StudioModelIsAvailable(static_cast<const model_t *>(nullptr),&info,&native));
    info.type=mod_brush;
    assert(!StudioModelIsAvailable(&model,&info,&native));
}
