#include "../../game_shared/studio_sequence_transition.h"
#include <cassert>
#include <cmath>
#include <limits>

static bool Rate(int sequence, float &rate, bool &loop)
{ rate=sequence==1 ? 2.0f : 1.0f; loop=sequence==1; return sequence>=0; }
static bool Near(float a,float b) { return std::fabs(a-b)<0.0001f; }
int main()
{
    StudioSequenceTransition t; StudioModelAnimationLayer layers[STUDIO_MODEL_MAX_LAYERS];
    t.Update(1,0.9f,1.0f,1.0f,false,0);
    assert(t.Append(layers,16,1.0f,Rate)==0);
    t.Update(2,0.0f,1.0f,1.1f,false,0.4f);
    assert(t.Append(layers,16,1.2f,Rate)==1);
    assert(layers[0].sequence==1 && Near(layers[0].cycle,0.3f) && Near(layers[0].weight,0.5f));
    t.Update(3,0.4f,1.0f,1.2f,false,0.4f);
    assert(t.Append(layers,16,1.2f,Rate)==2);
    assert(layers[0].sequence==2 && layers[1].sequence==1);
    // Historical reads do not modify current state and never extrapolate a future sample backwards.
    assert(t.Append(layers,16,0.9f,Rate)==0 && t.CurrentSequence()==3);
    t.Update(3,0.0f,1.0f,1.3f,true,0.0f);
    assert(t.Append(layers,16,1.3f,Rate)==0);
    t.Update(3,0.2f,1.0f,1.4f,true,0.3f);
    assert(t.Append(layers,16,1.4f,Rate)==1 && layers[0].sequence==3);
    t.Update(4,0,1,1.0f,false,0.3f); // clock rewind resets history
    assert(t.Append(layers,16,1.0f,Rate)==0 && t.CurrentSequence()==4);
    t.Update(5,0,1,std::numeric_limits<float>::quiet_NaN(),false,0.3f);
    assert(t.CurrentSequence()==-1);
    t.Update(0,0,1,2.0f,false,0);
    for(int i=1;i<=12;++i) t.Update(i,0,1,2.0f+i*0.01f,false,10.0f);
    assert(t.Append(layers,16,2.12f,Rate)==StudioSequenceTransition::MaxPrevious);
    assert(t.Append(layers,2,2.12f,Rate)==2);
    t.Reset();
    assert(t.CurrentSequence()==-1 && t.Append(layers,16,2.12f,Rate)==0);
}
