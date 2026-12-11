// Helpers for the temporary v44 metadata interface, shared by client and server.
#ifndef MDL44_BODYGROUPS_H
#define MDL44_BODYGROUPS_H
#include "imdl44modelinfo.h"
#include <climits>
namespace Mdl44BodyGroups
{
    inline int Count(const IMdl44ModelInfo *info, const model_t *model)
    { return info->BodyGroupCount(model); }
    inline int ModelCount(const IMdl44ModelInfo *info, const model_t *model, int group)
    { const char *name; int count, base; return info->BodyGroup(model,group,name,count,base) ? count : 0; }
    inline const char *Name(const IMdl44ModelInfo *info, const model_t *model, int group)
    { const char *name; int count, base; return info->BodyGroup(model,group,name,count,base) ? name : ""; }
    inline int Find(const IMdl44ModelInfo *info, const model_t *model, const char *name)
    {
        if (!name) return -1;
        const int count=Count(info,model);
        for (int i=0;i<count;++i)
        {
            const char *candidate; int models,base;
            if (info->BodyGroup(model,i,candidate,models,base) && !Q_stricmp(name,candidate)) return i;
        }
        return -1;
    }
    inline int Get(const IMdl44ModelInfo *info, const model_t *model, int body, int group)
    {
        const char *name; int count,base;
        if (body<0 || !info->BodyGroup(model,group,name,count,base)) return 0;
        return StudioFormat::BodyGroupValue(body,count,base);
    }
    inline int Set(const IMdl44ModelInfo *info, const model_t *model, int body, int group, int value)
    {
        const char *name; int count,base;
        if (body<0 || value<0 || !info->BodyGroup(model,group,name,count,base) || value>=count) return body;
        return StudioFormat::SetBodyGroupValue(body,count,base,value);
    }
}
#endif
