// Triangle index positions used by StudioRender decal projection.
// Strip winding matches SE2007 AddDecalToMesh; no vertex data is borrowed.
#ifndef STUDIO_DECAL_TRIANGLES_H
#define STUDIO_DECAL_TRIANGLES_H
#include <cstddef>
#include <limits>

namespace StudioDecalTriangles
{
    inline bool Count(size_t indexCount,bool triangleStrip,size_t &out)
    {
        if (!triangleStrip && indexCount%3) return false;
        out=triangleStrip ? (indexCount>=3 ? indexCount-2 : 0) : indexCount/3;
        return true;
    }
    inline bool Positions(size_t first,size_t indexCount,bool triangleStrip,size_t triangle,size_t (&out)[3])
    {
        size_t count=0;
        if (!Count(indexCount,triangleStrip,count) || triangle>=count ||
            first>(std::numeric_limits<size_t>::max)()-indexCount) return false;
        const size_t offset=triangleStrip ? triangle : triangle*3;
        size_t result[3]={first+offset,first+offset+1,first+offset+2};
        if (triangleStrip && !(triangle & 1)) { result[1]=first+offset+2; result[2]=first+offset+1; }
        out[0]=result[0]; out[1]=result[1]; out[2]=result[2]; return true;
    }
}
#endif
