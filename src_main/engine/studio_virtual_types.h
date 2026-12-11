// Runtime virtual-model mapping records shared by studio header queries.
#ifndef ENGINE_STUDIO_VIRTUAL_TYPES_H
#define ENGINE_STUDIO_VIRTUAL_TYPES_H
#include <string>
#include "mdl44_sequence.h"
#include "mdl44_blend.h"
#include "mdl44_ik.h"

namespace StudioVirtual
{
    struct Entry { size_t group, index; };
    struct Attachment { const char *name; int bone; bool valid; };
    struct SequenceInfo { int flags; float duration; bool hasDuration; };
    struct Group
    {
        std::string name;
        StudioFormat::BoneTable bones;
        Mdl44Animation::Animations animations;
        Mdl44Sequence::Data sequences;
        std::vector<int> boneMap, masterBone;
        std::vector<int> masterAttachment;
        std::shared_ptr<const StudioModelBuffer> sourceOwner;
        std::vector<Attachment> attachments;
        std::vector<Mdl44IK::Chain> ikChains;
        std::vector<int> masterIKChain;
        bool ikValid;
        std::vector<int> masterPose, masterNode;
        std::vector<Mdl44Blend::PoseParameter> poseDescriptions;
        std::vector<size_t> masterSequence, masterAnimation;
    };
}
#endif
