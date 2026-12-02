#ifndef STUDIO_MESH_LOD_H
#define STUDIO_MESH_LOD_H
#include <cmath>

namespace StudioMeshLod
{
    // SE2007 uses the pixel width of a unit-diameter sphere and excludes
    // a final negative switch point reserved for shadow rendering.
    inline bool Select(const float *switches, unsigned int count, float pixels, unsigned int &lod, float &metric)
    {
        if (!switches || !count || !std::isfinite(pixels) || pixels<0) return false;
        for (unsigned int i=0;i<count;++i) if (!std::isfinite(switches[i])) return false;
        const unsigned int visible=count-(switches[count-1]<0 ? 1u : 0u);
        if (!visible) return false;
        const float value=pixels!=0 ? 100.0f/pixels : 0.0f;
        if (!std::isfinite(value)) return false;
        unsigned int selected=0;
        while (selected+1<visible && switches[selected+1]<=value) ++selected;
        lod=selected; metric=value; return true;
    }
}
#endif
