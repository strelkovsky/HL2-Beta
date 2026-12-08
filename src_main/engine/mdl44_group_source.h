// MDL sources for root and included animation groups. Root data is shared with
// the model cache; included data and ANI files can share cache buffers.
#ifndef ENGINE_MDL44_GROUP_SOURCE_H
#define ENGINE_MDL44_GROUP_SOURCE_H
#include "studio_virtual_model.h"
#include "mdl44_blend_pose.h"
#include "studio_model_buffer.h"
#include <memory>

struct Mdl44GroupSource
{
    bool attempted, valid;
    std::shared_ptr<const StudioModelBuffer> buffer;
    std::shared_ptr<const std::vector<unsigned char> > animationBuffer;
    std::unordered_map<size_t,std::vector<Mdl44Animation::LocalPose> > staticPoseCache;
    std::unordered_map<size_t,Mdl44Blend::Grid> blendGridCache;
    Mdl44GroupSource() : attempted(false), valid(false) {}
    const unsigned char *Data() const { return buffer ? buffer->Data() : NULL; }
    size_t Size() const { return buffer ? buffer->Size() : 0; }
    const unsigned char *AnimationData() const
    { return animationBuffer && !animationBuffer->empty() ? animationBuffer->data() : NULL; }
    size_t AnimationSize() const { return animationBuffer ? animationBuffer->size() : 0; }

    // The returned view borrows the model, ANI, group and pose arrays.
    Mdl44Pose::Source PoseSource(const StudioVirtual::Group &group, const std::vector<float> &local)
    {
        Mdl44Pose::Source source={Data(),AnimationData(),Size(),AnimationSize(),
            &group.skeleton.bones,&group.animations,&group.sequences,&group.masterBone,
            local.empty()?NULL:local.data(),local.size(),&Mdl44Blend::SampleGrid,&group.poseDescriptions};
        source.staticPoseCache=&staticPoseCache; source.blendGridCache=&blendGridCache;
        return source;
    }
};
#endif
