// Eye-space projection follows SE2007 R_StudioEyeballPosition.
#ifndef STUDIO_EYE_PROJECTION_IMPL_H
#define STUDIO_EYE_PROJECTION_IMPL_H
#include "studio_eye_projection.h"
#include "studio_eye_glint.h"
#include "vector.h"
#include <cmath>
#include <cstring>
namespace StudioEyeProjection
{
    inline bool Compute(const StudioEyeInput &eye, StudioEyeOutput &out)
    {
        Vector origin, up, forward, right;
        for (int r=0;r<3;++r)
        {
            origin[r]=eye.bone[r][3]; up[r]=0; forward[r]=0;
            for (int c=0;c<3;++c) { origin[r]+=eye.bone[r][c]*eye.origin[c]; up[r]+=eye.bone[r][c]*eye.up[c]; forward[r]-=eye.bone[r][c]*eye.forward[c]; }
        }
        if (eye.hasTarget && std::isfinite(eye.target[0]) && std::isfinite(eye.target[1]) && std::isfinite(eye.target[2]) &&
            (eye.target[0]!=0 || eye.target[1]!=0 || eye.target[2]!=0)) forward=Vector(eye.target[0],eye.target[1],eye.target[2])-origin;
        if (VectorNormalize(forward)<0.001f || VectorNormalize(up)<0.001f) return false;
        CrossProduct(forward,up,right); if (VectorNormalize(right)<0.001f) return false;
        forward+=right*(eye.zOffset*2); if (VectorNormalize(forward)<0.001f) return false;
        CrossProduct(forward,up,right); if (VectorNormalize(right)<0.001f) return false;
        CrossProduct(right,forward,up); if (VectorNormalize(up)<0.001f) return false;
        StudioEyeOutput result={};
        std::memcpy(result.origin,origin.Base(),sizeof(result.origin)); std::memcpy(result.localUp,eye.up,sizeof(result.localUp));
        std::memcpy(result.worldUp,up.Base(),sizeof(result.worldUp)); std::memcpy(result.worldForward,forward.Base(),sizeof(result.worldForward));
        for (int j=0;j<3;++j) { result.irisU[j]=-eye.irisScale*right[j]; result.irisV[j]=-eye.irisScale*up[j]; }
        result.irisU[3]=0.5f-DotProduct(origin,Vector(result.irisU[0],result.irisU[1],result.irisU[2]));
        result.irisV[3]=0.5f-DotProduct(origin,Vector(result.irisV[0],result.irisV[1],result.irisV[2]));
        result.glintValid=StudioEyeGlint::Project(origin.Base(),eye.radius,eye.viewRight,eye.viewUp,result.glintU,result.glintV);
        out=result; return true;
    }
}
#endif
