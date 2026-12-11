// Apply MDL 44 bone controllers after sequence and layer evaluation, as in SE2007 CalcBoneAdj.
#ifndef ENGINE_MDL44_CONTROLLERS_H
#define ENGINE_MDL44_CONTROLLERS_H
#include "mdl44_animation.h"
#include "../public/studio.h"
#include "../game_shared/studio_bone_blend.h"
#include <cmath>
#include <vector>

namespace Mdl44Controllers
{
    inline bool Apply(const unsigned char *data, size_t size, const StudioFormat::Header &header,
                      const float *controllers, unsigned int controllerCount,
                      std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if (header.numbonecontrollers < 0 || (controllerCount && !controllers)) return false;
        if (!controllerCount || !header.numbonecontrollers) return true;
        std::vector<Mdl44Animation::LocalPose> result(pose);
        for (int i=0; i<header.numbonecontrollers; ++i)
        {
            StudioFormat::bonecontroller_t record;
            if (!StudioFormat::BoneController(data,size,header,i,record) || record.bone<0 ||
                static_cast<size_t>(record.bone)>=result.size() || record.inputfield<0 ||
                !std::isfinite(record.start) || !std::isfinite(record.end)) return false;
            // Some models can contain channels not supplied by this entity.
            if (static_cast<unsigned int>(record.inputfield)>=controllerCount) continue;
            if (!StudioBoneBlend::ApplyController(result[record.bone],record.type,record.start,record.end,
                                                   controllers[record.inputfield])) return false;
        }
        pose.swap(result);
        return true;
    }
}
#endif
