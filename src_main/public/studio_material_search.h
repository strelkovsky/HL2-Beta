// Search model material paths in the order stored in the studio header.
#ifndef STUDIO_MATERIAL_SEARCH_H
#define STUDIO_MATERIAL_SEARCH_H
#include "studio_material_view.h"
#include <string>

namespace StudioMaterialSearch
{
    // Collect unique resolved materials while preserving header order.
    template<typename Material, typename Resolve>
    int Collect(const StudioMaterialView &view, int capacity, Material **out, const Resolve &resolve)
    {
        if (capacity <= 0 || !out) return 0;
        int found = 0;
        for (size_t i = 0; i < view.MaterialCount(); ++i)
        {
            const char *name = view.MaterialName(i);
            Material *material = name ? resolve(name) : nullptr;
            if (!material) continue;
            int j = 0;
            for (; j < found; ++j) if (out[j] == material) break;
            if (j != found) continue;
            out[found++] = material;
            if (found == capacity) break;
        }
        return found;
    }

    // Return true when the visitor accepts a candidate. The bare material
    // name is tried only when no search paths are present and it is requested.
    template<typename Visitor>
    bool Visit(const StudioMaterialView &view, const char *name, bool bareWhenNoPaths, const Visitor &visitor)
    {
        if (!name || !*name) return false;
        for (size_t i=0;i<view.PathCount();++i)
        {
            const char *path=view.Path(i);
            if (!path) continue;
            const std::string candidate=std::string(path)+name;
            if (visitor(candidate.c_str())) return true;
        }
        return bareWhenNoPaths && !view.PathCount() && visitor(name);
    }
}
#endif
