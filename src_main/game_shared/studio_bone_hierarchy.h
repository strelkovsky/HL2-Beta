// Parent-first construction of studio bone chains, shared by pose and IK.
#ifndef GAME_SHARED_STUDIO_BONE_HIERARCHY_H
#define GAME_SHARED_STUDIO_BONE_HIERARCHY_H
#include <cstddef>
#include <climits>

namespace StudioBoneHierarchy
{
    // ready and path each have count entries. Previously built ancestors are
    // reused; malformed parents or cycles fail before any new bone is built.
    template <typename Parent, typename Build>
    inline bool BuildChain(size_t count,int target,unsigned char *ready,int *path,Parent parent,Build build)
    {
        if (!count || count>INT_MAX || !ready || !path) return false;
        size_t depth=0; int bone=target;
        while (bone!=-1)
        {
            if (bone<0 || static_cast<size_t>(bone)>=count || depth>=count) return false;
            if (ready[bone]) break;
            path[depth++]=bone; bone=parent(bone);
        }
        while (depth)
        {
            const int current=path[--depth], ancestor=parent(current);
            if (!build(current,ancestor)) return false;
            ready[current]=1;
        }
        return true;
    }
}
#endif
