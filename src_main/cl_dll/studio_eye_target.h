#ifndef CLIENT_STUDIO_EYE_TARGET_H
#define CLIENT_STUDIO_EYE_TARGET_H
#include "mathlib.h"

// SE2007 C_BaseFlex::SetViewTarget: eye controls and cone clamp operate in
// attachment space, then the adjusted target is returned in world space.
namespace StudioEyeTarget
{
    inline Vector Adjust(const Vector &target, const matrix3x4_t &attachment, float pitch, float yaw)
    {
        Vector local; VectorITransform(target,attachment,local);
        if (local.x<6) local.x=6;
        const float distance=VectorNormalize(local);
        Vector deflection; AngleVectors(QAngle(pitch,yaw,0),&deflection); deflection.x=0;
        local+=deflection*(local.x*local.x); VectorNormalize(local);
        const float limit=0.866f;
        if (local.x<limit)
        {
            const float side=local.y*local.y+local.z*local.z;
            if (side>0)
            {
                const float scale=sqrtf((1-limit*limit)/side);
                local.x=limit; local.y*=scale; local.z*=scale;
            }
            else local.Init(1,0,0);
        }
        local*=distance;
        Vector adjusted; VectorTransform(local,attachment,adjusted); return adjusted;
    }
}
#endif
