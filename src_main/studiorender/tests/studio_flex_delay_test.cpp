// Standalone checks for frame-rate-independent facial delay.
#include "../../public/studio_flex_delay.h"
#include <cassert>
#include <cmath>

static float Simulate(int fps)
{
    float delayed=0, current=1;
    StudioFlexDelayState state={};
    state.weights=&delayed; state.count=1; state.lastFrame=-1;
    state.frameTime=1.0f/fps; state.enabled=true;
    for(int frame=0;frame<fps;++frame)
    {
        state.frame=frame;
        assert(StudioFlexDelay::Update(state,&current,1));
        const float once=delayed;
        assert(StudioFlexDelay::Update(state,&current,1));
        assert(delayed==once);
    }
    return delayed;
}
int main()
{
    const float expected=1.0f-std::exp(std::log(0.8f)/0.033f);
    assert(std::fabs(Simulate(30)-expected)<0.00001f);
    assert(std::fabs(Simulate(60)-expected)<0.00001f);
    assert(std::fabs(Simulate(144)-expected)<0.00001f);

    float delayed=0.25f, current=1.0f;
    StudioFlexDelayState state={};
    state.weights=&delayed; state.count=1; state.frame=0; state.lastFrame=-1;
    state.frameTime=0; state.enabled=true;
    assert(StudioFlexDelay::Update(state,&current,1) && delayed==0.25f);
    state.frame=1; state.frameTime=0.033f;
    assert(StudioFlexDelay::Update(state,&current,1));
    assert(std::fabs(delayed-0.4f)<0.00001f);
    state.frame=2; state.enabled=false;
    assert(!StudioFlexDelay::Update(state,&current,1));
    assert(std::fabs(delayed-0.4f)<0.00001f);
    state.enabled=true; state.frameTime=-1;
    assert(!StudioFlexDelay::Update(state,&current,1));
    assert(std::fabs(delayed-0.4f)<0.00001f);
    return 0;
}
