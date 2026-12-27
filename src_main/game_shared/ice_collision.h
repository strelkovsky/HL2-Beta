#pragma once
#include "particle_collision.h"

// A sculpture is paged so neither the edict count nor one entity's delta
// packet grows with the length of the bridge. Positions are page-local.
enum { ICE_PAGE = 25, ICE_RADIUS = 8 };

inline bool TraceIce( const Ray_t &ray, trace_t &tr, const Vector &origin, const Vector *points, int live )
{
    return TraceParticleBoxes( ray, tr, origin, points, live, ICE_PAGE, ICE_RADIUS );
}
