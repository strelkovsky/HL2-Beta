// Internal representation while model queries migrate to studiohdr_t.
#ifndef ENGINE_STUDIO_METADATA_INTERNAL_H
#define ENGINE_STUDIO_METADATA_INTERNAL_H
#include "mdl44_modelcache.h"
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
    std::vector<int> autoplaySequences;
    std::vector<unsigned char> autoplayDynamic;
    std::vector<StudioPoseCacheEntry> poseCache;
    std::vector<StudioAutoplayCacheEntry> autoplayCache;
    Mdl44Flex::Data flex;
    bool flexValid;
    Mdl44CachedModel() : studioVirtual(new StudioVirtualModelData) {}
    bool HasIK() const
    { return !studioVirtual->model.Groups().empty() && studioVirtual->model.Groups()[0].ikValid; }
    const std::vector<Mdl44IK::Chain> &IKChains() const
    {
        static const std::vector<Mdl44IK::Chain> empty;
        return studioVirtual->model.Groups().empty() ? empty : studioVirtual->model.Groups()[0].ikChains;
    }
    // Header snapshots retain their virtual model and included groups after eviction.
    CStudioHdr StudioHeader() const { return CStudioHdr(studioVirtual); }
    Mdl44GroupSource *GetGroupSource(IModelLoader &loader, size_t index);
};

bool StudioReadModelFile(const std::string &name, std::vector<unsigned char> &out);
bool StudioLoadVirtualGroup(IModelLoader &loader, const std::string &name, StudioVirtual::Model &model,
    std::vector<std::string> &stack, std::vector<Mdl44GroupSource> &sources,
    const std::shared_ptr<const StudioModelBuffer> &rootBuffer = std::shared_ptr<const StudioModelBuffer>());
#endif
