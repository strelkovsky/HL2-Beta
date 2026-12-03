#ifndef STUDIO_MESH_PASS_H
#define STUDIO_MESH_PASS_H
#include "studio_mesh_collection.h"
namespace StudioMeshPass
{
    inline bool Matches(StudioMeshDrawPass pass, bool translucent)
    { return pass==STUDIO_MESH_ALL || (pass==STUDIO_MESH_TRANSLUCENT)==translucent; }
    inline unsigned int StageCount(StudioMeshDrawPass pass) { return pass==STUDIO_MESH_ALL ? 2 : 1; }
    inline StudioMeshDrawPass Stage(StudioMeshDrawPass pass, unsigned int stage)
    { return pass==STUDIO_MESH_ALL ? (stage==0 ? STUDIO_MESH_OPAQUE : STUDIO_MESH_TRANSLUCENT) : pass; }
    // An empty pass is handled if a model exists but none of its materials
    // belong to that pass. An attempted draw that fails remains a failure.
    inline bool Handled(bool present, bool attempted, bool drawn)
    { return drawn || (present && !attempted); }
}
#endif
