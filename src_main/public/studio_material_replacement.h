#ifndef STUDIO_MATERIAL_REPLACEMENT_H
#define STUDIO_MATERIAL_REPLACEMENT_H
#include "studio_material_view.h"

namespace StudioMaterialReplacement
{
    // SE2007: the first replacement for a material wins; otherwise the
    // original studio texture name is used.
    template<typename Read>
    bool Select(const StudioMaterialView &view, unsigned int material, unsigned int count,
                const Read &read, const char *&name)
    {
        for (unsigned int i=0;i<count;++i)
        {
            unsigned int index; const char *replacement;
            if (!read(i,index,replacement)) return false;
            if (index==material) { name=replacement; return true; }
        }
        name=view.MaterialName(material); return true;
    }
}
#endif
