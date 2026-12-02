#ifndef STUDIO_MESH_MATERIALS_H
#define STUDIO_MESH_MATERIALS_H
#include <cstddef>

namespace StudioMeshMaterials
{
    // Skin zero must be usable; unavailable alternatives remain null so that
    // callers retain the existing fallback and error behavior.
    template<typename Material, typename Resolve>
    bool ResolveVariants(const char *const *names, unsigned int count, Material **out, const Resolve &resolve)
    {
        if (!names || !count || !out) return false;
        for (unsigned int i=0;i<count;++i)
        {
            out[i]=names[i] ? resolve(names[i]) : NULL;
        }
        return out[0]!=NULL;
    }
}
#endif
