// Screen-space eye glint projection, following SE2007 ComputeGlintTextureProjection.
#ifndef STUDIO_EYE_GLINT_H
#define STUDIO_EYE_GLINT_H
#include <cmath>

namespace StudioEyeGlint
{
    inline bool Project(const float *origin, float radius, const float *right, const float *up,
                        float *outU, float *outV)
    {
        if (!origin || !right || !up || !outU || !outV || !std::isfinite(radius) || radius <= 0.0001f) return false;
        const float scale = 0.5f / radius;
        float u[4] = {0,0,0,0.5f}, v[4] = {0,0,0,0.5f};
        for (int i=0; i<3; ++i)
        {
            if (!std::isfinite(origin[i]) || !std::isfinite(right[i]) || !std::isfinite(up[i])) return false;
            u[i] = right[i] * scale; v[i] = up[i] * scale;
            u[3] -= origin[i] * u[i]; v[3] -= origin[i] * v[i];
        }
        for (int i=0; i<4; ++i)
            if (!std::isfinite(u[i]) || !std::isfinite(v[i])) return false;
        for (int i=0; i<4; ++i) { outU[i]=u[i]; outV[i]=v[i]; }
        return true;
    }
}
#endif
