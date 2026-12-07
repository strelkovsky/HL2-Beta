// Shared lifetime for virtual-model mappings and the included model buffers.
#ifndef ENGINE_STUDIO_VIRTUAL_MODEL_DATA_H
#define ENGINE_STUDIO_VIRTUAL_MODEL_DATA_H

#include "mdl44_group_source.h"

struct StudioVirtualModelData
{
    std::shared_ptr<const StudioModelBuffer> root;
    Mdl44Virtual::Model model;
    std::vector<Mdl44GroupSource> sources;
};
#endif
