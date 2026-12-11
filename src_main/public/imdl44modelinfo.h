// Experimental MDL 44 metadata. Indices belong only to this interface and
// must not be passed to the legacy studiohdr_t APIs.
#ifndef IMDL44MODELINFO_H
#define IMDL44MODELINFO_H
#include "studio.h"
#include "studio_model_render_info.h"
struct model_t;
struct Studio44ActivitySequence { int sequence, weight; };
struct Studio44GroundIKTarget
{
    int bones[3], slot;
    float weight, latched, height, radius, floor;
    float errorPosition[3], errorRotation[4];
};
#define MDL44_MODEL_INFO_VERSION "Mdl44ModelInfo045"
#define MDL44_MODEL_INFO_V044 "Mdl44ModelInfo044"
#define MDL44_MODEL_INFO_V043 "Mdl44ModelInfo043"
#define MDL44_MODEL_INFO_V042 "Mdl44ModelInfo042"
#define MDL44_MODEL_INFO_V041 "Mdl44ModelInfo041"
#define MDL44_MODEL_INFO_V040 "Mdl44ModelInfo040"
#define MDL44_MODEL_INFO_V039 "Mdl44ModelInfo039"
#define MDL44_MODEL_INFO_V038 "Mdl44ModelInfo038"
#define MDL44_MODEL_INFO_PREVIOUS_VERSION "Mdl44ModelInfo037"
#define MDL44_MODEL_INFO_LEGACY_VERSION "Mdl44ModelInfo036"
#define MDL44_MODEL_INFO_OLDEST_VERSION "Mdl44ModelInfo035"
#define MDL44_MODEL_INFO_COMPAT_VERSION "Mdl44ModelInfo034"
class IMdl44ModelInfo
{
public:
    virtual bool HasModel(const model_t *model) const = 0;
    // Copies the validated v44 on-disk header, not a legacy v37 header.
    virtual bool GetStudioHeader(const model_t *model, StudioFormat::Header &out) const = 0;
    // The returned name remains valid only until the model is unloaded.
    virtual const char *OriginalName(const model_t *model) const = 0;
    virtual int SequenceCount(const model_t *model) const = 0;
    virtual int FindSequence(const model_t *model, const char *name) const = 0;
    virtual int FindActivity(const model_t *model, const char *activity) const = 0;
    // Returns the number of matches; writes up to capacity in virtual-sequence order.
    virtual int ActivitySequences(const model_t *model, const char *activity, Studio44ActivitySequence *out, unsigned int capacity) const = 0;
    virtual const char *SequenceName(const model_t *model, int sequence) const = 0;
    // Name is owned by the model cache and is valid until unload/reload.
    virtual const char *SequenceActivityName(const model_t *model, int sequence) const = 0;
    // Returns the signed activity weight from the virtual sequence group.
    virtual bool SequenceActivityWeight(const model_t *model, int sequence, int &weight) const = 0;
    // SequenceInfo uses default pose values; SequenceInfoForPose uses the supplied pose.
    virtual bool SequenceInfo(const model_t *model, int sequence, int &flags, float &duration) const = 0;
    virtual bool SequenceFadeOutTime(const model_t *model, int sequence, float &seconds) const = 0;
    // Sequence-local bounds, including virtual sequences from included models.
    virtual bool SequenceBounds(const model_t *model, int sequence, float *mins, float *maxs) const = 0;
    // Node IDs refer to the combined virtual model; zero means no node.
    virtual bool SequenceNodes(const model_t *model, int sequence, int &entry, int &exit, int &flags, float &exitPhase) const = 0;
    virtual int FindTransitionSequence(const model_t *model, int current, int goal, int &direction) const = 0;
    virtual int PoseParameterCount(const model_t *model) const = 0;
    virtual bool PoseParameter(const model_t *model, int index, const char *&name, float &start, float &end, float &loop) const = 0;
    virtual bool SequenceUsesPoseParameter(const model_t *model, int sequence, int parameter) const = 0;
    virtual bool SequenceInfoForPose(const model_t *model, int sequence, const float *pose, unsigned int count, int &flags, float &duration) const = 0;
    virtual bool SequenceMovement(const model_t *model, int sequence, const float *pose, unsigned int count, float from, float to, float *delta, float &yaw) const = 0;
    virtual bool SequenceVelocity(const model_t *model, int sequence, const float *pose, unsigned int count, float cycle, float *velocity) const = 0;
    virtual bool SequenceDistanceCycle(const model_t *model, int sequence, const float *pose, unsigned int count, float distance, float &cycle) const = 0;
    virtual int SequenceEventCount(const model_t *model, int sequence) const = 0;
    virtual bool SequenceEvent(const model_t *model, int sequence, int index, float &cycle, int &event, int &type, const char *&options, const char *&name) const = 0;
    // Description names are cache-owned and expire on model unload/reload.
    virtual bool FlexDescription(const model_t *model, int index, const char *&name) const = 0;
    virtual int FlexControllerCount(const model_t *model) const = 0;
    virtual bool FlexController(const model_t *model, int index, const char *&name, const char *&type, float &minimum, float &maximum) const = 0;
    virtual int BodyGroupCount(const model_t *model) const = 0;
    // Name is owned by the model cache and is valid until unload/reload.
    virtual bool BodyGroup(const model_t *model, int index, const char *&name, int &modelCount, int &base) const = 0;
    virtual int HitboxSetCount(const model_t *model) const = 0;
    // The name is valid until the model is unloaded or reloaded.
    virtual bool HitboxSet(const model_t *model, int index, const char *&name, int &boxCount) const = 0;
    virtual bool Hitbox(const model_t *model, int set, int index, StudioFormat::hitbox_t &box, const char *&name) const = 0;
    virtual int FindBone(const model_t *model, const char *name) const = 0;
    virtual bool PhysicsBone(const model_t *model, int bone, int &physicsBone) const = 0;
    // Surface name belongs to the model cache and expires on unload.
    virtual bool BoneCollisionInfo(const model_t *model, int bone, int &contents, const char *&surfaceProperty) const = 0;
    // Model-space bone transform using the same pose as attachments.
    virtual bool BoneTransform(const model_t *model, int bone, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrix3x4) const = 0;
    virtual bool BoneTransforms(const model_t *model, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrices, unsigned int capacity, unsigned int &count) const = 0;
    virtual int FindAttachment(const model_t *model, const char *name) const = 0;
    // Model-space attachment transform with the supported base pose and overlays.
    virtual bool AttachmentTransform(const model_t *model, int attachment, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrix3x4) const = 0;
    // Unanimated bone-local attachment matrix; attachment is zero-based.
    virtual bool AttachmentLocalTransform(const model_t *model, int attachment, float *matrix3x4) const = 0;
    // Bind-pose attachment position expressed in another bone's local space.
    virtual bool AttachmentPositionInBoneSpace(const model_t *model, int attachment, int bone, float *position) const = 0;
    // Header surface name belongs to the model cache until unload/reload.
    virtual bool SurfaceProperty(const model_t *model, const char *&name) const = 0;
    virtual bool BoneController(const model_t *model, int index, StudioFormat::bonecontroller_t &out) const = 0;
    // Counts virtual animations, including included models. A sole clip can be static.
    virtual bool AnimationSummary(const model_t *model, int &count, bool &singleFrame) const = 0;
    // Position/quaternion arrays contain root-model local poses, including layers.
    virtual bool LocalBonePoses(const model_t *model, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *positions, float *rotations, unsigned int capacity, unsigned int &count) const = 0;
    // Returns the number of virtual matches; writes zero-based indices up to capacity.
    virtual int FindMatchingAttachments(const model_t *model, const char *substring, int *out, unsigned int capacity) const = 0;
    // Number of attachments in the merged virtual model.
    virtual int AttachmentCount(const model_t *model) const = 0;
    virtual int AttachmentFlags(const model_t *model, int attachment) const = 0;
    // Bone indices refer to the root model skeleton. A parent of -1 is the root.
    virtual bool BoneParent(const model_t *model, int bone, int &parent) const = 0;
    // Bind-pose transform from input bone space into output bone space.
    virtual bool BoneToBoneTransform(const model_t *model, int inputBone, int outputBone, float *matrix3x4) const = 0;
    // Root-skeleton bone used by an attachment in the merged virtual model.
    virtual bool AttachmentBone(const model_t *model, int attachment, int &bone) const = 0;
    // Returns the number of active ground targets, or -1 on invalid data.
    virtual int GroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
                                Studio44GroundIKTarget *out, unsigned int capacity) const = 0;
    virtual int LayeredGroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
        const Studio44Layer *layers, unsigned int layerCount, Studio44GroundIKTarget *out, unsigned int capacity) const = 0;
    // Direction is in the first chain bone's local coordinates; zero means unspecified.
    virtual bool ChainKneeDirection(const model_t *model, const int bones[3], float direction[3]) const = 0;
    // Eyeballs are in body-part, submodel, eye order, as in SE2007.
    virtual int EyeballCount(const model_t *model) const = 0;
    virtual bool Eyeball(const model_t *model, int index, int &bone, float origin[3]) const = 0;
    virtual bool SequenceFadeInTime(const model_t *model, int sequence, float &seconds) const = 0;
    virtual bool SequenceTransitionTime(const model_t *model, int previous, int next, float &seconds) const = 0;
    // Name is owned by the model cache and is valid until unload/reload.
    virtual bool BoneName(const model_t *model, int bone, const char *&name) const = 0;
};
#endif
