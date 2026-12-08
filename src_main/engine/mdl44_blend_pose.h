// Bilinear pose sampling for MDL v44 sequence grids.
#ifndef ENGINE_MDL44_BLEND_POSE_H
#define ENGINE_MDL44_BLEND_POSE_H
#include "mdl44_blend.h"
#include "mdl44_pose.h"

namespace Mdl44Blend
{
    inline bool MixPoses(const std::vector<Mdl44Animation::LocalPose> &a,
                         const std::vector<Mdl44Animation::LocalPose> &b, float t, const Mdl44Pose::Source &source,
                         std::vector<Mdl44Animation::LocalPose> &out)
    {
        if (a.size()!=b.size() || !std::isfinite(t) || t<0 || t>1) return false;
        std::vector<Mdl44Animation::LocalPose> mixed=a;
        for (size_t i=0;i<a.size();++i)
        {
            if (!source.skeleton || i>=source.skeleton->bones.size()) return false;
            int flags=0;
            if (!source.skeleton->bones[i].ReadFlags(flags)) return false;
            if (source.masterSkeleton && source.masterBone && i<source.masterBone->size())
            {
                const int bone=(*source.masterBone)[i];
                if (bone>=0 && static_cast<size_t>(bone)<source.masterSkeleton->bones.size())
                    if (!source.masterSkeleton->bones[bone].ReadFlags(flags)) return false;
            }
            if (!StudioBoneBlend::BlendBone(mixed[i],b[i],t,(flags & 0x00100000)!=0)) return false;
        }
        out.swap(mixed); return true;
    }

    inline bool SampleGrid(const Mdl44Pose::Source &source, size_t sequence, float cycle,
                           const float *localParameters, size_t parameterCount,
                           std::vector<Mdl44Animation::LocalPose> &out)
    {
        if (!source.mdl || !source.skeleton || !source.animations || !source.sequences ||
            sequence>=source.sequences->sequences.size()) return false;
        const Mdl44Sequence::Sequence &seq=source.sequences->sequences[sequence];
        Grid parsed; const Grid *grid=NULL; Weights weights;
        if (source.blendGridCache)
        {
            auto found=source.blendGridCache->find(sequence);
            if (found==source.blendGridCache->end())
            {
                if (!ParseGrid(source.mdl,source.mdlSize,sequence,parsed)) return false;
                found=source.blendGridCache->emplace(sequence,std::move(parsed)).first;
            }
            grid=&found->second;
        }
        else { if (!ParseGrid(source.mdl,source.mdlSize,sequence,parsed)) return false; grid=&parsed; }
        if (!Calculate(*grid,localParameters,parameterCount,weights) ||
            seq.animations.size()!=static_cast<size_t>(grid->width)*static_cast<size_t>(grid->height)) return false;
        std::vector<Mdl44Animation::LocalPose> samples[4]; bool have[4]={false,false,false,false};
        for (int i=0;i<4;++i)
        {
            if (weights.weight[i]<=0) continue;
            if (weights.animation[i]>=seq.animations.size()) return false;
            unsigned int index=seq.animations[weights.animation[i]];
            if (index>=source.animations->clips.size()) return false;
            const Mdl44Animation::Descriptor &clip=source.animations->clips[index];
            if (bool(seq.flags & 4)!=bool(clip.flags & 4) || !Mdl44Pose::Sample(source,clip,cycle,samples[i])) return false;
            have[i]=true;
        }
        const float x=weights.weight[1]+weights.weight[3];
        const float y=weights.weight[2]+weights.weight[3];
        std::vector<Mdl44Animation::LocalPose> row0,row1,result;
        if (y<1)
        {
            if (x<=0) { if(!have[0]) return false; row0=samples[0]; }
            else if (x>=1) { if(!have[1]) return false; row0=samples[1]; }
            else if (!have[0] || !have[1] || !MixPoses(samples[0],samples[1],x,source,row0)) return false;
        }
        if (y>0)
        {
            if (x<=0) { if(!have[2]) return false; row1=samples[2]; }
            else if (x>=1) { if(!have[3]) return false; row1=samples[3]; }
            else if (!have[2] || !have[3] || !MixPoses(samples[2],samples[3],x,source,row1)) return false;
        }
        if (y<=0) result.swap(row0);
        else if (y>=1) result.swap(row1);
        else if (!MixPoses(row0,row1,y,source,result)) return false;
        out.swap(result); return true;
    }
}
#endif
