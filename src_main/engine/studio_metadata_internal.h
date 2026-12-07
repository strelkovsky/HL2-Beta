// Internal representation while model queries migrate to studiohdr_t.
#ifndef ENGINE_STUDIO_METADATA_INTERNAL_H
#define ENGINE_STUDIO_METADATA_INTERNAL_H
#include "mdl44_modelcache.h"
#include "mdl44_virtual.h"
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
    std::shared_ptr<const StudioModelBuffer> nativeModel;
    std::shared_ptr<Mdl44RigidEntry> rigid;
    bool animatedAttempted, animatedValid, animatedLogged, animatedPoseWarning;
    Mdl44Virtual::Model virtualModel;
    std::vector<int> autoplaySequences;
    std::vector<unsigned char> autoplayDynamic;
    std::vector<StudioPoseCacheEntry> poseCache;
    std::vector<StudioAutoplayCacheEntry> autoplayCache;
    Mdl44Flex::Data flex;
    bool flexValid;
    std::vector<Mdl44IK::Chain> ikChains;
    bool ikValid;
    std::vector<Mdl44GroupSource> sources;
    // The returned view borrows the virtual model and expires with this cache entry.
    CStudioHdr StudioHeader() const { return CStudioHdr(StudioModelData(nativeModel),virtualModel,sources); }
    Mdl44GroupSource *GetGroupSource(IModelLoader &loader, size_t index);
    bool AttachmentLocalTransform(int attachment, float *matrix) const;
};

bool StudioReadModelFile(const std::string &name, std::vector<unsigned char> &out);
bool StudioLoadVirtualGroup(IModelLoader &loader, const std::string &name, Mdl44Virtual::Model &model,
    std::vector<std::string> &stack, const unsigned char *rootBytes = NULL, size_t rootSize = 0,
    std::vector<Mdl44GroupSource> *sources = NULL);
#endif
