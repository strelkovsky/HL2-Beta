// Prepare eye projection and eyelid flexes together in StudioRender.
#ifndef STUDIO_EYE_SETUP_H
#define STUDIO_EYE_SETUP_H
#include "studio_eye_projection_impl.h"
#include "studio_eye_eyelids.h"

namespace StudioEyeSetup
{
    inline bool Compute(const StudioEyeInput &eye, const StudioEyelidInput *eyelid,
                        float *weights, unsigned int count, StudioEyeOutput &out)
    {
        StudioEyeOutput result;
        if (!StudioEyeProjection::Compute(eye,result)) return false;
        if (eyelid && weights)
        {
            float localUp[3]={}, localForward[3]={};
            for (int j=0;j<3;++j) for (int r=0;r<3;++r)
            {
                localUp[j]+=eye.bone[r][j]*result.worldUp[r];
                localForward[j]+=eye.bone[r][j]*result.worldForward[r];
            }
            // Some models have no eyelid flexes; projection remains valid.
            StudioEyeEyelids::Compute(*eyelid,localUp,localForward,weights,count);
        }
        out=result; return true;
    }
}
#endif
