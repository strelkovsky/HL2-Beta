// Per-entity SE2007 facial-weight smoothing; never advance twice per frame.
#ifndef STUDIO_FLEX_DELAY_H
#define STUDIO_FLEX_DELAY_H
#include "studio_model_render_info.h"
#include <cmath>
namespace StudioFlexDelay
{
    inline bool Update(StudioFlexDelayState &state, const float *current, unsigned int count)
    {
        if (!state.enabled || !current || !state.weights || count!=state.count ||
            !std::isfinite(state.frameTime) || state.frameTime<0) return false;
        for (unsigned int i=0;i<count;++i)
            if (!std::isfinite(current[i]) || !std::isfinite(state.weights[i])) return false;
        if (state.lastFrame==state.frame) return true;
        const float decay=state.frameTime==0 ? 1.0f : std::pow(0.8f,state.frameTime/0.033f);
        for (unsigned int i=0;i<count;++i)
            state.weights[i]=state.weights[i]*decay+current[i]*(1.0f-decay);
        state.lastFrame=state.frame;
        return true;
    }
}
#endif
