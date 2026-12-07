// Blend sequence IK rules in animation-layer order, following CIKContext.
#ifndef ENGINE_MDL44_IK_LAYERS_H
#define ENGINE_MDL44_IK_LAYERS_H
#include "mdl44_ik_targets.h"
#include "../game_shared/studio_bone_target.h"

namespace Mdl44IK
{
    inline bool AutomaticLayer(const Mdl44Sequence::Layer &layer,float cycle,float weight,float &childCycle,float &childWeight)
    { return Mdl44Sequence::LayerTiming(layer,cycle,weight,0,false,childCycle,childWeight); }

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
            StudioBoneTarget::GroundEstimate current={},next={};
            std::memcpy(current.position,old->error.position,sizeof(current.position));
            std::memcpy(current.rotation,old->error.rotation,sizeof(current.rotation));
            current.height=old->height; current.radius=old->radius; current.floor=old->floor; current.latched=old->latched;
            std::memcpy(next.position,rule.error.position,sizeof(next.position));
            std::memcpy(next.rotation,rule.error.rotation,sizeof(next.rotation));
            next.height=rule.height; next.radius=rule.radius; next.floor=rule.floor; next.latched=rule.latched;
            if (!StudioBoneTarget::Blend(current,next,layerWeight,true)) return false;
            std::memcpy(old->error.position,current.position,sizeof(current.position));
            std::memcpy(old->error.rotation,current.rotation,sizeof(current.rotation));
            old->height=current.height; old->radius=current.radius; old->floor=current.floor; old->latched=current.latched;
            old->weight+=(rule.weight-old->weight)*layerWeight;
        }
        return true;
    }
}
#endif
