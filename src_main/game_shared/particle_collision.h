#pragma once
#include "collisionutils.h"
#include "coordsize.h"

inline bool TraceParticleBoxes( const Ray_t &ray, trace_t &tr, const Vector &origin, const Vector *points, int live, int count, float radius )
{
    Vector extent = ray.m_Extents + Vector( radius, radius, radius );
    float best = 1.0f;
    for ( int i = 0; i < count; ++i )
    {
        if ( !(live & (1 << i)) )
            continue;
        Vector center = origin + points[i];
        float f;
        int side;
        bool inside;
        if ( !IntersectRayWithBox( ray.m_Start, ray.m_Delta, center - extent, center + extent,
                                   DIST_EPSILON, f, side, inside ) )
            continue;
        if ( inside )
        {
            tr.startsolid = true;
            tr.allsolid = !ray.m_IsSwept;
            best = 0;
            break;
        }
        if ( side < 0 || side >= 6 || f >= best )
            continue;
        best = f;
        int axis = side % 3;
        float sign = side < 3 ? -1.0f : 1.0f;
        tr.plane.normal = vec3_origin;
        tr.plane.normal[axis] = sign;
        tr.plane.dist = sign * center[axis] + radius;
        tr.plane.type = axis;
    }
    if ( best >= 1 )
        return false;
    tr.fraction = best;
    tr.startpos = ray.m_Start + ray.m_StartOffset;
    tr.endpos = tr.startpos + ray.m_Delta * best;
    tr.contents = CONTENTS_SOLID;
    return true;
}
