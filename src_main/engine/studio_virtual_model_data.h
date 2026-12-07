// Shared lifetime for virtual-model mappings and the included model buffers.
#ifndef ENGINE_STUDIO_VIRTUAL_MODEL_DATA_H
#define ENGINE_STUDIO_VIRTUAL_MODEL_DATA_H

#include "mdl44_group_source.h"

struct StudioVirtualModelData
{
    StudioVirtual::Model model;
    std::vector<Mdl44GroupSource> sources;
    std::shared_ptr<const StudioModelBuffer> RootBuffer() const
    { return sources.empty() ? std::shared_ptr<const StudioModelBuffer>() : sources[0].buffer; }
};
#endif
