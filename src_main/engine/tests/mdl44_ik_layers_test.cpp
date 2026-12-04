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
    rules.clear(); rules.push_back(Rule(Mdl44IK::Release,0,0,0)); rules[0].latched=0;
    assert(Mdl44IK::AccumulateLayerTargets(rules,0.5f,out));
    assert(std::fabs(out[0].weight-0.5f)<0.0001f && out[0].latched==0);
    assert(Mdl44IK::AccumulateLayerTargets(rules,1,out));
    assert(out.size()==1 && out[0].chain==1);
    rules.clear(); rules.push_back(Rule(Mdl44IK::Ground,1,1,9));
    assert(Mdl44IK::AccumulateLayerTargets(rules,1,out));
    assert(out.size()==1 && out[0].error.position[0]==9);
    std::puts("MDL 44 layered IK: blending, release and override passed");
}
