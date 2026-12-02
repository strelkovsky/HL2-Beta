// Material-space mouth direction and flex intensity, as in SE2007.
#ifndef STUDIO_MOUTH_LIGHTING_H
#define STUDIO_MOUTH_LIGHTING_H
#include "studio_mesh_face.h"
namespace StudioMouthLighting
{
    inline void Compute(const StudioMouthInput &input, StudioMouthOutput &out)
    {
        StudioMouthOutput result={};
        for (int axis=0;axis<3;++axis)
            result.forward[axis]=-(input.bone[axis][0]*input.forward[0]+input.bone[axis][1]*input.forward[1]+input.bone[axis][2]*input.forward[2]);
        result.illumination=input.flexWeight;
        if (result.illumination<0) result.illumination=0;
        if (result.illumination>1) result.illumination=1;
        out=result;
    }
}
#endif
