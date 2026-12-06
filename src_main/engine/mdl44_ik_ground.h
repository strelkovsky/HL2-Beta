// Ground-contact geometry for MDL 44 IK, following SE2007's target setup.
#ifndef ENGINE_MDL44_IK_GROUND_H
#define ENGINE_MDL44_IK_GROUND_H
#include "mdl44_ik_solver.h"
#include "mdl44_ik_targets.h"

namespace Mdl44IK
{
    struct GroundProbe
    {
        Point start,end,up,ground;
        float radius,height;
        Mdl44Binding::Matrix footpad,error,root;
    };

    // The caller must trace this hull, excluding the subject and characters.
    // No collision queries or persistent contact state are hidden here.
    inline bool BuildGroundProbe(const Mdl44Binding::Matrix &root,const Mdl44Binding::Matrix &foot,
                                 const Target &target,GroundProbe &out,const Point *absoluteOrigin=NULL)
    {
        if (target.type!=Ground || !std::isfinite(target.height) || target.height<=0 ||
            !std::isfinite(target.floor) || !std::isfinite(target.radius) || target.radius<0) return false;
        for(int i=0;i<3;++i) for(int j=0;j<4;++j)
            if(!std::isfinite(root.m[i][j]) || !std::isfinite(foot.m[i][j])) return false;
        Mdl44Animation::LocalPose local={};
        std::memcpy(local.position,target.error.position,sizeof(local.position));
        std::memcpy(local.rotation,target.error.rotation,sizeof(local.rotation));
        Mdl44Binding::Matrix error,inverse={};
        if (!Mdl44Binding::LocalMatrix(local,error)) return false;
        for(int i=0;i<3;++i)
        {
            for(int j=0;j<3;++j) inverse.m[i][j]=error.m[j][i];
            inverse.m[i][3]=-(inverse.m[i][0]*error.m[0][3]+inverse.m[i][1]*error.m[1][3]+inverse.m[i][2]*error.m[2][3]);
        }
        GroundProbe probe={}; probe.error=error; probe.root=root; probe.footpad=Mdl44Binding::Multiply(foot,inverse);
        probe.up=Column(root,2); if (!Normalize(probe.up)) return false;
        const Point renderOrigin=Column(root,3), delta=Sub(Column(probe.footpad,3),renderOrigin);
        const Point origin=absoluteOrigin ? *absoluteOrigin : renderOrigin;
        if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z)) return false;
        const Point ground=Add(origin,Add(Sub(delta,Scale(probe.up,Dot(delta,probe.up))),Scale(probe.up,target.floor)));
        probe.ground=ground; probe.height=target.height;
        probe.start=Add(ground,Scale(probe.up,target.height));
        probe.end=Sub(ground,Scale(probe.up,target.height));
        probe.radius=(std::max)(target.radius,1.0f);
        out=probe; return true;
    }

    // When the vertical hull starts inside a solid, SE2007 traces from a
    // reachable point near the hip towards the estimated ground, then down.
    inline bool GroundRecoveryStart(const GroundProbe &probe,Point hip,Point knee,Point ankle,Point &start)
    {
        const Point upper=Sub(knee,hip), lower=Sub(ankle,knee);
        const float upperLength=std::sqrt(Dot(upper,upper)), lowerLength=std::sqrt(Dot(lower,lower));
        Point hipToTarget=Sub(Column(probe.footpad,3),hip);
        if (!std::isfinite(upperLength) || !std::isfinite(lowerLength) ||
            !std::isfinite(probe.height) || probe.height<=0 || !Normalize(hipToTarget)) return false;
        const Point closest=Add(hip,Scale(hipToTarget,std::fabs(upperLength-lowerLength)*1.01f));
        Point direction=Sub(probe.ground,closest);
        if (!Normalize(direction)) return false;
        const Point result=Sub(probe.ground,Scale(direction,probe.height));
        if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z)) return false;
        start=result; return true;
    }

    // A trace miss or start-solid must be rejected by the caller. For a world
    // hit, reproduce SE2007's slope clamp and disc-edge correction.
    inline bool GroundFootTarget(const GroundProbe &probe,Point hit,Point normal,bool hitWorld,
                                 Mdl44Binding::Matrix &out)
    {
        if (!std::isfinite(hit.x) || !std::isfinite(hit.y) || !std::isfinite(hit.z) || !Normalize(normal)) return false;
        Mdl44Binding::Matrix footpad=probe.footpad;
        if (hitWorld)
        {
            const float limit=0.832f, dot=Dot(normal,probe.up);
            if (dot<0) return false;
            if (dot<limit)
            {
                Point side=Sub(normal,Scale(probe.up,dot)); if (!Normalize(side)) return false;
                normal=Add(Scale(probe.up,limit),Scale(side,std::sqrt(1-limit*limit)));
            }
            if (normal.z<=0.9999f)
                hit.z-=normal.z>0.707f ? probe.radius*std::sqrt((std::max)(0.0f,1-normal.z*normal.z))/normal.z : probe.radius;
            Point right=Column(footpad,1), forward=Cross(right,normal);
            if (!Normalize(forward)) return false;
            right=Cross(normal,forward); if (!Normalize(right)) return false;
            SetColumn(footpad,0,forward); SetColumn(footpad,1,right); SetColumn(footpad,2,normal);
        }
        else
        {
            // SE2007 uses the character's render angles for non-world hits.
            for(int i=0;i<3;++i) SetColumn(footpad,i,Column(probe.root,i));
        }
        SetColumn(footpad,3,hit);
        out=Mdl44Binding::Multiply(footpad,probe.error); return true;
    }
}
#endif
