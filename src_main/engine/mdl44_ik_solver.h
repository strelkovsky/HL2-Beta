// Two-segment IK solver, following SE2007 Studio_SolveIK.
#ifndef ENGINE_MDL44_IK_SOLVER_H
#define ENGINE_MDL44_IK_SOLVER_H
#include "mdl44_binding.h"
#include <algorithm>

namespace Mdl44IK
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
    inline Point Column(const Mdl44Binding::Matrix &m,int i) { return {m.m[0][i],m.m[1][i],m.m[2][i]}; }
    inline void SetColumn(Mdl44Binding::Matrix &m,int i,Point p) { m.m[0][i]=p.x; m.m[1][i]=p.y; m.m[2][i]=p.z; }
    inline bool Align(Mdl44Binding::Matrix &m,Point x)
    {
        if (!Normalize(x)) return false;
        Point y=Cross(Column(m,2),x);
        if (!Normalize(y)) return false;
        const Point z=Cross(x,y);
        SetColumn(m,0,x); SetColumn(m,1,y); SetColumn(m,2,z); return true;
    }

    inline Point RotateDirection(const Mdl44Binding::Matrix &bone,const float direction[3])
    {
        return {bone.m[0][0]*direction[0]+bone.m[0][1]*direction[1]+bone.m[0][2]*direction[2],
                bone.m[1][0]*direction[0]+bone.m[1][1]*direction[1]+bone.m[1][2]*direction[2],
                bone.m[2][0]*direction[0]+bone.m[2][1]*direction[1]+bone.m[2][2]*direction[2]};
    }

    // The optional preferred direction and knee position are in the same
    // space as the bone matrices. No matrices are changed on failure.
    inline bool SolveTwoBone(int first,int middle,int end,Point target,std::vector<Mdl44Binding::Matrix> &bones,
                             const Point *preferredKneePosition=NULL,const Point *preferredKneeDirection=NULL)
    {
        const size_t count=bones.size();
        if(first<0 || middle<0 || end<0 || first==middle || first==end || middle==end ||
           static_cast<size_t>(first)>=count || static_cast<size_t>(middle)>=count || static_cast<size_t>(end)>=count ||
           !std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) return false;
        Mdl44Binding::Matrix a=bones[first], b=bones[middle], c=bones[end];
        for(int r=0;r<3;++r) for(int col=0;col<4;++col)
            if(!std::isfinite(a.m[r][col]) || !std::isfinite(b.m[r][col]) || !std::isfinite(c.m[r][col])) return false;
        const Point hip=Column(a,3), knee=Column(b,3), foot=Column(c,3);
        const Point upper=Sub(knee,hip), lower=Sub(foot,knee), original=Sub(foot,hip);
        const float l1=std::sqrt(Dot(upper,upper)), l2=std::sqrt(Dot(lower,lower)), originalLength=std::sqrt(Dot(original,original));
        if (!std::isfinite(l1) || !std::isfinite(l2) || !std::isfinite(originalLength) ||
            l1<1e-6f || l2<1e-6f || originalLength<1e-6f) return false;
        Point kneeDirection, kneePosition;
        if (preferredKneePosition && preferredKneeDirection)
        {
            kneeDirection=*preferredKneeDirection; kneePosition=*preferredKneePosition;
            if (!std::isfinite(kneePosition.x) || !std::isfinite(kneePosition.y) || !std::isfinite(kneePosition.z) ||
                !std::isfinite(kneeDirection.x) || !std::isfinite(kneeDirection.y) || !std::isfinite(kneeDirection.z) ||
                Dot(kneeDirection,kneeDirection)<1e-12f) return false;
        }
        else
        {
            if (originalLength>(l1+l2)*0.9998f) return false;
            kneeDirection=Sub(upper,Scale(original,l1/originalLength));
            if (!Normalize(kneeDirection)) return false;
            kneePosition=knee;
        }
        Point desired=Sub(target,hip);
        float distance=std::sqrt(Dot(desired,desired));
        if (!std::isfinite(distance)) return false;
        const float maximum=(l1+l2)*0.9998f;
        const float minimum=(std::max)(std::fabs(l1-l2)*1.15f,(std::min)(l1,l2)*0.15f);
        if (minimum>maximum) return false;
        if (distance<minimum) { desired=original; distance=originalLength; }
        if (!Normalize(desired)) return false;
        distance=(std::max)(minimum,(std::min)(maximum,distance));
        const float targetDistance=std::sqrt(Dot(Sub(target,hip),Sub(target,hip)));
        const float kneeExtent=(std::max)(l1+l2,targetDistance-(std::min)(l1,l2))*100.0f;
        const Point targetKnee=Add(Sub(kneePosition,hip),Scale(kneeDirection,kneeExtent));
        Point bend=Sub(targetKnee,Scale(desired,Dot(targetKnee,desired)));
        if (!Normalize(bend)) return false;
        const float along=(l1*l1-l2*l2+distance*distance)/(2.0f*distance);
        const float height2=l1*l1-along*along;
        if (!std::isfinite(height2) || height2 < -1e-4f) return false;
        const Point solvedKnee=Add(Scale(desired,along),Scale(bend,std::sqrt((std::max)(0.0f,height2))));
        const Point solvedFoot=Scale(desired,distance);
        if (!Align(a,solvedKnee) || !Align(b,Sub(solvedFoot,solvedKnee))) return false;
        SetColumn(b,3,Add(hip,solvedKnee)); SetColumn(c,3,Add(hip,solvedFoot));
        bones[first]=a; bones[middle]=b; bones[end]=c; return true;
    }
}
#endif
