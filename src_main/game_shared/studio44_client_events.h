// Client event windows for MDL 44 sequences, following SE2007 DoAnimationEvents.
#ifndef GAME_SHARED_STUDIO44_CLIENT_EVENTS_H
#define GAME_SHARED_STUDIO44_CLIENT_EVENTS_H
#include <cmath>
#include <cctype>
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
    inline bool IsLegacyClientEvent(int type,int event)
    { return !(type & (1<<10)) && event>=5000; }

    // Internal IDs: the IDs in a named MDL event are assigned by the runtime
    // registry and cannot be used directly from disk. Keep legacy IDs intact.
    enum NamedEvent
    {
        PlaySound = -10001, StopSound, MuzzleFlash, NpcMuzzleFlash,
        EnableBodygroup, DisableBodygroup, SetBodygroupValue
    };
    const int InvalidEvent = -1;

    inline bool SameName(const char *a, const char *b)
    {
        if (!a || !b) return false;
        while (*a && *b)
        {
            if (std::tolower(static_cast<unsigned char>(*a++)) !=
                std::tolower(static_cast<unsigned char>(*b++))) return false;
        }
        return *a == *b;
    }

    inline int Resolve(int type, int event, const char *name)
    {
        if (!(type & (1<<10)))
            return IsLegacyClientEvent(type, event) ? event : InvalidEvent;
        if (SameName(name, "AE_CL_PLAYSOUND")) return PlaySound;
        if (SameName(name, "AE_CL_STOPSOUND")) return StopSound;
        if (SameName(name, "AE_MUZZLEFLASH")) return MuzzleFlash;
        if (SameName(name, "AE_NPC_MUZZLEFLASH")) return NpcMuzzleFlash;
        if (SameName(name, "AE_CL_ENABLE_BODYGROUP")) return EnableBodygroup;
        if (SameName(name, "AE_CL_DISABLE_BODYGROUP")) return DisableBodygroup;
        if (SameName(name, "AE_CL_BODYGROUP_SET_VALUE")) return SetBodygroupValue;
        return InvalidEvent;
    }
}
#endif
