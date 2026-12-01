// Client event windows for MDL 44 sequences, following SE2007 DoAnimationEvents.
#ifndef GAME_SHARED_STUDIO44_CLIENT_EVENTS_H
#define GAME_SHARED_STUDIO44_CLIENT_EVENTS_H
#include <cmath>
namespace Studio44ClientEvents
{
    struct Window { float previous, current; bool wrapped; };
    inline bool Prepare(float previous,float current,bool restarted,Window &out)
    {
        if(!std::isfinite(previous) || !std::isfinite(current)) return false;
        if(restarted) { previous=-0.01f; current=0.0f; }
        if(current==previous) return false;
        bool wrapped=false;
        if(current<=previous) { if(previous-current<=0.5f) return false; wrapped=true; }
        Window value={previous,current,wrapped}; out=value; return true;
    }
    inline bool Matches(const Window &window,float cycle,int pass)
    {
        if(!std::isfinite(cycle)) return false;
        if(window.wrapped) return pass==0 ? cycle>window.previous : pass==1 && cycle>-0.01f && cycle<=window.current;
        return pass==0 && cycle>window.previous && cycle<=window.current;
    }
    // Named events require SE2007's event registry and must not be interpreted
    // as numeric legacy events even when their disk ID is >= 5000.
    inline bool IsLegacyClientEvent(int type,int event)
    { return !(type & (1<<10)) && event>=5000; }
}
#endif
