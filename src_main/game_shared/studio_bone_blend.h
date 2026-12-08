// Format-independent local bone blending used by studio bone setup.
// Rotation order and fixed-alignment interpolation follow SE2007 SlerpBones.
#ifndef GAME_SHARED_STUDIO_BONE_BLEND_H
#define GAME_SHARED_STUDIO_BONE_BLEND_H
#include <cmath>
#include <cstring>
#include <cfloat>
#include <cstddef>
#include <vector>

namespace StudioBoneBlend
{
    struct Pose { float position[3], rotation[4]; };
    template <typename Skeleton, typename Pose>
    inline bool InitPose(const Skeleton &skeleton,std::vector<Pose> &pose)
    {
        std::vector<Pose> result(skeleton.bones.size());
        for (size_t i=0;i<result.size();++i)
            if (!skeleton.bones[i].ReadBindPose(result[i].position,result[i].rotation)) return false;
        pose.swap(result); return true;
    }
    template <typename Pose>
    inline void InitDeltaPose(size_t count,std::vector<Pose> &pose)
    {
        pose.resize(count);
        for (size_t i=0;i<count;++i)
        {
            std::memset(pose[i].position,0,sizeof(pose[i].position));
            std::memset(pose[i].rotation,0,sizeof(pose[i].rotation)); pose[i].rotation[3]=1;
        }
    }
    inline bool Normalize(float q[4])
    {
        float n=0; for(int i=0;i<4;++i) { if(!std::isfinite(q[i])) return false; n+=q[i]*q[i]; }
        if(!std::isfinite(n) || n<1e-12f) return false;
        n=1.0f/std::sqrt(n); for(int i=0;i<4;++i) q[i]*=n; return true;
    }
    inline bool BlendQuaternion(const float a[4],const float b[4],float t,float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i];
        const float sign=dot<0 ? -1.0f : 1.0f;
        for(int i=0;i<4;++i) out[i]=a[i]*(1-t)+b[i]*(t*sign);
        return Normalize(out);
    }
    inline bool SlerpQuaternion(const float a[4],const float b[4],float t,float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i];
        const float sign=dot<0 ? -1.0f : 1.0f; dot=std::fabs(dot); if(dot>1) dot=1;
        if(dot>0.9995f) return BlendQuaternion(a,b,t,out);
        const float angle=std::acos(dot), denom=std::sin(angle);
        const float left=std::sin((1-t)*angle)/denom, right=std::sin(t*angle)/denom*sign;
        for(int i=0;i<4;++i) out[i]=a[i]*left+b[i]*right;
        return Normalize(out);
    }
    inline bool ScaleDelta(const float input[4],float weight,float out[4])
    {
        float q[4]; std::memcpy(q,input,sizeof(q)); if(!Normalize(q)) return false;
        float sn=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]); if(sn>1) sn=1;
        const float scaled=std::sin(std::asin(sn)*weight), factor=scaled/(sn+FLT_EPSILON);
        for(int i=0;i<3;++i) out[i]=q[i]*factor;
        out[3]=std::sqrt((1-scaled*scaled)>0 ? 1-scaled*scaled : 0);
        if(q[3]<0) out[3]=-out[3]; return true;
    }
    inline bool Multiply(const float a[4],const float b[4],float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=a[i]*b[i]; const float s=dot<0 ? -1.0f : 1.0f;
        const float x=b[0]*s,y=b[1]*s,z=b[2]*s,w=b[3]*s;
        out[0]=a[0]*w+a[1]*z-a[2]*y+a[3]*x;
        out[1]=-a[0]*z+a[1]*w+a[2]*x+a[3]*y;
        out[2]=a[0]*y-a[1]*x+a[2]*w+a[3]*z;
        out[3]=-a[0]*x-a[1]*y-a[2]*z+a[3]*w;
        return Normalize(out);
    }
    // Apply one decoded bone controller, matching CalcBoneAdj in SE2007.
    template <typename PoseType>
    inline bool ApplyController(PoseType &bone,int type,float start,float end,float input)
    {
        if (!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(input)) return false;
        if (input<0) input=0; if (input>1) input=1;
        const float value=(1.0f-input)*start+input*end;
        if (!std::isfinite(value)) return false;
        type &= 0x0003ffff;
        if (type==1 || type==2 || type==4)
        {
            const int axis=type==1 ? 0 : type==2 ? 1 : 2;
            const float result=bone.position[axis]+value;
            if (!std::isfinite(result)) return false;
            bone.position[axis]=result;
        }
        else if (type==8 || type==16 || type==32)
        {
            const float half=value*(3.14159265358979323846f/360.0f);
            float adjustment[4]={0,0,0,std::cos(half)}, result[4];
            adjustment[type==8 ? 0 : type==16 ? 1 : 2]=std::sin(half);
            if (!Multiply(adjustment,bone.rotation,result)) return false;
            std::memcpy(bone.rotation,result,sizeof(result));
        }
        return true;
    }
    // Valve's no-alignment interpolation keeps the input quaternion signs.
    inline bool SlerpNoAlign(const float p[4],const float q[4],float t,float out[4])
    {
        float dot=0; for(int i=0;i<4;++i) dot+=p[i]*q[i];
        if (!std::isfinite(dot) || !std::isfinite(t)) return false;
        if ((1.0f+dot)>0.000001f)
        {
            float left,right;
            if ((1.0f-dot)>0.000001f)
            {
                const float angle=std::acos(dot), denominator=std::sin(angle);
                left=std::sin((1.0f-t)*angle)/denominator; right=std::sin(t*angle)/denominator;
            }
            else { left=1.0f-t; right=t; }
            for(int i=0;i<4;++i) out[i]=left*p[i]+right*q[i];
        }
        else
        {
            out[0]=-q[1]; out[1]=q[0]; out[2]=-q[3]; out[3]=q[2];
            const float halfPi=1.57079632679489661923f;
            const float left=std::sin((1.0f-t)*halfPi), right=std::sin(t*halfPi);
            for(int i=0;i<3;++i) out[i]=left*p[i]+right*out[i];
        }
        for(int i=0;i<4;++i) if(!std::isfinite(out[i])) return false;
        return true;
    }
    // SE2007 BlendBones uses normalized linear interpolation between clips,
    // whereas SlerpBones uses spherical interpolation between sequences.
    template <typename PoseType>
    inline bool BlendBone(PoseType &dst,const PoseType &sample,float weight,bool fixedAlignment)
    {
        float q[4];
        if (fixedAlignment)
        {
            for(int i=0;i<4;++i) q[i]=sample.rotation[i]*weight+dst.rotation[i]*(1-weight);
            if (!Normalize(q)) return false;
        }
        else if (!BlendQuaternion(sample.rotation,dst.rotation,1-weight,q)) return false;
        for(int i=0;i<3;++i)
        {
            dst.position[i]=dst.position[i]*(1-weight)+sample.position[i]*weight;
            if (!std::isfinite(dst.position[i])) return false;
        }
        std::memcpy(dst.rotation,q,sizeof(q)); return true;
    }
    // Pose is caller-owned; the caller handles transactionality across bones.
    template <typename Pose>
    inline bool SlerpBone(Pose &dst,const Pose &sample,float weight,bool delta,bool post,bool fixedAlignment)
    {
        for(int k=0;k<3;++k)
        {
            dst.position[k]=delta ? dst.position[k]+sample.position[k]*weight :
                dst.position[k]*(1-weight)+sample.position[k]*weight;
            if(!std::isfinite(dst.position[k])) return false;
        }
        float q[4];
        if(delta)
        {
            float scaled[4]; if(!ScaleDelta(sample.rotation,weight,scaled)) return false;
            if(post ? !Multiply(dst.rotation,scaled,q) : !Multiply(scaled,dst.rotation,q)) return false;
        }
        else if(fixedAlignment)
        { if(!SlerpNoAlign(sample.rotation,dst.rotation,1.0f-weight,q)) return false; }
        else if(!SlerpQuaternion(dst.rotation,sample.rotation,weight,q)) return false;
        std::memcpy(dst.rotation,q,sizeof(q)); return true;
    }
    // Blend a virtual group's local bones into the root-model pose.
    template <typename Skeleton, typename Pose, typename Weights>
    inline bool SlerpBones(const Skeleton &local,const Skeleton *root,const std::vector<int> &boneMap,
                           const Weights &boneWeights,const std::vector<Pose> &sampled,
                           float weight,bool delta,bool post,std::vector<Pose> &pose)
    {
        if (sampled.size()>boneMap.size() || sampled.size()>boneWeights.size()) return false;
        for (size_t i=0;i<sampled.size();++i)
        {
            const int bone=boneMap[i]; if (bone<0) continue;
            if (static_cast<size_t>(bone)>=pose.size() || i>=local.bones.size() ||
                (root && static_cast<size_t>(bone)>=root->bones.size())) return false;
            const float w=weight*boneWeights[i]; if (w<=0) continue;
            int flags=0; if (!(root ? root->bones[bone] : local.bones[i]).ReadFlags(flags)) return false;
            const bool fixed=(flags & 0x00100000)!=0;
            if (!SlerpBone(pose[bone],sampled[i],w,delta,post,fixed)) return false;
        }
        return true;
    }
}
#endif
