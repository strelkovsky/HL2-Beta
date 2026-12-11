// Bone-controller lookup and value conversion for MDL 44.
// Matches Studio_SetController/Studio_GetController in SE2007.
#ifndef GAME_SHARED_STUDIO44_CONTROLLER_H
#define GAME_SHARED_STUDIO44_CONTROLLER_H
#include "imdl44modelinfo.h"
#include <cmath>

namespace Studio44Controller
{
    enum FindResult { Invalid, NotFound, Found };
    enum { RotationMask = 0x08 | 0x10 | 0x20 }; // STUDIO_XR | STUDIO_YR | STUDIO_ZR

    // Input fields, not record positions, identify controller slots.
    template<class ModelInfo>
    inline FindResult Find(ModelInfo *info, const model_t *model, int input, StudioFormat::bonecontroller_t &out)
    {
        StudioFormat::Header header;
        if (!info || !model || input<0 || !info->GetStudioHeader(model,header) ||
            header.length<0 || header.numbonecontrollers<0 || header.bonecontrollerindex<0) return Invalid;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.bonecontrollerindex);
        if (start>length || static_cast<size_t>(header.numbonecontrollers)>(length-start)/sizeof(StudioFormat::bonecontroller_t)) return Invalid;
        for (int i=0;i<header.numbonecontrollers;++i)
        {
            StudioFormat::bonecontroller_t controller;
            if (!info->BoneController(model,i,controller)) return Invalid;
            if (controller.inputfield==input) { out=controller; return Found; }
        }
        return NotFound;
    }

    // On failure leave both outputs unchanged. Ranged and encoded values follow
    // Valve's reversed-rotation and 360-degree wrapping conventions.
    inline bool Encode(const StudioFormat::bonecontroller_t &controller, float input, float &encoded, float &value)
    {
        const float start=controller.start, end=controller.end;
        if (!std::isfinite(input) || !std::isfinite(start) || !std::isfinite(end) || start==end) return false;
        const float range=end-start;
        if (!std::isfinite(range)) return false;
        float wrapped=input;
        const bool rotational=(controller.type & RotationMask)!=0;
        if (rotational)
        {
            if (end<start) wrapped=-wrapped;
            if (static_cast<double>(start)+359.0 >= end)
            {
                const double midpoint=(static_cast<double>(start)+end)/2.0;
                if (wrapped>midpoint+180.0) wrapped-=360.0f;
                if (wrapped<midpoint-180.0) wrapped+=360.0f;
            }
            else if (wrapped>360.0f) wrapped=std::fmod(wrapped,360.0f);
            else if (wrapped<0.0f) wrapped=std::fmod(wrapped,360.0f)+360.0f;
        }
        float result=(wrapped-start)/range;
        if (!std::isfinite(result)) return false;
        if (result<0) result=0;
        if (result>1) result=1;
        float ranged=(1.0f-result)*start+result*end;
        if (rotational && end<start) ranged=-ranged;
        if (!std::isfinite(ranged)) return false;
        encoded=result; value=ranged; return true;
    }

    inline bool Decode(const StudioFormat::bonecontroller_t &controller, float encoded, float &value)
    {
        if (!std::isfinite(encoded) || !std::isfinite(controller.start) || !std::isfinite(controller.end)) return false;
        const float result=encoded*(controller.end-controller.start)+controller.start;
        if (!std::isfinite(result)) return false;
        value=result; return true;
    }
}
#endif
