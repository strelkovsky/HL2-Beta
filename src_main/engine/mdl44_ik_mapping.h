// Resolve animation-group IK references against the root model skeleton.
#ifndef ENGINE_MDL44_IK_MAPPING_H
#define ENGINE_MDL44_IK_MAPPING_H
#include "studio_virtual_model.h"
#include "mdl44_ik_rules.h"
#include "../game_shared/studio_bone_mapping.h"

namespace Mdl44IK
{
    inline bool MapRule(const StudioVirtual::Group &group, const Rule &local, Rule &out)
    {
        if (!group.ikValid || local.chain<0 || static_cast<size_t>(local.chain)>=group.masterIKChain.size()) return false;
        const int chain=StudioBoneMapping::Remap(group.masterIKChain,local.chain);
        if (chain<0) return false;
        Rule mapped=local;
        mapped.chain=chain;
        // A negative relative bone means world space. Slots identify IK targets
        // and are not chain indices, so they must not be remapped.
        if (local.bone>=0)
        {
            mapped.bone=StudioBoneMapping::Remap(group.masterBone,local.bone);
            if (mapped.bone<0) return false;
        }
        out=mapped;
        return true;
    }
}
#endif
