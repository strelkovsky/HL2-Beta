#include "../mdl44_ik_layers.h"
#include <cassert>
#include <cmath>
#include <cstdio>
static Mdl44IK::Target Rule(int type, int chain, int slot, float x, float weight=1) {
    Mdl44IK::Target r={}; r.type=type; r.chain=chain; r.slot=slot; r.weight=weight;
    r.latched=1; r.error.position[0]=x; r.error.rotation[3]=1; return r;
}
int main() {
    std::vector<Mdl44IK::Target> out, rules;
    rules.push_back(Rule(Mdl44IK::Ground,0,0,2));
    rules.push_back(Rule(Mdl44IK::Ground,1,1,3));
    assert(Mdl44IK::AccumulateLayerTargets(rules,1,out) && out.size()==2);
    rules.clear(); rules.push_back(Rule(Mdl44IK::Ground,0,0,6));
    assert(Mdl44IK::AccumulateLayerTargets(rules,0.5f,out));
    assert(out.size()==2 && std::fabs(out[0].error.position[0]-4)<0.0001f);
    StudioBoneTarget::GroundEstimate previous={},next={};
    previous.rotation[3]=next.rotation[3]=1; previous.latched=1; next.latched=0;
    previous.height=2; next.height=6; next.position[0]=4;
    StudioBoneTarget::GroundEstimate native=previous,legacy=previous;
    assert(StudioBoneTarget::Blend(native,next,.5f,true) && native.latched==0 && native.height==4 && native.position[0]==2);
    assert(StudioBoneTarget::Blend(legacy,next,.5f,false) && legacy.latched==.5f);
    next.rotation[3]=0; legacy.rotation[3]=0;
    const StudioBoneTarget::GroundEstimate invalid=legacy;
    assert(!StudioBoneTarget::Blend(legacy,next,.5f,false));
    assert(!std::memcmp(&legacy,&invalid,sizeof(invalid)));
    rules.clear(); rules.push_back(Rule(Mdl44IK::Release,0,0,0)); rules[0].latched=0;
    assert(Mdl44IK::AccumulateLayerTargets(rules,0.5f,out));
    assert(std::fabs(out[0].weight-0.5f)<0.0001f && out[0].latched==0);
    assert(Mdl44IK::AccumulateLayerTargets(rules,1,out));
    assert(out.size()==1 && out[0].chain==1);
    rules.clear(); rules.push_back(Rule(Mdl44IK::Ground,1,1,9));
    assert(Mdl44IK::AccumulateLayerTargets(rules,1,out));
    assert(out.size()==1 && out[0].error.position[0]==9);
    Mdl44Sequence::Layer layer={}; layer.validTiming=true; layer.start=0.1f; layer.peak=0.3f; layer.tail=0.7f; layer.end=0.9f;
    float cycle=0,weight=0;
    assert(Mdl44IK::AutomaticLayer(layer,0.2f,0.8f,cycle,weight));
    assert(std::fabs(cycle-0.125f)<0.0001f && std::fabs(weight-0.4f)<0.0001f);
    assert(Mdl44IK::AutomaticLayer(layer,0.95f,1,cycle,weight) && weight==0);
    layer.flags=0x40; assert(Mdl44IK::AutomaticLayer(layer,0.2f,0.8f,cycle,weight));
    assert(std::fabs(weight-0.4f)<0.0001f);
    std::puts("MDL 44 layered IK: blending, release and override passed");
}
