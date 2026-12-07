#include "../../game_shared/studio_bone_sequence.h"
#include "../../game_shared/studio_bone_ik.h"
#include <cassert>
#include <cmath>

int main()
{
    float cycle=0,weight=0;
    assert(StudioBoneSequence::LayerTiming(0,.5f,.5f,1,.25f,.6f,0,true,false,false,false,false,cycle,weight));
    assert(std::fabs(cycle-.25f)<1e-6f && std::fabs(weight-.3f)<1e-6f);
    // The old STUDIO_WEIGHT bit controls ramping; SE2007 layers always ramp.
    assert(StudioBoneSequence::LayerTiming(0,.5f,.5f,1,.25f,.6f,0,false,true,false,false,false,cycle,weight));
    assert(std::fabs(weight-.6f)<1e-6f);
    assert(StudioBoneSequence::LayerTiming(0,.5f,.5f,1,.75f,.5f,0,true,false,true,false,false,cycle,weight));
    assert(std::fabs(weight-(1.0f/3.0f))<1e-6f);
    assert(StudioBoneSequence::LayerTiming(-1,0,0,1,.4f,.3f,-.5f,true,false,false,true,true,cycle,weight));
    assert(std::fabs(cycle-.4f)<1e-6f && std::fabs(weight-.5f)<1e-6f);
    assert(StudioBoneSequence::LayerTiming(0,.5f,.5f,1,1,.8f,0,true,false,false,false,false,cycle,weight) && weight==0);
    const float descending[3]={90,0,-90};
    int index=-1; float part=-1;
    assert(StudioBoneSequence::PoseAxis(3,-90,90,0,-90,90,.25f,true,[&](int i){return descending[i];},index,part));
    assert(index==1 && std::fabs(part-.5f)<1e-6f);
    assert(StudioBoneSequence::PoseAxis(3,-90,90,0,-90,90,.25f,false,[&](int){return 0.0f;},index,part));
    assert(index==0 && std::fabs(part-.5f)<1e-6f);
    index=9; part=9;
    assert(!StudioBoneSequence::PoseAxis(3,0,0,0,0,1,.5f,false,[&](int){return 0.0f;},index,part));
    assert(index==9 && part==9);
    float along=7,height=7;
    assert(StudioBoneIK::JointCoordinates(1,1,1,true,along,height));
    assert(std::fabs(along-.5f)<1e-6f && std::fabs(height-std::sqrt(.75f))<1e-6f);
    assert(StudioBoneIK::JointCoordinates(1,2,1.2f,false,along,height) && along<0);
    assert(!StudioBoneIK::JointCoordinates(1,2,1.2f,true,along,height));
    assert(!StudioBoneIK::JointCoordinates(1,1,0,false,along,height));
    float wrapped=0,sample=0,envelope=0; bool latch=false;
    assert(StudioBoneIK::RulePhase(.8f,.9f,1.1f,1.2f,.05f,wrapped,sample,envelope,latch));
    assert(std::fabs(wrapped-1.05f)<1e-6f && envelope==1 && latch);
    assert(StudioBoneIK::RulePhase(.1f,.2f,.5f,.7f,0,wrapped,sample,envelope,latch));
    assert(sample==.1f && envelope==0 && !latch);
    assert(StudioBoneIK::RulePhase(.1f,.2f,.5f,.7f,.7f,wrapped,sample,envelope,latch));
    assert(envelope==0 && !latch);
    assert(!StudioBoneIK::RulePhase(.5f,.2f,.5f,.7f,.3f,wrapped,sample,envelope,latch));
    int calls=0;
    auto capture=[&]() { calls=calls*10+1; return true; };
    auto apply=[&]() { calls=calls*10+2; return true; };
    auto solve=[&]() { calls=calls*10+3; return true; };
    assert(StudioBoneIK::WithLocks(true,capture,apply,solve) && calls==123);
    calls=0; assert(StudioBoneIK::WithLocks(false,capture,apply,solve) && calls==2);
    calls=0; assert(!StudioBoneIK::WithLocks(true,[&](){calls=1;return false;},apply,solve) && calls==1);
    calls=0; assert(!StudioBoneIK::WithLocks(true,capture,[&](){calls=calls*10+2;return false;},solve) && calls==12);
}
