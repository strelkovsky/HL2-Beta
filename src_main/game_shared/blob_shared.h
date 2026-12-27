#pragma once
#include "particle_collision.h"

enum { BLOB_POINTS = 30, BLOB_BRAIN = 5 };
inline bool TraceBlob( const Ray_t &ray, unsigned int mask, trace_t &tr, const Vector &org, const Vector *points, int count )
{
    // Do not wedge a player inside the creature when it envelops them.
    if ( !(mask & CONTENTS_HITBOX) && !ray.m_IsRay ) return false;
    return count > 0 && count <= BLOB_POINTS &&
        TraceParticleBoxes( ray, tr, org, points, (1<<count)-1, count, 11 );
}
