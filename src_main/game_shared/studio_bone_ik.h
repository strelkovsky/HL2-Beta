// Geometry shared by the two-link studio IK solvers.
#ifndef GAME_SHARED_STUDIO_BONE_IK_H
#define GAME_SHARED_STUDIO_BONE_IK_H
#include <cmath>

namespace StudioBoneIK
{
    struct Point { float x,y,z; };
    inline Point Add(Point a,Point b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    inline Point Sub(Point a,Point b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
    inline Point Scale(Point a,float s) { return {a.x*s,a.y*s,a.z*s}; }
    inline float Dot(Point a,Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    inline Point Cross(Point a,Point b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
    inline bool Normalize(Point &p)
    {
        const float n=Dot(p,p);
        if (!std::isfinite(n) || n<1e-12f) return false;
        p=Scale(p,1.0f/std::sqrt(n)); return true;
    }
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
    // Solve the knee in the plane selected by the target hint. Direction is
    // returned normalized; both outputs remain unchanged on failure.
    inline bool SolveJoint(float first,float second,float distance,Point &direction,Point kneeHint,
                           bool clampProjection,Point &joint)
    {
        Point axis=direction;
        if (!Normalize(axis)) return false;
        Point bend=Sub(kneeHint,Scale(axis,Dot(kneeHint,axis)));
        if (!Normalize(bend)) return false;
        float along,height;
        if (!JointCoordinates(first,second,distance,clampProjection,along,height)) return false;
        const Point result=Add(Scale(axis,along),Scale(bend,height));
        if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z)) return false;
        direction=axis; joint=result; return true;
    }
    inline bool SolveJointArrays(float first,float second,const float target[3],const float hint[3],float joint[3])
    {
        if (!target || !hint || !joint) return false;
        Point direction={target[0],target[1],target[2]}, kneeHint={hint[0],hint[1],hint[2]}, result;
        const float distance=std::sqrt(Dot(direction,direction));
        if (!SolveJoint(first,second,distance,direction,kneeHint,true,result)) return false;
        joint[0]=result.x; joint[1]=result.y; joint[2]=result.z; return true;
    }
}
#endif
