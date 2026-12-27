#pragma once
#include "collisionutils.h"
#include "coordsize.h"

// A sculpture is paged so neither the edict count nor one entity's delta
// packet grows with the length of the bridge. Positions are page-local.
enum { ICE_PAGE = 25, ICE_RADIUS = 8 };

inline bool TraceIce( const Ray_t &ray, trace_t &tr, const Vector &origin, const Vector *points, int live )
{
    Vector extent = ray.m_Extents + Vector( ICE_RADIUS, ICE_RADIUS, ICE_RADIUS );
    float best = 1.0f;
    for ( int i = 0; i < ICE_PAGE; ++i )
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
        tr.plane.dist = sign * center[axis] + ICE_RADIUS;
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
