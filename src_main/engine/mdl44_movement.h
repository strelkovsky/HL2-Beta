// Root movement in version 44 animation descriptors (SE2007 studio movement layout).
#ifndef ENGINE_MDL44_MOVEMENT_H
#define ENGINE_MDL44_MOVEMENT_H
#include "studio_virtual_model.h"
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
        int count=StudioFormat::ReadI32(p,clip.offset+20), relative=StudioFormat::ReadI32(p,clip.offset+24);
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
            int end=StudioFormat::ReadI32(p,at); float v0,v1,angle,dir[3],pos[3];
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
        // A clip may hold its final pose beyond the last movement key.
        // Studio_AnimMovement uses the position accumulated by Studio_AnimPosition
        // even in that tail (e.g. canals_matt_beglad ends motion at frame 51/95).
        for(int k=0;k<3;++k) out.position[k]=previous.position[k]*(1+loops);
        out.yaw=previous.yaw*(1+loops);
        hasMovement=true;
        return true;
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
    // Resolve a validated movement table without retaining pointers beyond the MDL buffer.
    inline bool MovementTable(const unsigned char *p,size_t size,const Mdl44Animation::Descriptor &clip,size_t &base,int &count)
    {
        if(!p || !Mdl44Animation::Span(clip.offset,28,size)) return false;
        count=StudioFormat::ReadI32(p,clip.offset+20);
        const int relative=StudioFormat::ReadI32(p,clip.offset+24);
        if(count<0 || relative<0) return false;
        if(!count) { base=0; return true; }
        if(!relative || clip.frames<2 || static_cast<size_t>(relative)>size-clip.offset) return false;
        base=clip.offset+static_cast<size_t>(relative);
        return static_cast<size_t>(count)<=(size-base)/44;
    }
    // SE2007 Studio_AnimVelocity: movement values are per block and are
    // converted to units/second using the animation fps and frame span.
    inline bool Velocity(const unsigned char *p,size_t size,const Mdl44Animation::Descriptor &clip,float cycle,float *velocity,bool &moving)
    {
        if(!velocity || !std::isfinite(cycle) || std::fabs(cycle)>1000000.0f || !std::isfinite(clip.fps) || clip.fps<0) return false;
        size_t base; int count; if(!MovementTable(p,size,clip,base,count)) return false;
        float result[3]={}; moving=false;
        if(!count) { std::memcpy(velocity,result,sizeof(result)); return true; }
        float frame=cycle*(clip.frames-1);
        frame-=static_cast<int>(frame/(clip.frames-1));
        float previous=0;
        for(int i=0;i<count;++i)
        {
            size_t at=base+static_cast<size_t>(i)*44; int end=StudioFormat::ReadI32(p,at); float v0,v1,dir[3];
            if(end<=previous || end>clip.frames-1 || !ReadFloat(p,size,at+8,v0) || !ReadFloat(p,size,at+12,v1)) return false;
            for(int j=0;j<3;++j) if(!ReadFloat(p,size,at+20+j*4,dir[j])) return false;
            if(end>=frame)
            {
                float f=(frame-previous)/(end-previous);
                float speed=(v0*(1-f)+v1*f)*clip.fps/(end-previous);
                for(int j=0;j<3;++j) { result[j]=dir[j]*speed; if(!std::isfinite(result[j])) return false; }
                moving=true; break;
            }
            previous=static_cast<float>(end);
        }
        std::memcpy(velocity,result,sizeof(result)); return true;
    }
    // SE2007 Studio_FindAnimDistance: integrate each movement block and solve
    // its quadratic; an animation without movement returns 1 for positive distance.
    inline bool DistanceCycle(const unsigned char *p,size_t size,const Mdl44Animation::Descriptor &clip,float distance,float &cycle)
    {
        if(!std::isfinite(distance)) return false;
        size_t base; int count; if(!MovementTable(p,size,clip,base,count)) return false;
        if(distance<=0) { cycle=0; return true; }
        float previous=0;
        for(int i=0;i<count;++i)
        {
            size_t at=base+static_cast<size_t>(i)*44; int end=StudioFormat::ReadI32(p,at); float v0,v1;
            if(end<=previous || end>clip.frames-1 || !ReadFloat(p,size,at+8,v0) || !ReadFloat(p,size,at+12,v1)) return false;
            float movement=(v0+v1)*0.5f;
            if(movement>=distance)
            {
                const float a=0.5f*(v1-v0), b=v0, c=-distance;
                float root=0;
                if(a==0) { if(b!=0) root=-c/b; else { cycle=0; return true; } }
                else { float d=b*b-4*a*c; if(d<0 || !std::isfinite(d)) { cycle=0; return true; } root=(-b+std::sqrt(d))/(2*a); }
                const float result=(previous+root*(end-previous))/(clip.frames-1);
                if(!std::isfinite(result)) return false; cycle=result; return true;
            }
            distance-=movement; previous=static_cast<float>(end);
        }
        cycle=1.0f; return true;
    }
    inline bool SequenceVelocity(const unsigned char *p,size_t size,const StudioVirtual::Group &group,const Mdl44Sequence::Sequence &seq,const Mdl44Blend::Grid &grid,const float *pose,size_t count,float cycle,float *velocity)
    {
        if(!velocity) return false;
        std::vector<float> local(group.masterPose.size(),0.0f);
        for(size_t i=0;i<local.size();++i) if(pose && group.masterPose[i]>=0 && static_cast<size_t>(group.masterPose[i])<count) local[i]=pose[group.masterPose[i]];
        Mdl44Blend::Weights weights; if(!Mdl44Blend::Calculate(grid,local.empty()?NULL:&local[0],local.size(),weights)) return false;
        float result[3]={}; bool found=false;
        for(int i=0;i<4;++i) if(weights.weight[i]>0)
        {
            if(weights.animation[i]>=seq.animations.size() || seq.animations[weights.animation[i]]>=group.animations.clips.size()) return false;
            float v[3]; bool moving;
            if(!Velocity(p,size,group.animations.clips[seq.animations[weights.animation[i]]],cycle,v,moving)) return false;
            if(moving) { found=true; for(int j=0;j<3;++j) result[j]+=weights.weight[i]*v[j]; }
        }
        for(int j=0;j<3;++j) if(!std::isfinite(result[j])) return false;
        std::memcpy(velocity,result,sizeof(result)); return found;
    }
    inline bool SequenceDistanceCycle(const unsigned char *p,size_t size,const StudioVirtual::Group &group,const Mdl44Sequence::Sequence &seq,const Mdl44Blend::Grid &grid,const float *pose,size_t count,float distance,float &cycle)
    {
        std::vector<float> local(group.masterPose.size(),0.0f);
        for(size_t i=0;i<local.size();++i) if(pose && group.masterPose[i]>=0 && static_cast<size_t>(group.masterPose[i])<count) local[i]=pose[group.masterPose[i]];
        Mdl44Blend::Weights weights; if(!Mdl44Blend::Calculate(grid,local.empty()?NULL:&local[0],local.size(),weights)) return false;
        float result=0;
        for(int i=0;i<4;++i) if(weights.weight[i]>0)
        {
            if(weights.animation[i]>=seq.animations.size() || seq.animations[weights.animation[i]]>=group.animations.clips.size()) return false;
            float t; if(!DistanceCycle(p,size,group.animations.clips[seq.animations[weights.animation[i]]],distance,t)) return false;
            result+=weights.weight[i]*t;
        }
        if(!std::isfinite(result)) return false; cycle=result; return true;
    }
    inline bool Sequence(const unsigned char *p,size_t size,const StudioVirtual::Group &group,const Mdl44Sequence::Sequence &seq,const Mdl44Blend::Grid &grid,const float *pose,size_t count,float from,float to,Motion &out)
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
