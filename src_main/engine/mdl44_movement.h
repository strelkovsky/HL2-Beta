// Root movement in version 44 animation descriptors (SE2007 studio movement layout).
#ifndef ENGINE_MDL44_MOVEMENT_H
#define ENGINE_MDL44_MOVEMENT_H
#include "mdl44_virtual.h"
#include <cmath>

namespace Mdl44Movement
{
    struct Motion { float position[3]; float yaw; };
    inline void Clear(Motion &m) { m.position[0]=m.position[1]=m.position[2]=m.yaw=0.0f; }
    inline bool ReadFloat(const unsigned char *p,size_t size,size_t at,float &out)
    { if(!Mdl44Animation::Span(at,4,size)) return false; std::memcpy(&out,p+at,4); return std::isfinite(out); }
    // A missing movement table is valid and means a stationary animation.
    inline bool Position(const unsigned char *p,size_t size,const Mdl44Animation::Descriptor &clip,float cycle,Motion &out,bool &hasMovement)
    {
        Clear(out); hasMovement=false;
        if(!p || !std::isfinite(cycle) || !Mdl44Animation::Span(clip.offset,28,size)) return false;
        int count=Mdl44Skeleton::ReadI32(p,clip.offset+20), relative=Mdl44Skeleton::ReadI32(p,clip.offset+24);
        if(count<0 || relative<0) return false;
        if(!count) return true;
        if(!relative || static_cast<size_t>(relative)>size-clip.offset) return false;
        size_t base=clip.offset+static_cast<size_t>(relative);
        if(static_cast<size_t>(count)>(size-base)/44 || clip.frames<2 || std::fabs(cycle)>1000000.0f) return false;
        int loops=cycle>1.0f ? static_cast<int>(cycle) : cycle<0.0f ? static_cast<int>(cycle)-1 : 0;
        float frame=(cycle-loops)*(clip.frames-1), prevFrame=0.0f;
        Motion previous; Clear(previous);
        for(int i=0;i<count;++i)
        {
            size_t at=base+static_cast<size_t>(i)*44;
            int end=Mdl44Skeleton::ReadI32(p,at); float v0,v1,angle,dir[3],pos[3];
            if(end<=prevFrame || end>clip.frames-1 || !ReadFloat(p,size,at+8,v0) || !ReadFloat(p,size,at+12,v1) || !ReadFloat(p,size,at+16,angle)) return false;
            for(int k=0;k<3;++k) if(!ReadFloat(p,size,at+20+k*4,dir[k]) || !ReadFloat(p,size,at+32+k*4,pos[k])) return false;
            if(frame<=end)
            {
                float f=(frame-prevFrame)/(end-prevFrame), dist=v0*f+0.5f*(v1-v0)*f*f;
                for(int k=0;k<3;++k) out.position[k]=previous.position[k]+dist*dir[k];
                out.yaw=previous.yaw*(1-f)+angle*f;
                if(loops)
                {
                    size_t last=base+static_cast<size_t>(count-1)*44; float value;
                    for(int k=0;k<3;++k) { if(!ReadFloat(p,size,last+32+k*4,value)) return false; out.position[k]+=loops*value; }
                    if(!ReadFloat(p,size,last+16,value)) return false; out.yaw+=loops*value;
                }
                hasMovement=true; return true;
            }
            prevFrame=static_cast<float>(end); previous.yaw=angle;
            for(int k=0;k<3;++k) previous.position[k]=pos[k];
        }
        return false;
    }
    inline bool Delta(const unsigned char *p,size_t size,const Mdl44Animation::Descriptor &clip,float from,float to,Motion &out,bool &hasMovement)
    {
        Motion a,b; bool hasA,hasB; Clear(out);
        if(!Position(p,size,clip,from,a,hasA) || !Position(p,size,clip,to,b,hasB) || hasA!=hasB) return false;
        hasMovement=hasA; if(!hasA) return true;
        float radians=-a.yaw*0.01745329251994329577f, c=std::cos(radians), s=std::sin(radians);
        float x=b.position[0]-a.position[0], y=b.position[1]-a.position[1];
        out.position[0]=x*c-y*s; out.position[1]=x*s+y*c; out.position[2]=b.position[2]-a.position[2]; out.yaw=b.yaw-a.yaw;
        return std::isfinite(out.position[0]) && std::isfinite(out.position[1]) && std::isfinite(out.position[2]) && std::isfinite(out.yaw);
    }
    inline bool Sequence(const unsigned char *p,size_t size,const Mdl44Virtual::Group &group,const Mdl44Sequence::Sequence &seq,const Mdl44Blend::Grid &grid,const float *pose,size_t count,float from,float to,Motion &out)
    {
        Clear(out); std::vector<float> local(group.masterPose.size(),0.0f);
        for(size_t i=0;i<local.size();++i) if(pose && group.masterPose[i]>=0 && static_cast<size_t>(group.masterPose[i])<count) local[i]=pose[group.masterPose[i]];
        Mdl44Blend::Weights weights; if(!Mdl44Blend::Calculate(grid,local.empty()?NULL:&local[0],local.size(),weights)) return false;
        bool found=false;
        for(int i=0;i<4;++i) if(weights.weight[i]>0)
        {
            if(weights.animation[i]>=seq.animations.size() || seq.animations[weights.animation[i]]>=group.animations.clips.size()) return false;
            const Mdl44Animation::Descriptor &clip=group.animations.clips[seq.animations[weights.animation[i]]]; Motion d; bool moving;
            if(!Delta(p,size,clip,from,to,d,moving)) return false;
            if(moving) { found=true; for(int k=0;k<3;++k) out.position[k]+=weights.weight[i]*d.position[k]; out.yaw+=weights.weight[i]*d.yaw; }
            else if(!(clip.flags & Mdl44Animation::Delta) && !seq.boneWeights.empty() && seq.boneWeights[0]>0) found=true;
        }
        return found;
    }
}
#endif
