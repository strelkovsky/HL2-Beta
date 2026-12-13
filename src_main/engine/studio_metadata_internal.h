// Internal representation while model queries migrate to studiohdr_t.
#ifndef ENGINE_STUDIO_METADATA_INTERNAL_H
#define ENGINE_STUDIO_METADATA_INTERNAL_H
#include "mdl44_modelcache.h"
#include "studio_model_file.h"
#include "studio_virtual_model.h"
#include "mdl44_group_source.h"
#include "mdl44_flex.h"
#include "studio_header.h"
#include <string>
#include <vector>

class IModelLoader;
struct Mdl44RigidEntry;
struct StudioPoseCacheEntry
{
    std::vector<uint32_t> key;
    std::vector<Mdl44Animation::LocalPose> pose;
    std::vector<Mdl44Binding::Matrix> world;
    bool baseApplied;
};
struct StudioAutoplayBoneDelta
{
    size_t bone;
    Mdl44Animation::LocalPose delta;
};
struct StudioAutoplayCacheEntry
{
    std::vector<uint32_t> key;
    std::vector<StudioAutoplayBoneDelta> bones;
    bool post;
};
struct Mdl44CachedModel
{
    model_t *identity;
    std::string originalName;
    std::shared_ptr<Mdl44RigidEntry> rigid;
    bool animatedAttempted, animatedValid, animatedLogged, animatedPoseWarning;
    std::shared_ptr<StudioVirtualModelData> studioVirtual;
    std::vector<StudioPoseCacheEntry> poseCache;
    std::vector<StudioAutoplayCacheEntry> autoplayCache;
    uint64_t autoplayInputs = 0;
    bool autoplayInputsReady = false, autoplayPost = false;
    Mdl44Flex::Data flex;
    bool flexValid;
    Mdl44CachedModel() : studioVirtual(new StudioVirtualModelData) {}
    // Header snapshots retain their virtual model and included groups after eviction.
    CStudioHdr StudioHeader() const { return CStudioHdr(studioVirtual); }
    Mdl44GroupSource *GetGroupSource(IModelLoader &loader, size_t index);
};

bool StudioLoadVirtualGroup(IModelLoader &loader, const std::string &name, StudioVirtual::Model &model,
    std::vector<std::string> &stack, std::vector<Mdl44GroupSource> &sources,
    const std::shared_ptr<const StudioModelBuffer> &rootBuffer = std::shared_ptr<const StudioModelBuffer>());
#endif
