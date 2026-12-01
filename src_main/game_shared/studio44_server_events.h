// Server-side event selection for the v44 sequence adapter.
#ifndef GAME_SHARED_STUDIO44_SERVER_EVENTS_H
#define GAME_SHARED_STUDIO44_SERVER_EVENTS_H
#include "studio44_client_events.h"
#include <cmath>

namespace Studio44ServerEvents
{
    enum Kind { Ignore, Legacy, Named };

    inline bool Matches(float cycle, float start, float end, bool looping)
    {
        if (!std::isfinite(cycle) || !std::isfinite(start) || !std::isfinite(end)) return false;
        if (looping && end < start) return cycle >= start || cycle < end;
        return cycle >= start && cycle < end;
    }

    inline Kind Classify(int type, int event, const char *name)
    {
        const int server = 1 << 0, client = 1 << 4, named = 1 << 10;
        if (!(type & named)) return type == 0 && event >= 0 && event < 5000 ? Legacy : Ignore;
        if (!name || !*name || ((type & client) && !(type & server))) return Ignore;
        // On disk named events often have no registry-assigned type flags.
        // Exclude the known client-only names before invoking server handlers.
        if (Studio44ClientEvents::Resolve(type, event, name) != Studio44ClientEvents::InvalidEvent ||
            Studio44ClientEvents::SameName(name, "AE_CLIENT_EFFECT_ATTACH") ||
            Studio44ClientEvents::SameName(name, "AE_CL_CREATE_PARTICLE_EFFECT")) return Ignore;
        const char prefix[] = "AE_CL_";
        int i = 0;
        while (prefix[i] && name[i] &&
               std::tolower(static_cast<unsigned char>(name[i])) == std::tolower(static_cast<unsigned char>(prefix[i]))) ++i;
        return !prefix[i] ? Ignore : Named;
    }
}
#endif
