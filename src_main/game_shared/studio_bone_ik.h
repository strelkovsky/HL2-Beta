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
    // SE2007 IK rule envelope and contact latch, including a rule crossing
    // the end of the animation cycle.
    inline bool RulePhase(float start,float peak,float tail,float end,float cycle,
                          float &wrapped,float &sample,float &weight,bool &latch)
    {
        if (!std::isfinite(start) || !std::isfinite(peak) || !std::isfinite(tail) ||
            !std::isfinite(end) || !std::isfinite(cycle) || start>peak || peak>tail || tail>end) return false;
        float current=cycle;
        if (end>1.0f && current<start) current+=1.0f;
        float sampleTime=current, amount=0;
        if (current<start) sampleTime=start;
        else if (current<peak) amount=(current-start)/(peak-start);
        else if (current<tail) amount=1;
        else if (current<end) amount=1-(current-tail)/(end-tail);
        else sampleTime=end;
        wrapped=current; sample=sampleTime; weight=amount*amount*(3.0f-2.0f*amount);
        latch=current>=peak && current<end; return true;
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
