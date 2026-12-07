// Shared blend of a ground IK target's position, rotation and footprint.
#ifndef GAME_SHARED_STUDIO_BONE_TARGET_H
#define GAME_SHARED_STUDIO_BONE_TARGET_H
#include "studio_bone_blend.h"
#include <algorithm>

namespace StudioBoneTarget
{
    struct GroundEstimate
    {
        float position[3],rotation[4],height,radius,floor,latched;
    };
    // SE2007 native layers conservatively retain the smaller latch; the old
    // studio path interpolates it. No output is changed on failure.
    inline bool Blend(GroundEstimate &current,const GroundEstimate &target,float weight,bool conservativeLatch)
    {
        if (!std::isfinite(weight) || weight<0 || weight>1) return false;
        GroundEstimate result=current;
        if (!StudioBoneBlend::SlerpQuaternion(current.rotation,target.rotation,weight,result.rotation)) return false;
        for (int i=0;i<3;++i)
        {
            result.position[i]=current.position[i]+(target.position[i]-current.position[i])*weight;
            if (!std::isfinite(result.position[i])) return false;
        }
        result.height=current.height+(target.height-current.height)*weight;
        result.radius=current.radius+(target.radius-current.radius)*weight;
        result.floor=current.floor+(target.floor-current.floor)*weight;
        result.latched=conservativeLatch ? (std::min)(current.latched,target.latched) :
            current.latched+(target.latched-current.latched)*weight;
        if (!std::isfinite(result.height) || !std::isfinite(result.radius) ||
            !std::isfinite(result.floor) || !std::isfinite(result.latched)) return false;
        current=result; return true;
    }
}
#endif
