// SE2007-style FACS eyelid weights from eye orientation and flex weights.
#ifndef STUDIO_EYE_EYELIDS_H
#define STUDIO_EYE_EYELIDS_H
#include "studio_eye_projection.h"
#include <cmath>
namespace StudioEyeEyelids
{
    inline float Clamp(float x) { return x < -1 ? -1 : (x > 1 ? 1 : x); }
    inline bool Compute(const StudioEyelidInput &eye, const float *localUp,
                        const float *localForward, float *weights, unsigned int count)
    {
        if (eye.nonFACS) return true;
        if (!localUp || !localForward || !weights || !std::isfinite(eye.radius) || eye.radius<=0 ||
            eye.upperLid<0 || eye.lowerLid<0 || static_cast<unsigned int>(eye.upperLid)>=count || static_cast<unsigned int>(eye.lowerLid)>=count) return false;
        float upper=0, lower=0;
        for (int i=0;i<3;++i)
        {
            if (eye.upper[i]<0 || eye.lower[i]<0 || static_cast<unsigned int>(eye.upper[i])>=count || static_cast<unsigned int>(eye.lower[i])>=count) return false;
            upper+=weights[eye.upper[i]]*std::asin(Clamp(eye.upperTarget[i]/eye.radius));
            lower+=weights[eye.lower[i]]*std::asin(Clamp(eye.lowerTarget[i]/eye.radius));
        }
        float lidUpper=0,lidLower=0;
        for (int i=0;i<3;++i)
        {
            lidUpper+=eye.radius*(std::sin(upper)*localUp[i]+std::cos(upper)*localForward[i])*eye.up[i];
            lidLower+=eye.radius*(std::sin(lower)*localUp[i]+std::cos(lower)*localForward[i])*eye.up[i];
        }
        if (!std::isfinite(lidUpper) || !std::isfinite(lidLower)) return false;
        weights[eye.upperLid]=lidUpper; weights[eye.lowerLid]=lidLower; return true;
    }
}
#endif
