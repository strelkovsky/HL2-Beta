// Blend sequence IK rules in animation-layer order, following CIKContext.
#ifndef ENGINE_MDL44_IK_LAYERS_H
#define ENGINE_MDL44_IK_LAYERS_H
#include "mdl44_ik_targets.h"

namespace Mdl44IK
{
    // Match the ordinary non-local automatic layers already supported by pose sampling.
    inline bool AutomaticLayer(const Mdl44Sequence::Layer &layer,float cycle,float weight,float &childCycle,float &childWeight)
    {
        childWeight=0; childCycle=cycle;
        if (!layer.validTiming || (layer.flags & (0x1000|0x4000))) return false;
        if (layer.start==layer.end) { childWeight=weight; return true; }
        if (cycle<layer.start || cycle>=layer.end) return true;
        float amount=1;
        if(cycle<layer.peak && layer.start!=layer.peak) amount=(cycle-layer.start)/(layer.peak-layer.start);
        else if(cycle>layer.tail && layer.end!=layer.tail) amount=(layer.end-cycle)/(layer.end-layer.tail);
        if (!std::isfinite(amount) || amount<0 || amount>1) return false;
        if (layer.flags & 0x40) amount=amount*amount*(3-2*amount);
        if ((layer.flags & 0x80) && cycle>layer.tail)
        { float denom=1-weight+amount*weight; childWeight=denom>0 ? amount*weight/denom : 0; }
        else childWeight=(layer.flags & 0x200) ? amount : weight*amount;
        childCycle=(cycle-layer.start)/(layer.end-layer.start);
        return true;
    }

    inline bool AccumulateLayerTargets(const std::vector<Target> &rules, float layerWeight, std::vector<Target> &out)
    {
        if (!std::isfinite(layerWeight) || layerWeight<0 || layerWeight>1) return false;
        if (layerWeight==0) return true;
        for (size_t i=0;i<rules.size();++i)
        {
            const Target &rule=rules[i];
            if (rule.chain<0 || rule.slot<0 || !std::isfinite(rule.weight) || rule.weight<=0) continue;
            const float amount=(std::min)(1.0f,rule.weight)*layerWeight;
            if (amount>0.999f && rule.type!=Unlatch)
                for (size_t j=out.size();j>0;--j) if (out[j-1].chain==rule.chain) out.erase(out.begin()+j-1);
            if (rule.type==Release || rule.type==Unlatch)
            {
                for (size_t j=0;j<out.size();++j) if (out[j].chain==rule.chain && out[j].slot==rule.slot)
                {
                    out[j].latched=rule.latched>0 ? 0 : (std::min)(out[j].latched,1-rule.weight);
                    if (rule.type==Release) out[j].weight*=1-amount;
                }
                continue;
            }
            if (rule.type!=Ground) continue;
            Target *old=NULL;
            for (size_t j=0;j<out.size();++j) if (out[j].chain==rule.chain && out[j].slot==rule.slot) { old=&out[j]; break; }
            if (!old || layerWeight>=1.0f)
            {
                Target target=rule; target.weight=amount; target.latched*=layerWeight;
                if (old) *old=target; else out.push_back(target);
                continue;
            }
            const float w=layerWeight; float q[4];
            if (!Mdl44Pose::SlerpQuaternion(old->error.rotation,rule.error.rotation,w,q)) return false;
            for (int k=0;k<4;++k) old->error.rotation[k]=q[k];
            for (int k=0;k<3;++k) old->error.position[k]+=(rule.error.position[k]-old->error.position[k])*w;
            old->height+=(rule.height-old->height)*w; old->radius+=(rule.radius-old->radius)*w;
            old->floor+=(rule.floor-old->floor)*w; old->weight+=(rule.weight-old->weight)*w;
            old->latched=(std::min)(old->latched,rule.latched);
        }
        return true;
    }
}
#endif
