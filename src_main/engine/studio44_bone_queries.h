#ifndef STUDIO44_BONE_QUERIES_H
#define STUDIO44_BONE_QUERIES_H
#include "mdl44_binding.h"
#include "studio_model_data.h"

// Queries use root-model bone indices and leave outputs untouched on failure.
namespace Studio44BoneQueries
{
    inline bool BoneToBone(const StudioModelData &data, int inputBone, int outputBone, float *matrix)
    {
        if (!matrix || !data.header) return false;
        Studio44::bone_t input,output; const char *name,*surface;
        if (!Studio44::Bone(data.bytes,data.length,*data.header,inputBone,input,name,surface) ||
            !Studio44::Bone(data.bytes,data.length,*data.header,outputBone,output,name,surface)) return false;
        Mdl44Binding::Matrix result;
        if (!Mdl44Binding::BoneToBoneMatrices(input.poseToBone,output.poseToBone,result)) return false;
        std::memcpy(matrix,result.m,sizeof(result.m)); return true;
    }
    inline bool Parent(const Mdl44Skeleton::Skeleton &skeleton, int bone, int &parent)
    {
        if (bone<0 || static_cast<size_t>(bone)>=skeleton.bones.size()) return false;
        const int value=skeleton.bones[bone].Parent();
        if (value < -1 || value==bone || (value>=0 && static_cast<size_t>(value)>=skeleton.bones.size())) return false;
        parent=value; return true;
    }
    inline bool BoneToBone(const Mdl44Skeleton::Skeleton &skeleton, int inputBone, int outputBone, float *matrix)
    {
        if (!matrix) return false;
        Mdl44Binding::Matrix result;
        if (!Mdl44Binding::BoneToBone(skeleton.bones,inputBone,outputBone,result)) return false;
        std::memcpy(matrix,result.m,sizeof(result.m)); return true;
    }
}
#endif
