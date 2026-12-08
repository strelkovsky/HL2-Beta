// Collect the IK rules selected by a sequence's pose-parameter blend grid.
#ifndef ENGINE_MDL44_IK_TARGETS_H
#define ENGINE_MDL44_IK_TARGETS_H
#include <string>
#include "mdl44_ik_mapping.h"
#include "mdl44_blend.h"
#include <algorithm>

namespace Mdl44IK
{
    struct Target
    {
        int type, chain, bone, slot;
        float weight, height, radius, floor, drop, top, release, latched;
        ErrorPose error;
        std::string attachment;
    };

    // SE2007 Studio_IKSequenceError blends the same rule across the four
    // selected animation clips, including phase wrap and ground-rule grace.
    // This does not trace the world or preserve contacts between frames.
    inline bool CollectSequenceTargets(const unsigned char *mdl,size_t mdlSize,const unsigned char *ani,size_t aniSize,
        const StudioVirtual::Group &group,const Mdl44Sequence::Sequence &sequence,
        const Mdl44Blend::Weights &weights,float cycle,std::vector<Target> &out)
    {
        if (!std::isfinite(cycle) || sequence.ikRuleCount<0 || sequence.ikRuleCount>256) return false;
        if (weights.animation[0]>=sequence.animations.size() ||
            sequence.animations[weights.animation[0]]>=group.animations.clips.size()) return false;
        const Mdl44Animation::Descriptor &firstClip=group.animations.clips[sequence.animations[weights.animation[0]]];
        if (sequence.flags & 1) { cycle=cycle-std::floor(cycle); }
        else cycle=(std::max)(0.0f,(std::min)(0.9999f,cycle));
        std::vector<Rule> clipRules[4]; const Mdl44Animation::Descriptor *clips[4]={};
        float totalWeight=0;
        for (int i=0;i<4;++i)
        {
            if (!std::isfinite(weights.weight[i]) || weights.weight[i]<0) return false;
            if (weights.weight[i]==0) continue;
            if (weights.animation[i]>=sequence.animations.size()) return false;
            const size_t clipIndex=sequence.animations[weights.animation[i]];
            if (clipIndex>=group.animations.clips.size()) return false;
            clips[i]=&group.animations.clips[clipIndex];
            if (!ParseRules(mdl,mdlSize,ani,aniSize,*clips[i],clipRules[i]) ||
                clipRules[i].size()<static_cast<size_t>(sequence.ikRuleCount)) return false;
            totalWeight+=weights.weight[i];
        }
        if (!std::isfinite(totalWeight) || std::fabs(totalWeight-1.0f)>0.001f) return false;
        std::vector<Target> result;
        for (int r=0;r<sequence.ikRuleCount;++r)
        {
            Rule phase={}; bool haveRule=false; Rule reference={};
            for (int i=0;i<4;++i) if (clips[i])
            {
                Rule mapped;
                if (!MapRule(group,clipRules[i][r],mapped)) return false;
                float shift=0;
                if (!haveRule) { reference=mapped; haveRule=true; }
                else
                {
                    if (mapped.type!=reference.type || mapped.chain!=reference.chain || mapped.slot!=reference.slot ||
                        mapped.bone!=reference.bone || mapped.attachment!=reference.attachment) return false;
                    if (mapped.start-reference.start>0.5f) shift=-1;
                    else if (mapped.start-reference.start< -0.5f) shift=1;
                }
                phase.start+=(mapped.start+shift)*weights.weight[i]; phase.peak+=(mapped.peak+shift)*weights.weight[i];
                phase.tail+=(mapped.tail+shift)*weights.weight[i]; phase.end+=(mapped.end+shift)*weights.weight[i];
            }
            if (!haveRule) return false;
            if (phase.start>1) { phase.start-=1; phase.peak-=1; phase.tail-=1; phase.end-=1; }
            else if (phase.start<0) { phase.start+=1; phase.peak+=1; phase.tail+=1; phase.end+=1; }
            int unusedFrame; float unusedFraction,weight;
            if (!RuleFrame(phase,1,cycle,unusedFrame,unusedFraction,weight)) return false;
            float sampleCycle=cycle;
            if (weight<=0.001f)
            {
                if ((firstClip.flags&1) && reference.type==Ground && phase.end-phase.start>0.75f)
                { weight=0.001f; sampleCycle=phase.end-0.001f; }
                else continue;
            }
            Target target={}; target.type=reference.type; target.chain=reference.chain; target.bone=reference.bone;
            target.slot=reference.slot; target.attachment=reference.attachment; target.weight=weight;
            float errorWeight=0; bool hasQuaternion=false;
            for (int i=0;i<4;++i) if (clips[i])
            {
                const Rule &rule=clipRules[i][r]; const float w=weights.weight[i];
                target.height+=rule.height*w; target.radius+=rule.radius*w; target.floor+=rule.floor*w;
                target.drop+=rule.drop*w; target.top+=rule.top*w;
                float wrapped,ignoredSample,ignoredWeight; bool latch;
                if (!StudioBoneIK::RulePhase(phase.start,phase.peak,phase.tail,phase.end,sampleCycle,
                                             wrapped,ignoredSample,ignoredWeight,latch)) return false;
                target.latched=latch ? weight : 0;
                if (wrapped>phase.tail && wrapped<phase.end) target.release+=(wrapped-phase.tail)/(phase.end-phase.tail)*w;
                if (rule.type==Self || rule.type==World || rule.type==Ground || rule.type==Attachment)
                {
                    int frame; float fraction,localWeight; ErrorPose sample;
                    if (!RuleFrame(rule,clips[i]->frames,sampleCycle,frame,fraction,localWeight)) return false;
                    if (rule.type!=Ground && localWeight<0.0001f) continue;
                    if (!SampleError(mdl,mdlSize,ani,aniSize,rule,frame,fraction,sample)) continue;
                    for(int j=0;j<3;++j) target.error.position[j]+=sample.position[j]*w;
                    float sign=1;
                    if (hasQuaternion) { float dot=0; for(int j=0;j<4;++j) dot+=target.error.rotation[j]*sample.rotation[j]; if(dot<0) sign=-1; }
                    for(int j=0;j<4;++j) target.error.rotation[j]+=sample.rotation[j]*w*sign;
                    hasQuaternion=true; errorWeight+=w;
                }
                else errorWeight+=w;
            }
            if (errorWeight<=0.0001f) continue;
            if (hasQuaternion)
            {
                for(int j=0;j<3;++j) target.error.position[j]/=errorWeight;
                if (!Mdl44Pose::Normalize(target.error.rotation)) return false;
            }
            else target.error.rotation[3]=1;
            result.push_back(target);
        }
        out.swap(result); return true;
    }
}
#endif
