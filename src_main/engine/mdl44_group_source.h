// MDL sources for root and included animation groups. Root data belongs to the
// model cache; included data and optional ANI blocks are owned here.
#ifndef ENGINE_MDL44_GROUP_SOURCE_H
#define ENGINE_MDL44_GROUP_SOURCE_H
#include "mdl44_virtual.h"
#include "mdl44_blend_pose.h"

struct Mdl44GroupSource
{
    bool attempted, valid;
    std::vector<unsigned char> mdl, ani;
    const unsigned char *rootData;
    size_t rootSize;
    Mdl44GroupSource() : attempted(false), valid(false), rootData(NULL), rootSize(0) {}
    const unsigned char *Data() const { return rootData ? rootData : (mdl.empty() ? NULL : mdl.data()); }
    size_t Size() const { return rootData ? rootSize : mdl.size(); }

    // The returned view borrows the model, ANI, group and pose arrays.
    Mdl44Pose::Source PoseSource(const Mdl44Virtual::Group &group, const std::vector<float> &local) const
    {
        Mdl44Pose::Source source={Data(),ani.empty()?NULL:ani.data(),Size(),ani.size(),
            &group.skeleton,&group.animations,&group.sequences,&group.masterBone,
            local.empty()?NULL:local.data(),local.size(),&Mdl44Blend::SampleGrid,&group.poseDescriptions};
        return source;
    }
};
#endif
