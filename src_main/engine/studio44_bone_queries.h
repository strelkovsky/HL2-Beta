#ifndef STUDIO44_BONE_QUERIES_H
#define STUDIO44_BONE_QUERIES_H
#include "mdl44_binding.h"

// Queries use root-model bone indices and leave outputs untouched on failure.
namespace Studio44BoneQueries
{
    inline bool Parent(const Mdl44Skeleton::Skeleton &skeleton, int bone, int &parent)
    {
        if (bone<0 || static_cast<size_t>(bone)>=skeleton.bones.size()) return false;
        const int value=skeleton.bones[bone].parent;
        if (value < -1 || value==bone || (value>=0 && static_cast<size_t>(value)>=skeleton.bones.size())) return false;
        parent=value; return true;
    }
    inline bool BoneToBone(const Mdl44Skeleton::Skeleton &skeleton, int inputBone, int outputBone, float *matrix)
    {
        if (!matrix) return false;
        Mdl44Binding::Matrix result;
        if (!Mdl44Binding::BoneToBone(skeleton,inputBone,outputBone,result)) return false;
        std::memcpy(matrix,result.m,sizeof(result.m)); return true;
    }
}
#endif
