// Geometry shared by the two-link studio IK solvers.
#ifndef GAME_SHARED_STUDIO_BONE_IK_H
#define GAME_SHARED_STUDIO_BONE_IK_H
#include <cmath>

namespace StudioBoneIK
{
    // Capture contacts before pose changes and solve them afterwards. A
    // failed phase stops subsequent phases so partial work is not hidden.
    template <typename Capture, typename Apply, typename Solve>
    inline bool WithLocks(bool enabled,Capture capture,Apply apply,Solve solve)
    {
        if (enabled && !capture()) return false;
        if (!apply()) return false;
        return !enabled || solve();
    }
    // Both endpoints are separated by distance. The old solver clamps the
    // projection to the first segment; the newer solver permits negative
    // projection for unequal limb lengths and handles reach before this call.
    inline bool JointCoordinates(float first,float second,float distance,bool clampProjection,float &along,float &height)
    {
        if (!std::isfinite(first) || !std::isfinite(second) || !std::isfinite(distance) ||
            first<=0 || second<=0 || distance<=0) return false;
        float projected=clampProjection ? (distance+(first*first-second*second)/distance)*0.5f :
            (first*first-second*second+distance*distance)/(2.0f*distance);
        if (!std::isfinite(projected)) return false;
        if (clampProjection)
        {
            if (projected<0) projected=0; if (projected>first) projected=first;
            if (projected<=0 || projected>=first) return false;
        }
        float squared=first*first-projected*projected;
        if (!std::isfinite(squared) || squared < -1e-4f) return false;
        if (squared<0) squared=0;
        along=projected; height=std::sqrt(squared); return true;
    }
}
#endif
