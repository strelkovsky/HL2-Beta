// Bounded local-to-root mappings for virtual studio model groups.
#ifndef GAME_SHARED_STUDIO_BONE_MAPPING_H
#define GAME_SHARED_STUDIO_BONE_MAPPING_H
#include <cstddef>
#include <vector>

namespace StudioBoneMapping
{
    inline int Remap(const std::vector<int> &mapping,int local)
    {
        return local>=0 && static_cast<size_t>(local)<mapping.size() ? mapping[local] : -1;
    }
}
#endif
