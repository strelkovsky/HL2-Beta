// Inspect a release static model through the engine's normal filesystem.
#include "quakedef.h"
#include "cmd.h"
#include "convar.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "gl_matsysiface.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "studio_mesh_source.h"
#include "studio_shadow_lod.h"
#include "studio_mesh_collection.h"
#include "imdl44entitypreview.h"
#include "imdl44modelinfo.h"
#include "mdl44_modelcache.h"
#include "mdl44_ik.h"
#include "mdl44_ik_rules.h"
#include "mdl44_ik_mapping.h"
#include "mdl44_ik_solver.h"
#include "mdl44_ik_targets.h"
#include "mdl44_ik_layers.h"
#include "mdl44_ik_ground.h"
#include "enginetrace.h"
#include "gametrace.h"
#include "studio_model_buffer.h"
#include "studio_model_buffer_cache.h"
#include "studio_animation_buffer_cache.h"
#include "modelloader.h"
#include "gl_model_private.h"
#include "interface.h"
#include "mdl44_model.h"
#include "studio.h"
#include "mdl44_mapcache.h"
#include "mdl44_skeleton.h"
#include "mdl44_animation.h"
#include "mdl44_sequence.h"
#include "mdl44_virtual.h"
#include "mdl44_binding.h"
#include "studio44_bone_queries.h"
#include "mdl44_controllers.h"
#include "mdl44_pose.h"
#include "mdl44_blend_pose.h"
#include "mdl44_group_source.h"
#include "mdl44_movement.h"
#include "mdl44_flex.h"
#include "studio_eye_projection.h"
#include "render.h"
#include "IOcclusionSystem.h"
#include "lightcache.h"
#include "istudiorender.h"
#include "bspfile.h"
extern IStudioRender *g_pStudioRender;
extern ConVar mat_fullbright;
extern int d_lightstylevalue[256];
extern float g_lightmapScale;
extern ConVar r_lod;
extern ConVar r_shadowlod;
bool WorldLightToMaterialLight( dworldlight_t *, LightDesc_t & );
#include <climits>
#include <unordered_map>

// memdbgon must be the last include file.
#include "tier0/memdbgon.h"

static StudioModelBufferCache s_StudioModelBuffers;
static StudioAnimationBufferCache s_Mdl44AnimationBuffers;
static bool ReadModelFile44( const std::string &name, std::vector<unsigned char> &out )
{
    FileHandle_t file = g_pFileSystem->Open( name.c_str(), "rb", "GAME" );
    if ( !file ) return false;
    const unsigned int size = g_pFileSystem->Size( file );
    if ( !size || size > INT_MAX ) { g_pFileSystem->Close( file ); return false; }
    std::vector<unsigned char> contents( size );
    const bool ok = g_pFileSystem->Read( contents.data(), static_cast<int>( size ), file ) == static_cast<int>( size );
    g_pFileSystem->Close( file );
    if ( ok ) out.swap( contents );
    return ok;
}

// Build a virtual model in the same depth-first include order as SE2007.
// Used for native metadata caching and the standalone diagnostic.
static bool LoadVirtualGroup44(const std::string &name, Mdl44Virtual::Model &model, std::vector<std::string> &stack,
                               const unsigned char *rootBytes = NULL, size_t rootSize = 0,
                               std::vector<Mdl44GroupSource> *sources = NULL)
{
    if (stack.size() >= 32) { Warning("MDL 44 virtual model: include depth exceeded at %s\n",name.c_str()); return false; }
    for(size_t i=0;i<stack.size();++i)
        if(Mdl44Sequence::EqualName(stack[i],name)) { Warning("MDL 44 virtual model: include cycle at %s\n",name.c_str()); return false; }
    std::vector<unsigned char> bytes; Mdl44Skeleton::Skeleton skeleton;
    Mdl44Animation::Animations anims; Mdl44Sequence::Data sequences;
    std::vector<Mdl44Blend::PoseParameter> poseParameters;
    std::vector<Mdl44Virtual::Attachment> attachments;
    std::vector<Mdl44IK::Chain> ikChains;
    if(!rootBytes && !ReadModelFile44(name,bytes))
    { Warning("MDL 44 virtual model: cannot load %s\n",name.c_str()); return false; }
    const unsigned char *data = rootBytes ? rootBytes : bytes.data();
    const size_t size = rootBytes ? rootSize : bytes.size();
    const bool ikValid=Mdl44IK::Parse(data,size,ikChains);
    if(!Mdl44Skeleton::Parse(data,size,skeleton) ||
       !Mdl44Animation::Parse(data,size,anims) || !Mdl44Sequence::Parse(data,size,sequences) ||
       !Mdl44Blend::ParseParameters(data,size,poseParameters) || !Mdl44Virtual::ReadAttachments(data,size,attachments) ||
       !model.Append(name.c_str(),skeleton,anims,sequences,&poseParameters,&attachments,ikValid?&ikChains:NULL))
    { Warning("MDL 44 virtual model: cannot load %s\n",name.c_str()); return false; }
    if (sources)
    {
        // Keep exactly the bytes used to construct the group. Identical
        // included MDLs can share storage across parent models.
        Mdl44GroupSource source;
        if (!rootBytes)
        {
            source.buffer=s_StudioModelBuffers.Acquire(name,bytes.data(),bytes.size());
            if (!source.buffer) source.mdl.swap(bytes);
        }
        sources->push_back(std::move(source));
    }
    stack.push_back(name);
    for(size_t i=0;i<sequences.includes.size();++i)
        if(!LoadVirtualGroup44(sequences.includes[i].name,model,stack,NULL,0,sources)) { stack.pop_back(); return false; }
    stack.pop_back();
    return true;
}

// Metadata is attached to the engine model object, not its mutable legacy name.
// Kept separate until all users of studiohdr_t are migrated.
static ConVar r_mdl44_modelcache("r_mdl44_modelcache", "1", 0, "Compatibility option; native MDL 44 model caching is always enabled.");
class Studio44MeshOwner;
struct Mdl44RigidEntry;
struct Mdl44CachedModel
{
    model_t *identity;
    std::string originalName;
    std::shared_ptr<const StudioModelBuffer> nativeModel;
    std::shared_ptr<const Mdl44::StudioModel> geometry;
    // Weak ownership lets device-loss and level shutdown release the GPU data.
    std::weak_ptr<Studio44MeshOwner> staticGpu;
    // Animated mesh data belongs to this exact model-cache generation.
    std::shared_ptr<Studio44MeshOwner> animatedGpu;
    std::shared_ptr<Mdl44RigidEntry> rigid;
    bool animatedAttempted, animatedValid, animatedLogged, animatedPoseWarning;
    Mdl44Virtual::Model virtualModel;
    Mdl44Flex::Data flex;
    bool flexValid;
    std::vector<Mdl44IK::Chain> ikChains;
    bool ikValid;
    std::vector<Mdl44GroupSource> sources;
};
// Own each model-cache entry once, indexed by the stable engine model identity.
typedef std::unordered_map<const model_t *, std::unique_ptr<Mdl44CachedModel> > Mdl44ModelCache;
static Mdl44ModelCache s_Mdl44Models;
static Mdl44CachedModel *FindCached44(const model_t *identity)
{
    Mdl44ModelCache::iterator found = s_Mdl44Models.find(identity);
    return found == s_Mdl44Models.end() ? NULL : found->second.get();
}
bool Mdl44ModelCacheHas(const model_t *model) { return FindCached44(model)!=NULL; }
CON_COMMAND( mdl44_included_cache_test, "Verify shared included MDLs for two loaded models." )
{
    if (Cmd_Argc()!=3) { Msg("Usage: mdl44_included_cache_test model1.mdl model2.mdl\n"); return; }
    Mdl44CachedModel *first=NULL,*second=NULL;
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin();it!=s_Mdl44Models.end();++it)
    {
        Mdl44CachedModel *item=it->second.get();
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(1))) first=item;
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(2))) second=item;
    }
    if (!first || !second || first==second)
    { Warning("mdl44_included_cache_test: two distinct loaded models are required\n"); return; }
    unsigned int common=0,shared=0;
    const std::vector<Mdl44Virtual::Group> &a=first->virtualModel.Groups(),&b=second->virtualModel.Groups();
    for (size_t i=1;i<a.size();++i) for (size_t j=1;j<b.size();++j)
        if (Mdl44Sequence::EqualName(a[i].name,b[j].name))
        {
            ++common;
            if (i<first->sources.size() && j<second->sources.size() && first->sources[i].buffer &&
                first->sources[i].buffer==second->sources[j].buffer) ++shared;
        }
    if (common && common==shared) Msg("mdl44_included_cache_test: OK (%u shared groups)\n",shared);
    else Warning("mdl44_included_cache_test: %u of %u groups share data\n",shared,common);
}
std::shared_ptr<const StudioModelBuffer> Mdl44ModelCacheGetBuffer(const model_t *model)
{
    Mdl44CachedModel *cached=FindCached44(model);
    return cached ? cached->nativeModel : std::shared_ptr<const StudioModelBuffer>();
}
void Mdl44ModelCacheDetach(model_t *model)
{
    s_Mdl44Models.erase(model);
}
void Mdl44ModelCacheAttach(model_t *model, const char *name, const unsigned char *bytes, size_t size)
{
    Mdl44ModelCacheDetach(model);
    if(!model || !name || !*name || !bytes || !size) return;
    std::unique_ptr<Mdl44CachedModel> cached(new Mdl44CachedModel);
    cached->identity=model; cached->originalName=name; cached->flexValid=false; cached->ikValid=false;
    cached->animatedAttempted=false; cached->animatedValid=false; cached->animatedLogged=false; cached->animatedPoseWarning=false;
    Studio44::studiohdr_t header;
    if (!Studio44::ReadHeader(bytes,size,sizeof(header),header)) return;
    // Root and included models share immutable storage when name and content match.
    // Ignore trailing file padding, just as StudioModelBuffer::Assign does.
    cached->nativeModel=s_StudioModelBuffers.Acquire(name,bytes,static_cast<size_t>(header.length));
    std::vector<std::string> stack;
    if(!cached->nativeModel ||
       !LoadVirtualGroup44(name,cached->virtualModel,stack,cached->nativeModel->Data(),cached->nativeModel->Size(),&cached->sources)) return;
    cached->flexValid=Mdl44Flex::Parse(cached->nativeModel->Data(),cached->nativeModel->Size(),cached->flex);
    cached->ikValid=Mdl44IK::Parse(cached->nativeModel->Data(),cached->nativeModel->Size(),cached->ikChains);
    Assert(cached->sources.size() == cached->virtualModel.Groups().size());
    if (!cached->sources.empty()) cached->sources[0].buffer=cached->nativeModel;
    Mdl44CachedModel *attached = cached.get();
    s_Mdl44Models.emplace(model, std::move(cached));
    Msg("MDL 44 model cache: %s: %u groups, %u sequences\n",attached->originalName.c_str(),
        static_cast<unsigned>(attached->virtualModel.Groups().size()),
        static_cast<unsigned>(attached->virtualModel.Sequences().size()));
}
// Public model queries may arrive after the native entry was evicted. Resolve
// through the loader before touching the virtual model or its borrowed strings.
static Mdl44CachedModel *FindOrLoadCached44(const model_t *model)
{
    Mdl44CachedModel *cached=FindCached44(model);
    if (cached) return cached;
    StudioModelData data;
    return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) ? FindCached44(model) : NULL;
}

static Mdl44GroupSource *Mdl44GetGroupSource(Mdl44CachedModel *cached, size_t index);
static bool Mdl44CollectSequenceIKTargets(Mdl44CachedModel *cached,int sequence,float cycle,const float *pose,unsigned int poseCount,std::vector<Mdl44IK::Target> &targets);
static bool Mdl44SequenceInfoForPose(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,int &flags,float &duration);
static bool Mdl44SequenceMovement(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float from,float to,float *delta,float &yaw);
static bool Mdl44SequenceVelocity(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float cycle,float *velocity);
static bool Mdl44SequenceDistanceCycle(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float distance,float &cycle);
static bool Mdl44SequenceUsesPose(Mdl44CachedModel *cached,int sequence,int parameter);
class Mdl44ModelInfo : public IMdl44ModelInfo
{
public:
    // Resolve through the model loader so an evicted native model is restored
    // before callers can request a compatibility header.
    virtual bool HasModel(const model_t *model) const
    { StudioModelData data; return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data); }
    virtual bool GetStudioHeader(const model_t *model, Studio44::studiohdr_t &out) const
    { StudioModelData data; if(!modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data)) return false; out=*data.header; return true; }
    virtual const char *OriginalName(const model_t *model) const
    { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? c->originalName.c_str() : NULL; }
    virtual int SequenceCount(const model_t *model) const
    { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? static_cast<int>(c->virtualModel.Sequences().size()) : 0; }
    virtual int FindSequence(const model_t *model, const char *name) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || !name) return -1;
        const Mdl44Virtual::Entry *found=c->virtualModel.FindSequence(name);
        return found ? static_cast<int>(found-&c->virtualModel.Sequences()[0]) : -1;
    }
    virtual int FindActivity(const model_t *model, const char *activity) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || !activity) return -1;
        int best=-1, bestWeight=-1;
        for(size_t i=0;i<c->virtualModel.Sequences().size();++i)
        {
            const Mdl44Virtual::Entry &entry=c->virtualModel.Sequences()[i];
            const Mdl44Sequence::Sequence &seq=c->virtualModel.Groups()[entry.group].sequences.sequences[entry.index];
            if(seq.activity.empty() || !Mdl44Sequence::EqualName(seq.activity,activity)) continue;
            const int weight=seq.activityWeight>0 ? seq.activityWeight : 1;
            if(weight>bestWeight) { best=static_cast<int>(i);bestWeight=weight; }
        }
        return best;
    }
    virtual int ActivitySequences(const model_t *model, const char *activity, Studio44ActivitySequence *out, unsigned int capacity) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || !activity || !*activity || (capacity && !out)) return 0;
        int count=0;
        for(size_t i=0;i<c->virtualModel.Sequences().size();++i)
        {
            const Mdl44Sequence::Sequence *seq=c->virtualModel.GetSequence(i);
            if(!seq || seq->activity.empty() || !Mdl44Sequence::EqualName(seq->activity,activity)) continue;
            if(static_cast<unsigned int>(count)<capacity) { out[count].sequence=static_cast<int>(i); out[count].weight=seq->activityWeight; }
            ++count;
        }
        return count;
    }
    virtual const char *SequenceName(const model_t *model, int sequence) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || sequence<0 || static_cast<size_t>(sequence)>=c->virtualModel.Sequences().size()) return NULL;
        const Mdl44Virtual::Entry &entry=c->virtualModel.Sequences()[sequence];
        return c->virtualModel.Groups()[entry.group].sequences.sequences[entry.index].label.c_str();
    }
    virtual const char *SequenceActivityName(const model_t *model, int sequence) const
    {
        const Mdl44Sequence::Sequence *seq=GetSequence(model,sequence);
        return seq && !seq->activity.empty() ? seq->activity.c_str() : NULL;
    }
    virtual bool SequenceActivityWeight(const model_t *model, int sequence, int &weight) const
    {
        const Mdl44Sequence::Sequence *seq=GetSequence(model,sequence);
        if(!seq) return false;
        weight=seq->activityWeight; return true;
    }
    virtual bool SequenceInfo(const model_t *model, int sequence, int &flags, float &duration) const
    {
        return Mdl44SequenceInfoForPose(FindOrLoadCached44(model),sequence,NULL,0,flags,duration);
    }
    virtual bool SequenceFadeOutTime(const model_t *model, int sequence, float &seconds) const
    {
        const Mdl44Sequence::Sequence *seq=GetSequence(model,sequence);
        if(!seq || !std::isfinite(seq->fadeOutTime) || seq->fadeOutTime<0.0f) return false;
        seconds=seq->fadeOutTime; return true;
    }
    virtual bool SequenceBounds(const model_t *model, int sequence, float *mins, float *maxs) const
    {
        const Mdl44Sequence::Sequence *seq=GetSequence(model,sequence);
        return seq && Mdl44Sequence::Bounds(*seq,mins,maxs);
    }
    virtual bool SequenceNodes(const model_t *model,int sequence,int &entry,int &exit,int &flags,float &exitPhase) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && sequence>=0 && cached->virtualModel.SequenceNodes(static_cast<size_t>(sequence),entry,exit,flags,exitPhase);
    }
    virtual int FindTransitionSequence(const model_t *model,int current,int goal,int &direction) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached ? cached->virtualModel.FindTransitionSequence(current,goal,direction) : goal;
    }
    virtual int PoseParameterCount(const model_t *model) const { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? static_cast<int>(c->virtualModel.PoseParameters().size()) : 0; }
    virtual bool PoseParameter(const model_t *model,int index,const char *&name,float &start,float &end,float &loop) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || index<0 || static_cast<size_t>(index)>=c->virtualModel.PoseParameters().size()) return false;
        const Mdl44Blend::PoseParameter &p=c->virtualModel.PoseParameters()[index]; name=p.name.c_str(); start=p.start; end=p.end; loop=p.loop; return true;
    }
    virtual bool SequenceUsesPoseParameter(const model_t *model,int sequence,int parameter) const { return Mdl44SequenceUsesPose(FindOrLoadCached44(model),sequence,parameter); }
    virtual bool SequenceInfoForPose(const model_t *model,int sequence,const float *pose,unsigned int count,int &flags,float &duration) const { return Mdl44SequenceInfoForPose(FindOrLoadCached44(model),sequence,pose,count,flags,duration); }
    virtual bool SequenceMovement(const model_t *model,int sequence,const float *pose,unsigned int count,float from,float to,float *delta,float &yaw) const { return Mdl44SequenceMovement(FindOrLoadCached44(model),sequence,pose,count,from,to,delta,yaw); }
    virtual bool SequenceVelocity(const model_t *model,int sequence,const float *pose,unsigned int count,float cycle,float *velocity) const { return Mdl44SequenceVelocity(FindOrLoadCached44(model),sequence,pose,count,cycle,velocity); }
    virtual bool SequenceDistanceCycle(const model_t *model,int sequence,const float *pose,unsigned int count,float distance,float &cycle) const { return Mdl44SequenceDistanceCycle(FindOrLoadCached44(model),sequence,pose,count,distance,cycle); }
    const Mdl44Sequence::Sequence *GetSequence(const model_t *model,int sequence) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        return c && sequence>=0 ? c->virtualModel.GetSequence(static_cast<size_t>(sequence)) : NULL;
    }
    virtual int SequenceEventCount(const model_t *model,int sequence) const {
        const Mdl44Sequence::Sequence *s=GetSequence(model,sequence); return s ? static_cast<int>(s->events.size()) : 0;
    }
    virtual bool SequenceEvent(const model_t *model,int sequence,int index,float &cycle,int &event,int &type,const char *&options,const char *&name) const {
        const Mdl44Sequence::Sequence *s=GetSequence(model,sequence);
        if(!s || index<0 || static_cast<size_t>(index)>=s->events.size()) return false;
        const Mdl44Sequence::Event &e=s->events[index]; cycle=e.cycle;event=e.event;type=e.type;options=e.options.c_str();name=e.name.c_str();return true;
    }
    virtual bool FlexDescription(const model_t *model, int index, const char *&name) const {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && Studio44::FlexDescription(data.bytes,data.length,*data.header,index,name);
    }
    virtual int FlexControllerCount(const model_t *model) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model); return c && c->flexValid ? static_cast<int>(c->flex.controllers.size()) : 0;
    }
    virtual bool FlexController(const model_t *model,int index,const char *&name,const char *&type,float &minimum,float &maximum) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || !c->flexValid || index<0 || static_cast<size_t>(index)>=c->flex.controllers.size()) return false;
        const Mdl44Flex::Controller &f=c->flex.controllers[index];name=f.name.c_str();type=f.type.c_str();minimum=f.min;maximum=f.max;return true;
    }
    virtual int BodyGroupCount(const model_t *model) const
    {
        StudioModelData data; if(!modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data)) return 0;
        const Studio44::studiohdr_t &h=*data.header;
        if(h.length<0 || static_cast<size_t>(h.length)>data.length || h.numbodyparts<0 || h.bodypartindex<0 ||
           static_cast<size_t>(h.bodypartindex)>static_cast<size_t>(h.length) ||
           static_cast<size_t>(h.numbodyparts)>(static_cast<size_t>(h.length)-static_cast<size_t>(h.bodypartindex))/sizeof(Studio44::bodypart_t)) return 0;
        return h.numbodyparts;
    }
    virtual bool BodyGroup(const model_t *model,int index,const char *&name,int &modelCount,int &base) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && Studio44::BodyPart(data.bytes,data.length,*data.header,index,name,modelCount,base);
    }
    virtual int HitboxSetCount(const model_t *model) const
    {
        StudioModelData data;
        if(!modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) || data.header->numhitboxsets<0) return 0;
        for(int i=0;i<data.header->numhitboxsets;++i)
        { const char *name; int boxes; if(!Studio44::HitboxSet(data.bytes,data.length,*data.header,i,name,boxes)) return 0; }
        return data.header->numhitboxsets;
    }
    virtual bool HitboxSet(const model_t *model, int index, const char *&name, int &boxCount) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && Studio44::HitboxSet(data.bytes,data.length,*data.header,index,name,boxCount);
    }
    virtual bool Hitbox(const model_t *model, int set, int index, Studio44::hitbox_t &box, const char *&name) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && Studio44::Hitbox(data.bytes,data.length,*data.header,set,index,box,name);
    }
    virtual int FindBone(const model_t *model, const char *name) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || !name || c->virtualModel.Groups().empty()) return -1;
        const Mdl44Skeleton::Skeleton &s=c->virtualModel.Groups()[0].skeleton;
        for(size_t i=0;i<s.bones.size();++i) if(!_stricmp(s.bones[i].name.c_str(),name)) return static_cast<int>(i);
        return -1;
    }
    virtual bool PhysicsBone(const model_t *model, int bone, int &physicsBone) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || c->virtualModel.Groups().empty() || bone<0 || static_cast<size_t>(bone)>=c->virtualModel.Groups()[0].skeleton.bones.size()) return false;
        physicsBone=c->virtualModel.Groups()[0].skeleton.bones[bone].physicsBone; return true;
    }
    virtual bool BoneCollisionInfo(const model_t *model, int bone, int &contents, const char *&surfaceProperty) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || c->virtualModel.Groups().empty() || bone<0 || static_cast<size_t>(bone)>=c->virtualModel.Groups()[0].skeleton.bones.size()) return false;
        const Mdl44Skeleton::Bone &b=c->virtualModel.Groups()[0].skeleton.bones[bone];
        contents=b.contents; surfaceProperty=b.surfaceProperty.c_str(); return true;
    }
    virtual bool BoneTransform(const model_t *model, int bone, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *output) const;
    virtual bool BoneTransforms(const model_t *model, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrices, unsigned int capacity, unsigned int &count) const;
    virtual int FindAttachment(const model_t *model, const char *name) const;
    virtual bool AttachmentTransform(const model_t *model, int attachment, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrix3x4) const;
    virtual bool AttachmentLocalTransform(const model_t *model, int attachment, float *matrix3x4) const;
    virtual bool AttachmentPositionInBoneSpace(const model_t *model, int attachment, int bone, float *position) const;
    virtual bool SurfaceProperty(const model_t *model, const char *&name) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) &&
            Studio44::SurfaceProperty(data.bytes,data.length,*data.header,name);
    }
    virtual bool BoneController(const model_t *model, int index, Studio44::bonecontroller_t &out) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) &&
            Studio44::BoneController(data.bytes,data.length,*data.header,index,out);
    }
    virtual bool AnimationSummary(const model_t *model, int &count, bool &singleFrame) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->virtualModel.AnimationSummary(count,singleFrame);
    }
    virtual bool LocalBonePoses(const model_t *model, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *positions, float *rotations, unsigned int capacity, unsigned int &count) const;
    virtual int FindMatchingAttachments(const model_t *model, const char *substring, int *out, unsigned int capacity) const;
    virtual int AttachmentCount(const model_t *model) const
    { Mdl44CachedModel *cached=FindOrLoadCached44(model); return cached ? static_cast<int>(cached->virtualModel.Attachments().size()) : 0; }
    virtual int AttachmentFlags(const model_t *model, int attachment) const;
    virtual bool BoneParent(const model_t *model, int bone, int &parent) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        if (!cached || cached->virtualModel.Groups().empty()) return false;
        return Studio44BoneQueries::Parent(cached->virtualModel.Groups()[0].skeleton,bone,parent);
    }
    virtual bool BoneToBoneTransform(const model_t *model, int inputBone, int outputBone, float *matrix3x4) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        if (!matrix3x4 || !cached || cached->virtualModel.Groups().empty()) return false;
        return Studio44BoneQueries::BoneToBone(cached->virtualModel.Groups()[0].skeleton,inputBone,outputBone,matrix3x4);
    }
    virtual bool AttachmentBone(const model_t *model, int attachment, int &bone) const;
    virtual bool ChainKneeDirection(const model_t *model, const int bones[3], float direction[3]) const;
    virtual int LayeredGroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
        const Studio44Layer *layers, unsigned int layerCount, Studio44GroundIKTarget *out, unsigned int capacity) const;
    virtual int GroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
                                Studio44GroundIKTarget *out, unsigned int capacity) const;
};
static Mdl44ModelInfo s_Mdl44ModelInfo;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(Mdl44ModelInfo, IMdl44ModelInfo, MDL44_MODEL_INFO_VERSION, s_Mdl44ModelInfo);
static void *CreatePreviousMdl44ModelInfo() { return static_cast<IMdl44ModelInfo *>(&s_Mdl44ModelInfo); }
static InterfaceReg s_V041Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V041);
static InterfaceReg s_V040Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V040);
static InterfaceReg s_V039Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V039);
static InterfaceReg s_V038Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V038);
static InterfaceReg s_PreviousMdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_PREVIOUS_VERSION);
static InterfaceReg s_LegacyMdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_LEGACY_VERSION);
static InterfaceReg s_OldestMdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_OLDEST_VERSION);
static InterfaceReg s_CompatMdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_COMPAT_VERSION);

CON_COMMAND( mdl44_cache_check, "Inspect a loaded model's experimental MDL 44 metadata." )
{
    if(Cmd_Argc()<2 || Cmd_Argc()>3) { Msg("Usage: mdl44_cache_check models/path/model.mdl [sequence]\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *c = entry->second.get();
        if(!Mdl44Sequence::EqualName(c->originalName,Cmd_Argv(1))) continue;
        Studio44::studiohdr_t header;
        if (!s_Mdl44ModelInfo.GetStudioHeader(c->identity,header)) return;
        Msg("MDL 44 cache: %s: header version %d, %d sequences\n",c->originalName.c_str(),header.version,s_Mdl44ModelInfo.SequenceCount(c->identity));
        if (c->ikValid)
        {
            Msg("  IK chains: %u\n", static_cast<unsigned>(c->ikChains.size()));
            for (size_t j=0; j<c->ikChains.size(); ++j)
                Msg("    %s: %u links\n", c->ikChains[j].name.c_str(), static_cast<unsigned>(c->ikChains[j].links.size()));
        }
        else Msg("  IK chains: invalid data\n");
        if(Cmd_Argc()==3)
        {
            int seq=s_Mdl44ModelInfo.FindSequence(c->identity,Cmd_Argv(2));
            Msg("  sequence %s: %d%s\n",Cmd_Argv(2),seq,seq<0 ? " (not found)" : "");
        }
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_ik_check, "Inspect IK rules for a cached model's animation group." )
{
    if (Cmd_Argc()!=4 && Cmd_Argc()!=5) { Msg("Usage: mdl44_ik_check model group_index animation_name [cycle]\n"); return; }
    char *end=NULL;
    const long groupIndex=strtol(Cmd_Argv(2),&end,10);
    if (!end || *end || end==Cmd_Argv(2) || groupIndex<0) { Msg("Invalid group index\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const std::vector<Mdl44Virtual::Group> &groups=cached->virtualModel.Groups();
        if (static_cast<size_t>(groupIndex)>=groups.size()) { Msg("Group index out of range (%u groups)\n",static_cast<unsigned>(groups.size())); return; }
        const Mdl44Virtual::Group &group=groups[static_cast<size_t>(groupIndex)];
        for (size_t j=0;j<group.animations.clips.size();++j)
        {
            const Mdl44Animation::Descriptor &clip=group.animations.clips[j];
            if (!Mdl44Sequence::EqualName(clip.name,Cmd_Argv(3))) continue;
            Mdl44GroupSource *source=Mdl44GetGroupSource(cached,static_cast<size_t>(groupIndex));
            std::vector<Mdl44IK::Rule> rules;
            if (!source || !Mdl44IK::ParseRules(source->Data(),source->Size(),source->AnimationData(),
                    source->AnimationSize(),group.animations,clip,rules))
            { Msg("Cannot read IK rules for %s in %s\n",clip.name.c_str(),group.name.c_str()); return; }
            Msg("IK rules for %s in %s: %u\n",clip.name.c_str(),group.name.c_str(),static_cast<unsigned>(rules.size()));
            for (size_t k=0;k<rules.size();++k)
            {
                Msg("  %u: type %d chain %d slot %d, interval %.3f %.3f %.3f %.3f\n",static_cast<unsigned>(k),
                    rules[k].type,rules[k].chain,rules[k].slot,rules[k].start,rules[k].peak,rules[k].tail,rules[k].end);
                Mdl44IK::Rule mapped;
                if (Mdl44IK::MapRule(group,rules[k],mapped))
                    Msg("    root chain %d, bone %d (slot %d)\n",mapped.chain,mapped.bone,mapped.slot);
                else Msg("    no compatible root chain or bone\n");
                if (Cmd_Argc()==5)
                {
                    if (rules[k].type==Mdl44IK::Release || rules[k].type==Mdl44IK::Unlatch)
                    { Msg("    error sample not needed for this rule\n"); continue; }
                    int frame=0; float fraction=0,weight=0; Mdl44IK::ErrorPose pose;
                    if (Mdl44IK::RuleFrame(rules[k],clip.frames,static_cast<float>(atof(Cmd_Argv(4))),frame,fraction,weight) &&
                        Mdl44IK::SampleError(source->Data(),source->Size(),source->AnimationData(),source->AnimationSize(),
                                             rules[k],frame,fraction,pose))
                        Msg("    frame %d + %.3f weight %.3f position %.3f %.3f %.3f\n",frame,fraction,weight,pose.position[0],pose.position[1],pose.position[2]);
                    else Msg("    IK error sample unavailable\n");
                }
            }
            return;
        }
        Msg("Animation %s not found in %s\n",Cmd_Argv(3),group.name.c_str()); return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_ik_targets_check, "Inspect blended IK targets for a cached model sequence." )
{
    if (Cmd_Argc()!=4) { Msg("Usage: mdl44_ik_targets_check model sequence cycle\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const int sequence=s_Mdl44ModelInfo.FindSequence(cached->identity,Cmd_Argv(2));
        std::vector<Mdl44IK::Target> targets;
        if (sequence<0 || !Mdl44CollectSequenceIKTargets(cached,sequence,static_cast<float>(atof(Cmd_Argv(3))),NULL,0,targets))
        { Msg("Cannot collect IK targets for %s\n",Cmd_Argv(2)); return; }
        Msg("IK targets for %s: %u\n",Cmd_Argv(2),static_cast<unsigned>(targets.size()));
        for (size_t j=0;j<targets.size();++j)
            Msg("  type %d chain %d slot %d weight %.3f position %.3f %.3f %.3f\n",targets[j].type,targets[j].chain,
                targets[j].slot,targets[j].weight,targets[j].error.position[0],targets[j].error.position[1],targets[j].error.position[2]);
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_bone_check, "Inspect a cached MDL 44 bone in model space." )
{
    if (Cmd_Argc()!=3 && Cmd_Argc()!=6) { Msg("Usage: mdl44_bone_check models/path/model.mdl bone_name [layer pose_parameter value]\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *c = entry->second.get();
        if(!Mdl44Sequence::EqualName(c->originalName,Cmd_Argv(1))) continue;
        const int bone=s_Mdl44ModelInfo.FindBone(c->identity,Cmd_Argv(2));
        const int poseCount=s_Mdl44ModelInfo.PoseParameterCount(c->identity);
        std::vector<float> pose(poseCount,0.5f);
        Studio44Layer layer={}; unsigned int layerCount=0;
        if(Cmd_Argc()==6)
        {
            layer.sequence=s_Mdl44ModelInfo.FindSequence(c->identity,Cmd_Argv(3)); layer.cycle=0.35f; layer.weight=1.0f;
            int parameter=-1;
            for(int j=0;j<poseCount;++j)
            { const char *name; float start,end,loop; if(s_Mdl44ModelInfo.PoseParameter(c->identity,j,name,start,end,loop) && !Q_stricmp(name,Cmd_Argv(4))) { parameter=j; break; } }
            const float value=static_cast<float>(atof(Cmd_Argv(5)));
            if(layer.sequence<0 || parameter<0 || !std::isfinite(value) || value<0.0f || value>1.0f)
            { Warning("MDL 44 bone: invalid layer, pose parameter or value\n"); return; }
            pose[parameter]=value; layerCount=1;
        }
        int phys=0, contents=0; const char *surface=NULL; float matrix[12];
        if(bone<0 || !s_Mdl44ModelInfo.PhysicsBone(c->identity,bone,phys) ||
           !s_Mdl44ModelInfo.BoneCollisionInfo(c->identity,bone,contents,surface) ||
           !s_Mdl44ModelInfo.BoneTransform(c->identity,bone,0.0f,0,0.0f,pose.empty()?NULL:pose.data(),static_cast<unsigned int>(pose.size()),&layer,layerCount,NULL,0,matrix))
        { Warning("MDL 44 bone: cannot evaluate %s on %s\n",Cmd_Argv(2),Cmd_Argv(1)); return; }
        Msg("MDL 44 bone: %s / %s: index %d, physics %d, contents 0x%x, surface %s, model position %.3f %.3f %.3f\n",
            Cmd_Argv(1),Cmd_Argv(2),bone,phys,contents,surface,matrix[3],matrix[7],matrix[11]); return;
    }
    Warning("MDL 44 bone: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_virtual_check, "Inspect MDL 44 included models and virtual sequences." )
{
    if(Cmd_Argc()<2 || Cmd_Argc()>3) { Msg("Usage: mdl44_virtual_check models/path/model.mdl [sequence]\n"); return; }
    Mdl44Virtual::Model model; std::vector<std::string> stack;
    if(!LoadVirtualGroup44(Cmd_Argv(1),model,stack)) return;
    Msg("MDL 44 virtual model: %u groups, %u sequences, %u animations\n",
        static_cast<unsigned>(model.Groups().size()),static_cast<unsigned>(model.Sequences().size()),
        static_cast<unsigned>(model.Animations().size()));
    for(size_t i=0;i<model.Groups().size();++i)
    {
        const Mdl44Virtual::Group &group=model.Groups()[i]; size_t mapped=0,invalid=0;
        for(size_t j=0;j<group.masterBone.size();++j) if(group.masterBone[j]>=0) ++mapped;
        for(size_t j=0;j<group.sequences.sequences.size();++j)
            for(size_t k=0;k<group.sequences.sequences[j].layers.size();++k)
                if(!group.sequences.sequences[j].layers[k].validTiming) ++invalid;
        Msg("  %s: %u/%u bones mapped, %u invalid layers\n",group.name.c_str(),static_cast<unsigned>(mapped),
            static_cast<unsigned>(group.masterBone.size()),static_cast<unsigned>(invalid));
    }
    if(Cmd_Argc()==3)
    {
        const Mdl44Virtual::Entry *entry=model.FindSequence(Cmd_Argv(2));
        if(entry) Msg("  sequence %s -> %s (local %u)\n",Cmd_Argv(2),model.Groups()[entry->group].name.c_str(),static_cast<unsigned>(entry->index));
        else Msg("  sequence %s not found\n",Cmd_Argv(2));
    }
}

static bool LoadModelGeometry44( const std::string &name, Mdl44::StudioModel &model, bool staticOnly, const model_t *identity = NULL )
{
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) ) return false;
    const std::string base = name.substr( 0, name.size() - 4 );
    std::vector<unsigned char> diskMdl, vvd, vtx;
    std::shared_ptr<const StudioModelBuffer> cached = Mdl44ModelCacheGetBuffer( identity );
    const unsigned char *mdl = NULL;
    size_t mdlSize = 0;
    if ( cached && cached->Header() )
    {
        mdl = cached->Data(); mdlSize = cached->Size();
    }
    else
    {
        // Standalone diagnostics and models outside the native cache still
        // need the filesystem path. The model loader remains authoritative
        // whenever it has a validated header for this identity.
        if ( !ReadModelFile44( name, diskMdl ) ) return false;
        mdl = diskMdl.data(); mdlSize = diskMdl.size();
    }
    if ( mdlSize < 156 || std::memcmp( mdl, "IDST", 4 ) ||
         Mdl44Static::Read32( mdl, 4 ) != 44 ||
         ( staticOnly && !( Mdl44Static::Read32( mdl, 152 ) & 16 ) ) ) return false;
    if (!ReadModelFile44(base + ".vvd",vvd)) return false;
    // SE2007 selects DX9 VTX at DX level 90. Our material system has fewer
    // matrix slots, so use it only when every palette fits the current limit.
    const int deviceSlots = g_pMaterialSystemHardwareConfig ? g_pMaterialSystemHardwareConfig->MaxVertexShaderBlendMatrices() : 0;
    const int paletteSlots = deviceSlots < NUM_MODEL_TRANSFORMS ? deviceSlots : NUM_MODEL_TRANSFORMS;
    if (g_pMaterialSystemHardwareConfig && g_pMaterialSystemHardwareConfig->GetDXSupportLevel()>=90 && paletteSlots>0 &&
        ReadModelFile44(base + ".dx90.vtx",vtx) &&
        Vtx7Converter::FitsHardwarePalette(vtx.data(),vtx.size(),static_cast<unsigned int>(paletteSlots)) &&
        model.Load(mdl,mdlSize,vvd.data(),vvd.size(),vtx.data(),vtx.size(),staticOnly,cached)) return true;
    vtx.clear();
    return ReadModelFile44(base + ".dx80.vtx",vtx) &&
        model.Load(mdl,mdlSize,vvd.data(),vvd.size(),vtx.data(),vtx.size(),staticOnly,cached);
}

// Models referenced both by entities and static props share validated CPU
// geometry with their model-cache entry. GPU meshes remain owned by callers.
static bool LoadStaticModel44( const std::string &name, Mdl44::StaticModel &model, const model_t *identity = NULL )
{ return LoadModelGeometry44( name, model, true, identity ); }

static std::shared_ptr<const Mdl44::StudioModel> AcquireModelGeometry44(
    const std::string &name, const model_t *identity, bool staticOnly )
{
    Mdl44CachedModel *cached=FindCached44(identity);
    if (cached && Mdl44Sequence::EqualName(cached->originalName,name))
    {
        const Studio44::studiohdr_t *header=cached->nativeModel->Header();
        if (!header || (staticOnly && (!(header->flags & STUDIOHDR_FLAGS_STATIC_PROP) || header->numbones!=1)))
            return std::shared_ptr<const Mdl44::StudioModel>();
        if (!cached->geometry)
        {
            std::shared_ptr<Mdl44::StudioModel> geometry(new Mdl44::StudioModel);
            if (!LoadModelGeometry44(name,*geometry,false,identity))
                return std::shared_ptr<const Mdl44::StudioModel>();
            cached->geometry=geometry;
        }
        return cached->geometry;
    }
    // Standalone diagnostics and callers without an attached model continue to
    // load their own validated data.
    std::shared_ptr<Mdl44::StudioModel> geometry(new Mdl44::StudioModel);
    if (!LoadModelGeometry44(name,*geometry,staticOnly,identity))
        return std::shared_ptr<const Mdl44::StudioModel>();
    return geometry;
}

CON_COMMAND( mdl44_geometry_cache_test, "Verify shared geometry for a loaded MDL 44 model." )
{
    if ( Cmd_Argc()!=2 ) { Msg("Usage: mdl44_geometry_cache_test models/path/model.mdl\n"); return; }
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
    {
        Mdl44CachedModel *cached=it->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const std::shared_ptr<const Mdl44::StudioModel> first=AcquireModelGeometry44(cached->originalName,cached->identity,false);
        const std::shared_ptr<const Mdl44::StudioModel> second=AcquireModelGeometry44(cached->originalName,cached->identity,false);
        const std::shared_ptr<const Mdl44::StudioModel> asStatic=AcquireModelGeometry44(cached->originalName,cached->identity,true);
        const Studio44::studiohdr_t *header=cached->nativeModel->Header();
        const bool staticEligible=header && (header->flags & STUDIOHDR_FLAGS_STATIC_PROP) && header->numbones==1;
        if (first && first==second && first==cached->geometry &&
            (staticEligible ? asStatic==first : !asStatic))
            Msg("mdl44_geometry_cache_test: %s OK (shared geometry, static %d)\n",Cmd_Argv(1),staticEligible);
        else Warning("mdl44_geometry_cache_test: %s failed\n",Cmd_Argv(1));
        return;
    }
    Warning("mdl44_geometry_cache_test: %s is not cached\n",Cmd_Argv(1));
}

// Eye projection follows R_StudioEyeballPosition in SE2007. Matrices and
// view targets are world-space, as expected by the Eyes shader.
static ConVar r_mdl44_eye_debug("r_mdl44_eye_debug", "0", 0, "Log the MDL 44 eye target and iris projection.");
struct Studio44EyeState { Vector origin, up, worldUp, worldForward; float u[4], v[4], glintU[4], glintV[4]; bool valid, glintValid; };
static bool Studio44EyeProjection(const Mdl44Flex::Eye &eye, const Mdl44Binding::Matrix &bone,
                                  const float *target, Studio44EyeState &out)
{
    if (!g_pStudioRender) return false;
    StudioEyeInput input={};
    std::memcpy(input.bone,bone.m,sizeof(input.bone));
    std::memcpy(input.origin,eye.origin,sizeof(input.origin));
    std::memcpy(input.up,eye.up,sizeof(input.up));
    std::memcpy(input.forward,eye.forward,sizeof(input.forward));
    input.zOffset=eye.zoffset; input.radius=eye.radius; input.irisScale=eye.irisScale;
    input.hasTarget=target!=NULL;
    if (target) std::memcpy(input.target,target,sizeof(input.target));
    std::memcpy(input.viewRight,vright.Base(),sizeof(input.viewRight));
    std::memcpy(input.viewUp,vup.Base(),sizeof(input.viewUp));
    StudioEyeOutput result;
    if (!g_pStudioRender->ComputeEyeProjection(input,result)) return false;
    out.origin.Init(result.origin[0],result.origin[1],result.origin[2]);
    out.up.Init(result.localUp[0],result.localUp[1],result.localUp[2]);
    out.worldUp.Init(result.worldUp[0],result.worldUp[1],result.worldUp[2]);
    out.worldForward.Init(result.worldForward[0],result.worldForward[1],result.worldForward[2]);
    std::memcpy(out.u,result.irisU,sizeof(out.u)); std::memcpy(out.v,result.irisV,sizeof(out.v));
    out.glintValid=result.glintValid;
    if (out.glintValid) { std::memcpy(out.glintU,result.glintU,sizeof(out.glintU)); std::memcpy(out.glintV,result.glintV,sizeof(out.glintV)); }
    out.valid=true; return true;
}
struct Studio44MouthState { Vector forward; float illumination; bool valid; Studio44MouthState() : illumination(0), valid(false) {} };

// Exposes validated MDL 44 flex records without transferring their ownership.
class Studio44MeshFlexSource : public IStudioMeshFlexSource
{
public:
    Studio44MeshFlexSource() : m_mesh(NULL), m_weights(NULL) {}
    void Set( const Mdl44Flex::Mesh *mesh, const std::vector<float> *weights ) { m_mesh=mesh; m_weights=weights; }
    virtual unsigned int VertexCount() const { return m_mesh ? m_mesh->vertexCount : 0; }
    virtual unsigned int FlexCount() const { return m_mesh ? static_cast<unsigned int>(m_mesh->flexes.size()) : 0; }
    virtual bool Flex( unsigned int index, StudioMeshFlex &out ) const
    {
        if ( !m_mesh || !m_weights || index>=m_mesh->flexes.size() ) return false;
        const Mdl44Flex::Flex &flex=m_mesh->flexes[index];
        if ( flex.desc<0 || static_cast<size_t>(flex.desc)>=m_weights->size() ||
             flex.pair<0 || static_cast<size_t>(flex.pair)>=m_weights->size() ) return false;
        std::memcpy(out.target,flex.target,sizeof(out.target));
        out.leftWeight=(*m_weights)[flex.desc];
        out.rightWeight=flex.pair ? (*m_weights)[flex.pair] : out.leftWeight;
        out.deltas=flex.deltas.empty() ? NULL : &flex.deltas[0];
        out.deltaCount=static_cast<unsigned int>(flex.deltas.size());
        return true;
    }
private:
    const Mdl44Flex::Mesh *m_mesh;
    const std::vector<float> *m_weights;
};

// Supplies format-specific face data while StudioRender owns blending and drawing.
class Studio44MeshDrawCallback : public IStudioMeshFaceCallback
{
public:
    Studio44MeshDrawCallback( const Mdl44Flex::Data *data, const std::vector<float> *weights,
        const std::vector<Studio44EyeState> *eyes, const Studio44MouthState *mouth )
        : m_data(data), m_weights(weights), m_eyes(eyes), m_mouth(mouth) {}
    virtual bool Prepare( const StudioMeshGroupInfo &entry, const IStudioMeshFlexSource *&flex,
                          StudioMeshFace &face )
    {
        if (m_data && m_eyes) for (size_t j=0;j<m_data->eyeMeshes.size();++j)
        {
            const Mdl44Flex::EyeMesh &binding=m_data->eyeMeshes[j];
            if (binding.body==entry.body && binding.model==entry.model && binding.mesh==entry.mesh && binding.eye<m_eyes->size() && (*m_eyes)[binding.eye].valid)
            {
                const Studio44EyeState &eye=(*m_eyes)[binding.eye];
                face.eye=true; face.glint=eye.glintValid;
                std::memcpy(face.eyeOrigin,eye.origin.Base(),sizeof(face.eyeOrigin));
                std::memcpy(face.eyeUp,eye.up.Base(),sizeof(face.eyeUp));
                std::memcpy(face.irisU,eye.u,sizeof(face.irisU)); std::memcpy(face.irisV,eye.v,sizeof(face.irisV));
                if (face.glint) { std::memcpy(face.glintU,eye.glintU,sizeof(face.glintU)); std::memcpy(face.glintV,eye.glintV,sizeof(face.glintV)); }
                break;
            }
        }
        if (m_mouth && m_mouth->valid)
        {
            face.mouth=true;
            std::memcpy(face.mouthForward,m_mouth->forward.Base(),sizeof(face.mouthForward));
            face.mouthIllumination=m_mouth->illumination;
        }
        flex=NULL;
        if (m_data && m_weights) for (size_t i=0;i<m_data->meshes.size();++i)
        {
            const Mdl44Flex::Mesh &mesh=m_data->meshes[i];
            if (mesh.body!=entry.body || mesh.model!=entry.model || mesh.mesh!=entry.mesh) continue;
            m_source.Set(&mesh,m_weights); flex=&m_source; break;
        }
        return true;
    }
private:
    const Mdl44Flex::Data *m_data;
    const std::vector<float> *m_weights;
    const std::vector<Studio44EyeState> *m_eyes;
    const Studio44MouthState *m_mouth;
    Studio44MeshFlexSource m_source;
};

// Translates MDL/VVD/VTX records into the renderer's model-source interface.
class Studio44MeshModelSource : public IStudioMeshModelSource3
{
public:
    Studio44MeshModelSource(const Mdl44::StudioModel &model, const Mdl44Flex::Data *flex)
        : m_model(model), m_flex(flex), m_mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0), m_body(0), m_submodel(0), m_meshIndex(0) {}
    virtual bool Counts(unsigned int &bodies, unsigned int &skins, unsigned int &lods) const
    {
        const Studio44::studiohdr_t *header=m_model.Header();
        if (!header || header->numbodyparts<0 || header->numskinfamilies<0 || m_model.LodCount()>UINT_MAX) return false;
        bodies=header->numbodyparts; skins=header->numskinfamilies; lods=static_cast<unsigned int>(m_model.LodCount()); return true;
    }
    virtual bool BodyPart(unsigned int body, int &base, unsigned int &models) const
    {
        Studio44::bodypart_t part;
        if (body>INT_MAX || !m_model.BodyPart(static_cast<int>(body),part) || part.modelCount<0) return false;
        base=part.base; models=static_cast<unsigned int>(part.modelCount); return true;
    }
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const
    {
        Studio44::model_t submodel;
        if (body>INT_MAX || model>INT_MAX || !m_model.SubModel(static_cast<int>(body),static_cast<int>(model),submodel) || submodel.meshCount<0) return false;
        meshes=static_cast<unsigned int>(submodel.meshCount); return true;
    }
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh)
    {
        m_group.reset();
        if (!m_model.Mesh(body,model,mesh,m_mesh)) return false;
        m_body=body; m_submodel=model; m_meshIndex=mesh; return true;
    }
    virtual StudioMaterialView Materials() const { return m_model.Materials(); }
    virtual bool MaterialName(unsigned int skin, unsigned int lod, const char *&name) const
    {
        uint16_t index;
        if (!m_model.MeshMaterial(m_body,m_submodel,m_meshIndex,skin,index)) return false;
        name=m_model.MaterialName(lod,index); return true;
    }
    virtual bool MaterialIndex(unsigned int skin, unsigned int &material) const
    {
        uint16_t index;
        if (!m_model.MeshMaterial(m_body,m_submodel,m_meshIndex,skin,index)) return false;
        material=index; return true;
    }
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const
    {
        size_t size;
        if (!m_model.ReplacementCount(lod,size) || size>UINT_MAX) return false;
        count=static_cast<unsigned int>(size); return true;
    }
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const
    {
        uint16_t index;
        if (!m_model.Replacement(lod,entry,index,name)) return false;
        material=index; return true;
    }
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const { return m_model.LodSwitchPoint(lod,out); }
    virtual const IStudioMeshSource *Group(unsigned int lod, unsigned int group, bool &hardware, bool &flex)
    {
        m_group.reset(); Mdl44::GroupView view;
        if (!m_model.Group(m_body,m_submodel,lod,m_meshIndex,group,view)) return NULL;
        hardware=(view.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0; flex=false;
        if (m_flex) for (size_t i=0;i<m_flex->meshes.size();++i)
            if (m_flex->meshes[i].body==m_body && m_flex->meshes[i].model==m_submodel && m_flex->meshes[i].mesh==m_meshIndex) { flex=true; break; }
        m_group.reset(new Mdl44::MeshSource(m_mesh,view)); return m_group.get();
    }
private:
    const Mdl44::StudioModel &m_model; const Mdl44Flex::Data *m_flex;
    StudioVertexView::Mesh m_mesh; unsigned int m_body, m_submodel, m_meshIndex;
    std::unique_ptr<Mdl44::MeshSource> m_group;
};

// The owner must be destroyed before StudioRender and the material system.
static ConVar r_mdl44_lod_debug("r_mdl44_lod_debug", "", 0, "Log selected MDL 44 LODs for model names containing this text.");
class Studio44MeshOwner
{
public:
    explicit Studio44MeshOwner( IStudioRender *renderer ) : m_renderer( renderer ), m_handles( renderer->CreateModelMeshCollection() ) {}
    ~Studio44MeshOwner() { m_renderer->DestroyModelMeshCollection( m_handles ); }
    void Clear() { if ( m_handles ) m_handles->Clear(); }
    bool Load(IStudioMeshModelSource3 &source, bool allowSoftware, unsigned int &skipped)
    { return m_handles && m_handles->LoadModelWithLods(source,allowSoftware,skipped); }
    size_t Count() const { return m_handles ? m_handles->Count() : 0; }
    bool LodForPixelWidth(float pixels, unsigned int &lod, float &metric) const
    { return m_handles && m_handles->LodForPixelWidth(pixels,lod,metric); }
    size_t SoftwareCount() const
    {
        size_t count=0;
        for (unsigned int i=0;i<Count();++i) { StudioMeshGroupInfo entry; if (m_handles->Get(i,entry) && entry.software) ++count; }
        return count;
    }
    bool HasSkin( unsigned int skin, int body = 0 ) const
    { return m_handles && m_handles->HasSkin( skin, body ); }
    bool HasOpaque( unsigned int skin ) const { return m_handles && m_handles->HasPass( skin, false ); }
    bool HasTranslucent( unsigned int skin ) const { return m_handles && m_handles->HasPass( skin, true ); }
    float LodPixels(const float *transform, int forced) const
    {
        if (transform && forced==-1 && g_EngineRenderer)
        {
            const Vector origin(transform[3],transform[7],transform[11]);
            return g_EngineRenderer->GetScreenSize(origin,0.5f);
        }
        return 0.0f;
    }
    void LogLod(const char *name, unsigned int lod, int forced, float pixels, float metric, float alpha, const float *color, StudioMeshDrawPass pass) const
    {
        const char *filter=r_mdl44_lod_debug.GetString();
        if (name && filter && *filter && std::strstr(name,filter))
        {
            static double nextLog[3]={}; const double now=Plat_FloatTime();
            if (pass>=STUDIO_MESH_ALL && pass<=STUDIO_MESH_TRANSLUCENT && now>=nextLog[pass])
            { Msg("MDL 44 LOD: %s: %u (pass %s, forced %d, pixels %.3f, metric %.3f, alpha %.3f, color %.3f %.3f %.3f)\n",name,lod,pass==STUDIO_MESH_OPAQUE ? "opaque" : pass==STUDIO_MESH_TRANSLUCENT ? "translucent" : "all",forced,pixels,metric,alpha,color ? color[0] : 1.0f,color ? color[1] : 1.0f,color ? color[2] : 1.0f); nextLog[pass]=now+1; }
        }
    }
    bool Draw( const float *transform, unsigned int skin, float alpha, Mdl44DrawPass pass, int body = 0, const char *name = NULL, const float *color = NULL, bool hasShadowLod = false, void *proxyData = NULL ) const
    {
        if ( !m_handles ) return false;
        if ( pass == MDL44_DRAW_SHADOW )
        {
            const unsigned int lod=StudioShadowLod::Select(*m_handles,hasShadowLod,r_shadowlod.GetInt(),skin,body);
            return m_handles->DrawAtLodWithProxy(transform,skin,1.0f,STUDIO_MESH_ALL,body,lod,proxyData);
        }
        StudioMeshDrawPass renderPass = STUDIO_MESH_ALL;
        if ( pass == MDL44_DRAW_OPAQUE ) renderPass = STUDIO_MESH_OPAQUE;
        else if ( pass == MDL44_DRAW_TRANSLUCENT ) renderPass = STUDIO_MESH_TRANSLUCENT;
        const int forced=r_lod.GetInt(); const float pixels=LodPixels(transform,forced);
        unsigned int lod=0; float metric=0;
        const bool drawn=m_handles->DrawModelWithProxy(transform,skin,alpha,color,renderPass,body,pixels,forced,lod,metric,proxyData);
        LogLod(name,lod,forced,pixels,metric,alpha,color,renderPass); return drawn;
    }
    bool DrawSkinned( const float *transform, unsigned int skin, const float *bones, unsigned int boneCount,
                      const Mdl44Flex::Data *flexData = NULL, const std::vector<float> *flexWeights = NULL,
                      const std::vector<Studio44EyeState> *eyes = NULL, const Studio44MouthState *mouth = NULL, int body = 0, const char *name = NULL, Mdl44DrawPass pass = MDL44_DRAW_ALL, bool hasShadowLod = false, void *proxyData = NULL ) const
    {
        if ( !m_handles ) return false;
        if ( pass == MDL44_DRAW_SHADOW )
        {
            const unsigned int lod=StudioShadowLod::Select(*m_handles,hasShadowLod,r_shadowlod.GetInt(),skin,body);
            return m_handles->DrawSkinnedFaceAtLodWithProxy(transform,skin,bones,boneCount,body,NULL,lod,proxyData);
        }
        Studio44MeshDrawCallback callback( flexData, flexWeights, eyes, mouth );
        const int forced=r_lod.GetInt(); const float pixels=LodPixels(transform,forced);
        unsigned int lod=0; float metric=0;
        StudioMeshDrawPass renderPass=STUDIO_MESH_ALL;
        if (pass==MDL44_DRAW_OPAQUE) renderPass=STUDIO_MESH_OPAQUE;
        else if (pass==MDL44_DRAW_TRANSLUCENT) renderPass=STUDIO_MESH_TRANSLUCENT;
        const bool drawn=m_handles->DrawSkinnedModelWithProxy(transform,skin,bones,boneCount,body,&callback,r_blend,r_colormod,renderPass,pixels,forced,lod,metric,proxyData);
        LogLod(name,lod,forced,pixels,metric,r_blend,r_colormod,renderPass); return drawn;
    }
private:
    Studio44MeshOwner( const Studio44MeshOwner & );
    Studio44MeshOwner &operator=( const Studio44MeshOwner & );
    IStudioRender *m_renderer;
    IStudioMeshCollection *m_handles;
};

static bool UploadStaticModel44( const Mdl44::StaticModel &model, Studio44MeshOwner &handles, size_t &skipped, bool allowSoftware = false, const Mdl44Flex::Data *flexData = NULL )
{
    if (skipped>UINT_MAX) return false;
    Studio44MeshModelSource source(model,flexData); unsigned int count=static_cast<unsigned int>(skipped);
    const bool loaded=handles.Load(source,allowSoftware,count); skipped=count; return loaded;
}

static Mdl44GroupSource *Mdl44GetGroupSource(Mdl44CachedModel *cached, size_t index)
{
    if(!cached || index>=cached->sources.size() || index>=cached->virtualModel.Groups().size()) return NULL;
    Mdl44GroupSource &source=cached->sources[index];
    if(!source.attempted)
    {
        source.attempted=true;
        const Mdl44Virtual::Group &group=cached->virtualModel.Groups()[index];
        Studio44::studiohdr_t header;
        if(source.Data() && Studio44::ReadHeader(source.Data(),source.Size(),sizeof(header),header) &&
           static_cast<uint32_t>(header.checksum)==group.skeleton.checksum)
        {
            source.valid=true;
            if(header.szanimblocknameindex>0)
            {
                std::string aniName;
                if(Mdl44Sequence::RelativeString(source.Data(),static_cast<size_t>(header.length),0,header.szanimblocknameindex,aniName) && !aniName.empty())
                {
                    std::vector<unsigned char> ani;
                    if (ReadModelFile44(aniName,ani))
                        source.animationBuffer=s_Mdl44AnimationBuffers.Acquire(aniName,std::move(ani));
                }
            }
        }
    }
    return source.valid ? &source : NULL;
}

CON_COMMAND( mdl44_included_ani_test, "Verify shared ANI data for two loaded models." )
{
    if (Cmd_Argc()!=3) { Msg("Usage: mdl44_included_ani_test model1.mdl model2.mdl\n"); return; }
    Mdl44CachedModel *first=NULL,*second=NULL;
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin();it!=s_Mdl44Models.end();++it)
    {
        Mdl44CachedModel *item=it->second.get();
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(1))) first=item;
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(2))) second=item;
    }
    if (!first || !second || first==second)
    { Warning("mdl44_included_ani_test: two distinct loaded models are required\n"); return; }
    const std::vector<Mdl44Virtual::Group> &a=first->virtualModel.Groups(),&b=second->virtualModel.Groups();
    unsigned int shared=0,failed=0;
    for (size_t i=1;i<a.size();++i) for (size_t j=1;j<b.size();++j)
        if (Mdl44Sequence::EqualName(a[i].name,b[j].name))
        {
            Mdl44GroupSource *left=Mdl44GetGroupSource(first,i),*right=Mdl44GetGroupSource(second,j);
            if (!left || !right) { ++failed; continue; }
            if (!left->animationBuffer && !right->animationBuffer) continue;
            if (left->animationBuffer && left->animationBuffer==right->animationBuffer) ++shared;
            else ++failed;
        }
    if (shared && !failed) Msg("mdl44_included_ani_test: OK (%u shared ANI files)\n",shared);
    else Warning("mdl44_included_ani_test: %u shared ANI files, %u failures\n",shared,failed);
}

static bool Mdl44GridForSequence(Mdl44CachedModel *cached,int sequence,Mdl44Blend::Grid &grid,const Mdl44Virtual::Group *&group,const Mdl44Sequence::Sequence *&seq)
{
    if(!cached || sequence<0 || static_cast<size_t>(sequence)>=cached->virtualModel.Sequences().size()) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    group=&cached->virtualModel.Groups()[entry.group]; seq=&group->sequences.sequences[entry.index];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group);
    return source && Mdl44Blend::ParseGrid(source->Data(),source->Size(),entry.index,grid);
}
static bool Mdl44CollectSequenceIKTargets(Mdl44CachedModel *cached,int sequence,float cycle,const float *pose,unsigned int poseCount,std::vector<Mdl44IK::Target> &targets)
{
    Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if (!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group); if (!source) return false;
    std::vector<float> local(group->masterPose.size(),0.0f);
    for (size_t i=0;i<local.size();++i)
        if (pose && group->masterPose[i]>=0 && static_cast<unsigned int>(group->masterPose[i])<poseCount) local[i]=pose[group->masterPose[i]];
    Mdl44Blend::Weights weights;
    return Mdl44Blend::Calculate(grid,local.empty()?NULL:local.data(),local.size(),weights) &&
        Mdl44IK::CollectSequenceTargets(source->Data(),source->Size(),source->AnimationData(),
                                        source->AnimationSize(),*group,*seq,weights,cycle,targets);
}
// Accumulate IK dependencies in the same order as the sequence pose and its autolayers.
static bool Mdl44CollectIKWithLayers(Mdl44CachedModel *cached,int sequence,float cycle,float weight,
    const float *pose,unsigned int poseCount,std::vector<Mdl44IK::Target> &targets,unsigned int depth)
{
    if (depth>16 || sequence<0 || static_cast<size_t>(sequence)>=cached->virtualModel.Sequences().size()) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    const Mdl44Virtual::Group &group=cached->virtualModel.Groups()[entry.group];
    const Mdl44Sequence::Sequence &seq=group.sequences.sequences[entry.index];
    for (int pass=0;pass<2;++pass)
    {
        if (pass==1)
        {
            std::vector<Mdl44IK::Target> rules;
            if (!Mdl44CollectSequenceIKTargets(cached,sequence,cycle,pose,poseCount,rules) ||
                !Mdl44IK::AccumulateLayerTargets(rules,weight,targets)) return false;
        }
        for(size_t i=0;i<seq.layers.size();++i)
        {
            const Mdl44Sequence::Layer &layer=seq.layers[i];
            const bool local=(layer.flags & 0x1000)!=0;
            if (!layer.validTiming || local!=(pass==0) || (local && !(seq.flags & 0x0200))) continue;
            if (layer.sequence<0 || static_cast<size_t>(layer.sequence)>=group.masterSequence.size()) return false;
            const size_t child=group.masterSequence[layer.sequence];
            if (child>=cached->virtualModel.Sequences().size()) return false;
            float value=0;
            if (!local && (layer.flags & 0x4000))
            {
                const Mdl44Virtual::Entry &childEntry=cached->virtualModel.Sequences()[child];
                const Mdl44Virtual::Group &childGroup=cached->virtualModel.Groups()[childEntry.group];
                if (layer.pose>=0 && static_cast<size_t>(layer.pose)<childGroup.masterPose.size())
                {
                    const int master=childGroup.masterPose[layer.pose];
                    const std::vector<Mdl44Blend::PoseParameter> &desc=cached->virtualModel.PoseParameters();
                    if (master>=0 && static_cast<size_t>(master)<desc.size())
                    {
                        const float normalized=pose && static_cast<unsigned int>(master)<poseCount ? pose[master] : 0;
                        value=desc[master].start+normalized*(desc[master].end-desc[master].start);
                    }
                }
            }
            float childCycle,childWeight;
            if (!Mdl44Sequence::LayerTiming(layer,cycle,local ? 1.0f : weight,value,local,childCycle,childWeight)) return false;
            if (childWeight>0 && !Mdl44CollectIKWithLayers(cached,static_cast<int>(child),childCycle,childWeight,pose,poseCount,targets,depth+1)) return false;
        }
    }
    return true;
}
bool Mdl44ModelInfo::ChainKneeDirection(const model_t *model,const int bones[3],float direction[3]) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !cached->ikValid || !bones || !direction) return false;
    const Mdl44IK::Chain *match=NULL;
    for(size_t i=0;i<cached->ikChains.size();++i)
    {
        const Mdl44IK::Chain &chain=cached->ikChains[i];
        if(chain.links.size()!=3 || chain.links[0].bone!=bones[0] || chain.links[1].bone!=bones[1] || chain.links[2].bone!=bones[2]) continue;
        if(match) return false; // Bone-only lookup must never choose an ambiguous chain.
        match=&chain;
    }
    if(!match) return false;
    std::memcpy(direction,match->links[0].kneeDirection,3*sizeof(float)); return true;
}
int Mdl44ModelInfo::GroundIKTargets(const model_t *model,int sequence,float cycle,const float *pose,unsigned int poseCount,
                                   Studio44GroundIKTarget *out,unsigned int capacity) const
{
    return LayeredGroundIKTargets(model,sequence,cycle,pose,poseCount,NULL,0,out,capacity);
}
int Mdl44ModelInfo::LayeredGroundIKTargets(const model_t *model,int sequence,float cycle,const float *pose,unsigned int poseCount,
    const Studio44Layer *layers,unsigned int layerCount,Studio44GroundIKTarget *out,unsigned int capacity) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || (capacity && !out) || !cached->ikValid || layerCount>8 || (layerCount && !layers)) return -1;
    std::vector<Mdl44IK::Target> targets;
    if (!Mdl44CollectIKWithLayers(cached,sequence,cycle,1.0f,pose,poseCount,targets,0)) return -1;
    for (unsigned int i=0;i<layerCount;++i)
    {
        if (layers[i].weight<=0) continue;
        if (!Mdl44CollectIKWithLayers(cached,layers[i].sequence,layers[i].cycle,layers[i].weight,pose,poseCount,targets,0)) return -1;
    }
    int count=0;
    for(size_t i=0;i<targets.size();++i)
    {
        const Mdl44IK::Target &target=targets[i];
        if (target.type!=Mdl44IK::Ground || target.weight<=0 || target.slot<0 ||
            target.chain<0 || static_cast<size_t>(target.chain)>=cached->ikChains.size()) continue;
        const Mdl44IK::Chain &chain=cached->ikChains[target.chain];
        if (chain.links.size()!=3) continue;
        if (static_cast<unsigned int>(count)<capacity)
        {
            Studio44GroundIKTarget &dst=out[count];
            for(int j=0;j<3;++j) dst.bones[j]=chain.links[j].bone;
            dst.slot=target.slot; dst.weight=target.weight; dst.latched=target.latched;
            dst.height=target.height; dst.radius=target.radius; dst.floor=target.floor;
            std::memcpy(dst.errorPosition,target.error.position,sizeof(dst.errorPosition));
            std::memcpy(dst.errorRotation,target.error.rotation,sizeof(dst.errorRotation));
        }
        ++count;
    }
    return count;
}
static bool Mdl44SequenceUsesPose(Mdl44CachedModel *cached,int sequence,int parameter)
{
    if(parameter<0) return false; Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    for(int axis=0;axis<2;++axis) { int local=grid.axis[axis].parameter; if(local>=0 && static_cast<size_t>(local)<group->masterPose.size() && group->masterPose[local]==parameter) return true; }
    return false;
}
static bool Mdl44SequenceInfoForPose(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,int &flags,float &duration)
{
    Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    flags=seq->flags; std::vector<float> local(group->masterPose.size(),0.0f);
    for(size_t i=0;i<local.size();++i) if(pose && group->masterPose[i]>=0 && static_cast<unsigned int>(group->masterPose[i])<count) local[i]=pose[group->masterPose[i]];
    Mdl44Blend::Weights weights; if(!Mdl44Blend::Calculate(grid,local.empty()?NULL:&local[0],local.size(),weights)) return false;
    float cps=0.0f;
    for(int i=0;i<4;++i) if(weights.weight[i]>0) {
        if(weights.animation[i]>=seq->animations.size() || seq->animations[weights.animation[i]]>=group->animations.clips.size()) return false;
        const Mdl44Animation::Descriptor &clip=group->animations.clips[seq->animations[weights.animation[i]]];
        if(clip.frames>1 && clip.fps>0) cps+=weights.weight[i]*clip.fps/(clip.frames-1);
    }
    duration=cps>0 ? 1.0f/cps : 0.0f; return true;
}


static bool Mdl44SequenceMovement(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float from,float to,float *delta,float &yaw)
{
    if(!delta) return false;
    delta[0]=delta[1]=delta[2]=yaw=0;
    Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group); Mdl44Movement::Motion result;
    if(!source || !Mdl44Movement::Sequence(source->Data(),source->Size(),*group,*seq,grid,pose,count,from,to,result)) return false;
    for(int i=0;i<3;++i) delta[i]=result.position[i]; yaw=result.yaw; return true;
}

static bool Mdl44SequenceVelocity(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float cycle,float *velocity)
{
    Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group);
    return source && Mdl44Movement::SequenceVelocity(source->Data(),source->Size(),*group,*seq,grid,pose,count,cycle,velocity);
}
static bool Mdl44SequenceDistanceCycle(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float distance,float &cycle)
{
    Mdl44Blend::Grid grid; const Mdl44Virtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group);
    return source && Mdl44Movement::SequenceDistanceCycle(source->Data(),source->Size(),*group,*seq,grid,pose,count,distance,cycle);
}

// Attachment indices refer to the merged virtual model. The local matrix is
// retained from its source group; its bone is remapped to the root skeleton.
static bool Mdl44VirtualAttachment(Mdl44CachedModel *cached, int index,
                                   const Mdl44Virtual::Attachment *&attachment, int &bone)
{
    return cached && index>=0 && cached->virtualModel.GetAttachment(static_cast<size_t>(index),attachment,bone);
}
bool Mdl44ModelInfo::AttachmentBone(const model_t *model, int attachment, int &bone) const
{
    const Mdl44Virtual::Attachment *record; int rootBone;
    if (!Mdl44VirtualAttachment(FindOrLoadCached44(model),attachment,record,rootBone)) return false;
    bone=rootBone; return true;
}
int Mdl44ModelInfo::AttachmentFlags(const model_t *model, int attachment) const
{
    const Mdl44Virtual::Attachment *record; int bone;
    return Mdl44VirtualAttachment(FindOrLoadCached44(model),attachment,record,bone) ? record->flags : 0;
}
bool Mdl44ModelInfo::AttachmentLocalTransform(const model_t *model, int attachment, float *output) const
{
    const Mdl44Virtual::Attachment *record; int bone;
    if (!output || !Mdl44VirtualAttachment(FindOrLoadCached44(model),attachment,record,bone)) return false;
    std::memcpy(output,record->local,sizeof(record->local)); return true;
}
bool Mdl44ModelInfo::AttachmentPositionInBoneSpace(const model_t *model, int attachment, int bone, float *position) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); const Mdl44Virtual::Attachment *record; int masterBone;
    if (!position || !cached || cached->virtualModel.Groups().empty() || !Mdl44VirtualAttachment(cached,attachment,record,masterBone)) return false;
    Mdl44Binding::Matrix local; std::memcpy(local.m,record->local,sizeof(local.m));
    return Mdl44Binding::AttachmentPositionInBoneSpace(cached->virtualModel.Groups()[0].skeleton,masterBone,bone,local,position);
}
int Mdl44ModelInfo::FindAttachment(const model_t *model, const char *name) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); if (!cached || !name) return -1;
    for(size_t i=0;i<cached->virtualModel.Attachments().size();++i)
    {
        const Mdl44Virtual::Attachment *record; int bone;
        if (cached->virtualModel.GetAttachment(i,record,bone) && !Q_stricmp(record->name.c_str(),name)) return static_cast<int>(i);
    }
    return -1;
}
int Mdl44ModelInfo::FindMatchingAttachments(const model_t *model, const char *substring, int *out, unsigned int capacity) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !substring || (capacity && !out)) return 0;
    int count=0;
    for(size_t i=0;i<cached->virtualModel.Attachments().size();++i)
    {
        const Mdl44Virtual::Attachment *record; int bone;
        if (!cached->virtualModel.GetAttachment(i,record,bone) || !std::strstr(record->name.c_str(),substring)) continue;
        if (static_cast<unsigned int>(count)<capacity) out[count]=static_cast<int>(i);
        ++count;
    }
    return count;
}
static bool Mdl44ApplySequence(Mdl44CachedModel *cached, int sequence, float cycle, float weight,
                               const float *poseParameters, unsigned int poseCount, std::vector<Mdl44Animation::LocalPose> &pose);
static bool Mdl44SampleBonePose(Mdl44CachedModel *cached, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, std::vector<Mdl44Animation::LocalPose> &pose)
{
    if (!cached || cached->virtualModel.Groups().empty() || layerCount>8 || (layerCount && !layers)) return false;
    const Mdl44Skeleton::Skeleton &skeleton=cached->virtualModel.Groups()[0].skeleton;
    Mdl44GroupSource *src=Mdl44GetGroupSource(cached,0); if (!src) return false;
    pose.resize(skeleton.bones.size());
    for(size_t i=0;i<skeleton.bones.size();++i) {
        std::memcpy(pose[i].position,skeleton.bones[i].position,sizeof(pose[i].position));
        std::memcpy(pose[i].rotation,skeleton.bones[i].quaternion,sizeof(pose[i].rotation));
    }
    Mdl44ApplySequence(cached,sequence,cycle,1.0f,poseParameters,poseCount,pose);
    if (layers && layerCount<=8) for(unsigned int i=0;i<layerCount;++i)
        Mdl44ApplySequence(cached,layers[i].sequence,layers[i].cycle,layers[i].weight,poseParameters,poseCount,pose);
    return Mdl44Controllers::Apply(cached->nativeModel->Data(),cached->nativeModel->Size(),*cached->nativeModel->Header(),controllers,controllerCount,pose);
}

CON_COMMAND( mdl44_ik_solve_check, "Test a model's IK chain against an offset target without changing the model." )
{
    if (Cmd_Argc()!=6 && Cmd_Argc()!=8) { Msg("Usage: mdl44_ik_solve_check model chain dx dy dz [sequence cycle]\n"); return; }
    char *end=NULL; const long index=strtol(Cmd_Argv(2),&end,10);
    if (!end || *end || end==Cmd_Argv(2) || index<0) { Msg("Invalid chain index\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        if (!cached->ikValid || static_cast<size_t>(index)>=cached->ikChains.size()) { Msg("IK chain not found\n"); return; }
        const Mdl44IK::Chain &chain=cached->ikChains[index];
        if (chain.links.size()!=3) { Msg("IK chain does not have three links\n"); return; }
        const int sequence=Cmd_Argc()==8 ? s_Mdl44ModelInfo.FindSequence(cached->identity,Cmd_Argv(6)) : 0;
        const float cycle=Cmd_Argc()==8 ? static_cast<float>(atof(Cmd_Argv(7))) : 0.0f;
        if (sequence<0 || !std::isfinite(cycle)) { Msg("Invalid sequence or cycle\n"); return; }
        std::vector<Mdl44Animation::LocalPose> pose;
        const Mdl44Skeleton::Skeleton &skeleton=cached->virtualModel.Groups()[0].skeleton;
        std::vector<Mdl44Binding::Matrix> skin,bones;
        if (!Mdl44SampleBonePose(cached,0.0f,sequence,cycle,NULL,0,NULL,0,NULL,0,pose) ||
            !Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&bones)) { Msg("Cannot build model pose\n"); return; }
        Mdl44IK::Point target=Mdl44IK::Column(bones[chain.links[2].bone],3);
        target.x+=static_cast<float>(atof(Cmd_Argv(3))); target.y+=static_cast<float>(atof(Cmd_Argv(4))); target.z+=static_cast<float>(atof(Cmd_Argv(5)));
        if (!Mdl44IK::SolveTwoBone(chain.links[0].bone,chain.links[1].bone,chain.links[2].bone,target,bones))
        { Msg("IK solve unavailable for %s\n",chain.name.c_str()); return; }
        const Mdl44IK::Point result=Mdl44IK::Column(bones[chain.links[2].bone],3);
        Msg("IK %s solved endpoint %.3f %.3f %.3f (target %.3f %.3f %.3f)\n",chain.name.c_str(),result.x,result.y,result.z,target.x,target.y,target.z);
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_ik_ground_check, "Trace and solve ground IK for a model pose without changing the model." )
{
    if (Cmd_Argc()!=7) { Msg("Usage: mdl44_ik_ground_check model sequence cycle x y z\n"); return; }
    for (Mdl44ModelCache::iterator entry = s_Mdl44Models.begin(); entry != s_Mdl44Models.end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const int sequence=s_Mdl44ModelInfo.FindSequence(cached->identity,Cmd_Argv(2));
        const float cycle=static_cast<float>(atof(Cmd_Argv(3)));
        std::vector<Mdl44IK::Target> targets; std::vector<Mdl44Animation::LocalPose> pose;
        std::vector<Mdl44Binding::Matrix> skin,bones;
        if (sequence<0 || !cached->ikValid || !Mdl44CollectSequenceIKTargets(cached,sequence,cycle,NULL,0,targets) ||
            !Mdl44SampleBonePose(cached,0.0f,sequence,cycle,NULL,0,NULL,0,NULL,0,pose) ||
            !Mdl44Binding::BuildSkinMatrices(cached->virtualModel.Groups()[0].skeleton,pose,skin,&bones) || !g_pEngineTraceClient)
        { Msg("Cannot prepare ground IK\n"); return; }
        Mdl44Binding::Matrix root={}; root.m[0][0]=root.m[1][1]=root.m[2][2]=1;
        for(int j=0;j<3;++j) root.m[j][3]=static_cast<float>(atof(Cmd_Argv(4+j)));
        for(size_t j=0;j<bones.size();++j) bones[j]=Mdl44Binding::Multiply(root,bones[j]);
        for(size_t j=0;j<targets.size();++j)
        {
            const Mdl44IK::Target &target=targets[j];
            if (target.type!=Mdl44IK::Ground || target.chain<0 || static_cast<size_t>(target.chain)>=cached->ikChains.size()) continue;
            const Mdl44IK::Chain &chain=cached->ikChains[target.chain];
            if (chain.links.size()!=3 || chain.links[2].bone<0 || static_cast<size_t>(chain.links[2].bone)>=bones.size()) continue;
            Mdl44IK::GroundProbe probe;
            if (!Mdl44IK::BuildGroundProbe(root,bones[chain.links[2].bone],target,probe)) continue;
            const Vector start(probe.start.x,probe.start.y,probe.start.z), end(probe.end.x,probe.end.y,probe.end.z);
            Ray_t ray; ray.Init(start,end,Vector(-probe.radius,-probe.radius,0),Vector(probe.radius,probe.radius,probe.radius*2));
            CTraceFilterWorldOnly filter; trace_t trace; g_pEngineTraceClient->TraceRay(ray,MASK_SOLID,&filter,&trace);
            if (trace.startsolid || trace.fraction>=1.0f) { Msg("IK %s: no usable ground contact\n",chain.name.c_str()); continue; }
            Mdl44Binding::Matrix goal;
            const Mdl44IK::Point hit={trace.endpos.x,trace.endpos.y,trace.endpos.z}, normal={trace.plane.normal.x,trace.plane.normal.y,trace.plane.normal.z};
            if (!Mdl44IK::GroundFootTarget(probe,hit,normal,true,goal) ||
                !Mdl44IK::SolveTwoBone(chain.links[0].bone,chain.links[1].bone,chain.links[2].bone,Mdl44IK::Column(goal,3),bones))
            { Msg("IK %s: contact found, solve failed\n",chain.name.c_str()); continue; }
            const Mdl44IK::Point result=Mdl44IK::Column(bones[chain.links[2].bone],3);
            Msg("IK %s: ground %.3f, solved foot %.3f %.3f %.3f\n",chain.name.c_str(),trace.endpos.z,result.x,result.y,result.z);
        }
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

bool Mdl44ModelInfo::LocalBonePoses(const model_t *model, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *positions, float *rotations, unsigned int capacity, unsigned int &count) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !positions || !rotations || cached->virtualModel.Groups().empty() ||
        cached->virtualModel.Groups()[0].skeleton.bones.size()>capacity) return false;
    std::vector<Mdl44Animation::LocalPose> local;
    return Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,local) &&
        Mdl44Binding::CopyLocalPoses(local,positions,rotations,capacity,count);
}

bool Mdl44ModelInfo::BoneTransform(const model_t *model, int bone, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *output) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !output || cached->virtualModel.Groups().empty()) return false;
    const Mdl44Skeleton::Skeleton &skeleton=cached->virtualModel.Groups()[0].skeleton;
    if (bone<0 || static_cast<size_t>(bone)>=skeleton.bones.size()) return false;
    std::vector<Mdl44Animation::LocalPose> pose;
    if (!Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,pose)) return false;
    std::vector<int> chain;
    for (int b=bone; b>=0; b=skeleton.bones[b].parent) {
        if (static_cast<size_t>(b)>=skeleton.bones.size() || chain.size()>=skeleton.bones.size()) return false;
        chain.push_back(b);
    }
    Mdl44Binding::Matrix world={}; world.m[0][0]=world.m[1][1]=world.m[2][2]=1;
    while(!chain.empty()) {
        const int current=chain.back(); chain.pop_back();
        Mdl44Binding::Matrix local; if (!Mdl44Binding::LocalMatrix(pose[current],local)) return false;
        world=Mdl44Binding::Multiply(world,local);
    }
    std::memcpy(output,world.m,sizeof(world.m)); return true;
}

bool Mdl44ModelInfo::BoneTransforms(const model_t *model, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *matrices, unsigned int capacity, unsigned int &count) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !matrices || cached->virtualModel.Groups().empty()) return false;
    const Mdl44Skeleton::Skeleton &skeleton=cached->virtualModel.Groups()[0].skeleton;
    if (skeleton.bones.size()>capacity) return false;
    std::vector<Mdl44Animation::LocalPose> pose;
    if (!Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,pose)) return false;
    std::vector<Mdl44Binding::Matrix> skin, world;
    if (!Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&world)) return false;
    for(size_t i=0;i<world.size();++i) std::memcpy(matrices+i*12,world[i].m,sizeof(world[i].m));
    count=static_cast<unsigned int>(world.size()); return true;
}

bool Mdl44ModelInfo::AttachmentTransform(const model_t *model, int attachment, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *output) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); const Mdl44Virtual::Attachment *record; int bone;
    if (!output || !Mdl44VirtualAttachment(cached,attachment,record,bone)) return false;
    Mdl44Binding::Matrix world;
    if (!BoneTransform(model,bone,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,&world.m[0][0])) return false;
    Mdl44Binding::Matrix local;
    if (!AttachmentLocalTransform(model,attachment,&local.m[0][0])) return false;
    world=Mdl44Binding::Multiply(world,local); std::memcpy(output,world.m,sizeof(world.m)); return true;
}

// Apply the same SE2007 eye and mouth setup to every animated MDL 44 model.
static void Studio44PrepareFace(Mdl44CachedModel *cached, const float *transform,
    const std::vector<Mdl44Binding::Matrix> &animatedBones, const float *viewTarget,
    bool haveFlex, std::vector<float> &flexResult,
    std::vector<Studio44EyeState> &eyeStates, Studio44MouthState &mouthState)
{
        if(cached && cached->flexValid)
        {
            eyeStates.resize(cached->flex.eyes.size());
            Mdl44Binding::Matrix modelToWorld; std::memcpy(modelToWorld.m,transform,sizeof(modelToWorld.m));
            if(!cached->flex.mouths.empty())
            {
                const Mdl44Flex::Mouth &mouth=cached->flex.mouths[0];
                if(static_cast<size_t>(mouth.bone)<animatedBones.size())
                {
                    const Mdl44Binding::Matrix world=Mdl44Binding::Multiply(modelToWorld,animatedBones[mouth.bone]);
                    if (g_pStudioRender)
                    {
                        StudioMouthInput input={}; std::memcpy(input.bone,world.m,sizeof(input.bone));
                        std::memcpy(input.forward,mouth.forward,sizeof(input.forward));
                        input.flexWeight=haveFlex ? flexResult[mouth.flexdesc] : 0.0f;
                        StudioMouthOutput output; g_pStudioRender->ComputeMouth(input,output);
                        mouthState.forward.Init(output.forward[0],output.forward[1],output.forward[2]);
                        mouthState.illumination=output.illumination; mouthState.valid=true;
                    }
                }
            }
            // C_BaseFlex supplies the attachment-space adjusted target, as in SE2007.
            const float *eyeTarget=viewTarget;
            for(size_t i=0;i<eyeStates.size();++i)
            {
                const Mdl44Flex::Eye &eye=cached->flex.eyes[i];
                eyeStates[i].valid=false;
                if(eye.bone>=0 && static_cast<size_t>(eye.bone)<animatedBones.size())
                {
                    const Mdl44Binding::Matrix eyeBone=Mdl44Binding::Multiply(modelToWorld,animatedBones[eye.bone]);
                    if(Studio44EyeProjection(eye,eyeBone,eyeTarget,eyeStates[i]) && haveFlex)
                    {
                        float localUp[3]={}, localForward[3]={};
                        for(int j=0;j<3;++j) for(int r=0;r<3;++r)
                        {
                            localUp[j]+=eyeBone.m[r][j]*eyeStates[i].worldUp[r];
                            localForward[j]+=eyeBone.m[r][j]*eyeStates[i].worldForward[r];
                        }
                        StudioEyelidInput input={}; input.radius=eye.radius; input.nonFACS=eye.nonFACS;
                        std::memcpy(input.up,eye.up,sizeof(input.up));
                        std::memcpy(input.upper,eye.upper,sizeof(input.upper)); std::memcpy(input.lower,eye.lower,sizeof(input.lower));
                        std::memcpy(input.upperTarget,eye.upperTarget,sizeof(input.upperTarget)); std::memcpy(input.lowerTarget,eye.lowerTarget,sizeof(input.lowerTarget));
                        input.upperLid=eye.upperLid; input.lowerLid=eye.lowerLid;
                        g_pStudioRender->ComputeEyelids(input,localUp,localForward,flexResult.empty()?NULL:&flexResult[0],static_cast<unsigned int>(flexResult.size()));
                    }
                }
            }
        }

}

static bool Mdl44AnimatedEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body,
                                    int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount,
                                    const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Mdl44DrawPass pass, const float *worldBones, unsigned int boneCount, void *proxyData);
static void Mdl44AnimatedEntityShutdown();
static void Mdl44AnimatedEntityReleaseGpu();
static bool Mdl44RigidEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, const float *lightingOffset, Mdl44DrawPass pass, void *proxyData);
static bool Mdl44RigidEntityBounds(const char *name, float *mins, float *maxs);
static void Mdl44RigidEntityReleaseGpu();
static void Mdl44RigidEntityShutdown();

// Optional gesture preview; ordinary G-Man rendering uses the shared model path.
static ConVar r_mdl44_gman_gesture("r_mdl44_gman_gesture", "", 0, "Preview a G-Man gesture by name (not VCD playback).");
static ConVar r_mdl44_gman_gesture_cycle("r_mdl44_gman_gesture_cycle", "-1", 0, "G-Man gesture cycle 0..1; -1 plays a loop.");
class Mdl44EntityPreview : public IMdl44EntityPreview
{
public:
    Mdl44EntityPreview() : m_gpu(NULL), m_attempted(false), m_valid(false), m_logged(false), m_gestureAttempted(false), m_gestureValid(false) {}
    void ReleaseGpu() { delete m_gpu; m_gpu=NULL; }
    void Shutdown()
    {
        ReleaseGpu(); m_model.Clear(); m_mdl.clear(); m_ani.clear();
        m_skeleton=Mdl44Skeleton::Skeleton(); m_anims=Mdl44Animation::Animations(); m_sequences=Mdl44Sequence::Data();
        m_gestureMdl.clear(); m_gestureAni.clear(); m_gestureMap.clear(); m_gestureName.clear(); m_loggedSceneLayers.clear();
        m_gestureSkeleton=Mdl44Skeleton::Skeleton(); m_gestureAnims=Mdl44Animation::Animations(); m_gestureSequences=Mdl44Sequence::Data();
        m_attempted=false; m_valid=false; m_logged=false; m_gestureAttempted=false; m_gestureValid=false;
    }
    virtual bool IsOccluded(const float *mins, const float *maxs)
    {
        if (!mins || !maxs) return false;
        const Vector worldMins(mins[0], mins[1], mins[2]);
        const Vector worldMaxs(maxs[0], maxs[1], maxs[2]);
        if (!worldMins.IsValid() || !worldMaxs.IsValid() ||
            worldMins.x > worldMaxs.x || worldMins.y > worldMaxs.y || worldMins.z > worldMaxs.z) return false;
        return OcclusionSystem()->IsOccluded(worldMins, worldMaxs);
    }
    virtual bool Draw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, float time,
                      int sequenceIndex, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount)
    { return DrawWithPass(identity,name,transform,skin,body,time,sequenceIndex,cycle,layers,layerCount,flexWeights,flexCount,viewTarget,lightingOffset,poseParameters,poseCount,controllers,controllerCount,STUDIO44_DRAW_ALL); }
    virtual bool DrawWithPass(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, float time,
                      int sequenceIndex, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass drawPass)
    { return DrawWithBones(identity,name,transform,skin,body,time,sequenceIndex,cycle,layers,layerCount,flexWeights,flexCount,viewTarget,lightingOffset,poseParameters,poseCount,controllers,controllerCount,drawPass,NULL,0); }
    virtual bool DrawWithBones(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, float time,
                      int sequenceIndex, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass drawPass, const float *worldBones, unsigned int boneCount)
    { return DrawWithBonesAndProxy(identity,name,transform,skin,body,time,sequenceIndex,cycle,layers,layerCount,flexWeights,flexCount,viewTarget,lightingOffset,poseParameters,poseCount,controllers,controllerCount,drawPass,worldBones,boneCount,NULL); }
    virtual bool DrawWithBonesAndProxy(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, float time,
                      int sequenceIndex, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass drawPass, const float *worldBones, unsigned int boneCount, void *proxyData)
    {
        if (!name || !transform || drawPass<STUDIO44_DRAW_ALL || drawPass>STUDIO44_DRAW_SHADOW || (!worldBones && boneCount)) return false;
        const Mdl44DrawPass pass=drawPass==STUDIO44_DRAW_SHADOW ? MDL44_DRAW_SHADOW : drawPass==STUDIO44_DRAW_OPAQUE ? MDL44_DRAW_OPAQUE : drawPass==STUDIO44_DRAW_TRANSLUCENT ? MDL44_DRAW_TRANSLUCENT : MDL44_DRAW_ALL;
        if (worldBones || _stricmp(name,"models/gman_high.mdl") || !*r_mdl44_gman_gesture.GetString())
            return Mdl44AnimatedEntityDraw(identity,name,transform,skin,body,sequenceIndex,cycle,layers,layerCount,flexWeights,flexCount,viewTarget,lightingOffset,poseParameters,poseCount,controllers,controllerCount,pass,worldBones,boneCount,proxyData) ||
                   (!worldBones && Mdl44RigidEntityDraw(identity,name,transform,skin,body,lightingOffset,pass,proxyData));
        if (!m_attempted)
        {
            m_attempted=true;
            if (!ReadModelFile44(name,m_mdl) || !Mdl44Skeleton::Parse(m_mdl.data(),m_mdl.size(),m_skeleton) ||
                !Mdl44Animation::Parse(m_mdl.data(),m_mdl.size(),m_anims) || m_anims.clips.empty() ||
                !Mdl44Sequence::Parse(m_mdl.data(),m_mdl.size(),m_sequences) || m_sequences.sequences.empty() ||
                !LoadModelGeometry44(name,m_model,false,identity))
            { Warning("MDL 44 G-Man preview: unable to load model or animation data\n"); return false; }
            ReadModelFile44("models/gman_high.ani",m_ani); m_valid=true;
        }
        if (!m_valid) return false;
        // The idle sequence references a local animation; sequence indices are
        // not animation indices, especially for included models.
        const Mdl44Sequence::Sequence *sequence=Mdl44Sequence::Find(m_sequences,"idle_subtle");
        if (!sequence || sequence->animations.size()!=1 || sequence->animations[0]>=m_anims.clips.size()) return false;
        const Mdl44Animation::Descriptor &clip=m_anims.clips[sequence->animations[0]];
        Mdl44Animation::Data data;
        std::vector<Mdl44Animation::LocalPose> pose;
        std::vector<Mdl44Binding::Matrix> matrices, animatedBones;
        const int frame=std::isfinite(time) && time>0 ? static_cast<int>(std::fmod(double(time)*clip.fps,clip.frames)) : 0;
        if (!Mdl44Animation::Resolve(m_mdl.data(),m_mdl.size(),m_ani.empty()?NULL:m_ani.data(),m_ani.size(),m_anims,clip,data) ||
            !Mdl44Animation::SamplePose(data,clip,m_skeleton,frame,pose)) return false;
        const char *gesture=r_mdl44_gman_gesture.GetString();
        if (gesture && *gesture)
        {
            if (!m_gestureAttempted)
            {
                m_gestureAttempted=true;
                m_gestureValid=ReadModelFile44("models/Gman_gestures.mdl",m_gestureMdl) &&
                    ReadModelFile44("models/Gman_gestures.ani",m_gestureAni) &&
                    Mdl44Skeleton::Parse(m_gestureMdl.data(),m_gestureMdl.size(),m_gestureSkeleton) &&
                    Mdl44Animation::Parse(m_gestureMdl.data(),m_gestureMdl.size(),m_gestureAnims) &&
                    Mdl44Sequence::Parse(m_gestureMdl.data(),m_gestureMdl.size(),m_gestureSequences) &&
                    Mdl44Sequence::MapBones(m_skeleton,m_gestureSkeleton,m_gestureMap);
            }
            const Mdl44Sequence::Sequence *g=m_gestureValid ? Mdl44Sequence::Find(m_gestureSequences,gesture) : NULL;
            bool ok=false;
            if (g)
            {
                float cycle=r_mdl44_gman_gesture_cycle.GetFloat();
                if(cycle<0 && g->animations.size()==1 && g->animations[0]<m_gestureAnims.clips.size())
                {
                    const Mdl44Animation::Descriptor &gestureClip=m_gestureAnims.clips[g->animations[0]];
                    const float duration=gestureClip.fps>0 ? (gestureClip.frames-1)/gestureClip.fps : 0;
                    cycle=duration>0 && std::isfinite(time) && time>0 ? static_cast<float>(std::fmod(time/duration,1.0)) : 0;
                }
                Mdl44Pose::Source source={m_gestureMdl.data(),m_gestureAni.data(),m_gestureMdl.size(),m_gestureAni.size(),
                    &m_gestureSkeleton,&m_gestureAnims,&m_gestureSequences,&m_gestureMap};
                ok=Mdl44Pose::Accumulate(source,static_cast<size_t>(g-&m_gestureSequences.sequences[0]),cycle,1.0f,pose);
            }
            if (m_gestureName!=gesture)
            {
                if (ok) Msg("MDL 44 G-Man gesture preview: %s\n",gesture);
                else Warning("MDL 44 G-Man gesture preview: cannot evaluate %s\n",gesture);
                m_gestureName=gesture;
            }
        }
        else m_gestureName.clear();
        // Networked overlays use the same virtual sequence table as the server.
        Mdl44CachedModel *cached=FindCached44(identity);
        if(cached && layers && layerCount<=8)
        {
            for(unsigned int i=0;i<layerCount;++i)
            {
                const Studio44Layer &layer=layers[i];
                if(layer.sequence<0 || static_cast<size_t>(layer.sequence)>=cached->virtualModel.Sequences().size()) continue;
                const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[layer.sequence];
                const Mdl44Virtual::Group &group=cached->virtualModel.Groups()[entry.group];
                if(Mdl44ApplySequence(cached,layer.sequence,layer.cycle,layer.weight,poseParameters,poseCount,pose))
                {
                    bool logged=false; for(size_t j=0;j<m_loggedSceneLayers.size();++j) if(m_loggedSceneLayers[j]==layer.sequence) logged=true;
                    if(!logged) { Msg("MDL 44 scene layer: %s\n",group.sequences.sequences[entry.index].label.c_str()); m_loggedSceneLayers.push_back(layer.sequence); }
                }
            }
        }
        if (cached && !Mdl44Controllers::Apply(cached->nativeModel->Data(),cached->nativeModel->Size(),*cached->nativeModel->Header(),controllers,controllerCount,pose)) return false;
        if (!Mdl44Binding::BuildSkinMatrices(m_skeleton,pose,matrices,&animatedBones) || matrices.empty()) return false;
        if (!m_gpu)
        {
            IStudioRender *renderer = g_pStudioRender;
            if (!renderer || !materialSystemInterface) return false;
            Studio44MeshOwner *gpu=new Studio44MeshOwner(renderer); size_t skipped=0;
            if (!UploadStaticModel44(m_model,*gpu,skipped,true,cached && cached->flexValid ? &cached->flex : NULL) || skipped) { delete gpu; return false; }
            m_gpu=gpu;
        }
        // The native preview bypasses CModelRender::StudioSetupLighting, so
        // set the same ambient cube and local world lights before drawing.
        if (cached && g_pStudioRender && materialSystemInterface)
        {
            Vector position;
            for(int r=0;r<3;++r)
                position[r]=transform[r*4+3] + transform[r*4]*cached->nativeModel->Header()->illumposition[0] +
                    transform[r*4+1]*cached->nativeModel->Header()->illumposition[1] + transform[r*4+2]*cached->nativeModel->Header()->illumposition[2];
            LightingState_t lighting;
            ITexture *cubemap=LightcacheGet(position,lighting);
            if (cubemap) materialSystemInterface->BindLocalCubemap(cubemap);
            if (mat_fullbright.GetInt()==1)
            {
                Vector white[6]; for(int i=0;i<6;++i) white[i].Init(1,1,1);
                materialSystemInterface->SetAmbientLight(1,1,1);
                g_pStudioRender->SetAmbientLightColors(white,white);
                g_pStudioRender->SetLocalLights(0,NULL);
            }
            else
            {
                g_pStudioRender->SetAmbientLightColors(lighting.r_boxcolor,lighting.totalboxcolor);
                materialSystemInterface->SetAmbientLight(0,0,0);
                LightDesc_t lights[MAXLOCALLIGHTS]; int count=0;
                for(int i=0;i<lighting.numlights && count<MAXLOCALLIGHTS;++i)
                    if(WorldLightToMaterialLight(lighting.locallight[i],lights[count]))
                    {
                        const int style=lighting.locallight[i]->style;
                        const float scale=(style>=0 && style<256) ? g_lightmapScale * d_lightstylevalue[style] / 264.0f : 1.0f;
                        for(int j=0;j<3;++j) lights[count].m_Color[j]*=scale;
                        ++count;
                    }
                g_pStudioRender->SetLocalLights(count,lights);
            }
        }
        std::vector<float> flexResult;
        const bool haveFlex=cached && cached->flexValid && flexWeights &&
            Mdl44Flex::Evaluate(cached->flex,flexWeights,flexCount,flexResult);
        std::vector<Studio44EyeState> eyeStates;
        Studio44MouthState mouthState;
        Studio44PrepareFace(cached,transform,animatedBones,viewTarget,haveFlex,flexResult,eyeStates,mouthState);
        if (r_mdl44_eye_debug.GetBool() && !eyeStates.empty())
        {
            static float nextEyeLog=0;
            if(time>=nextEyeLog)
            {
                Msg("MDL 44 eyes: %u eyes, first valid %d, target %.1f %.1f %.1f\n",static_cast<unsigned>(eyeStates.size()),eyeStates[0].valid ? 1 : 0,
                    viewTarget ? viewTarget[0] : 0,viewTarget ? viewTarget[1] : 0,viewTarget ? viewTarget[2] : 0);
                nextEyeLog=time+2;
            }
        }
        if (!m_gpu->DrawSkinned(transform,skin,&matrices[0].m[0][0],static_cast<unsigned>(matrices.size()),
             cached && cached->flexValid ? &cached->flex : NULL, haveFlex ? &flexResult : NULL, &eyeStates, &mouthState, body,name,pass, cached && (cached->nativeModel->Header()->flags & STUDIOHDR_FLAGS_HASSHADOWLOD))) return false;
        if (!m_logged)
        {
            Msg("MDL 44 G-Man preview: sequence '%s', clip '%s' (%u hardware, %u software groups)\n",sequence->label.c_str(),clip.name.c_str(),
                static_cast<unsigned>(m_gpu->Count()-m_gpu->SoftwareCount()),static_cast<unsigned>(m_gpu->SoftwareCount()));
            m_logged=true;
        }
        return true;
    }
    virtual bool RigidBounds(const char *name, float *mins, float *maxs)
    { return Mdl44RigidEntityBounds(name,mins,maxs); }
private:
    Studio44MeshOwner *m_gpu;
    bool m_attempted, m_valid, m_logged;
    std::vector<unsigned char> m_mdl, m_ani;
    Mdl44::StudioModel m_model;
    Mdl44Skeleton::Skeleton m_skeleton;
    Mdl44Animation::Animations m_anims;
    Mdl44Sequence::Data m_sequences;
    bool m_gestureAttempted, m_gestureValid;
    std::vector<unsigned char> m_gestureMdl, m_gestureAni;
    Mdl44Skeleton::Skeleton m_gestureSkeleton;
    Mdl44Animation::Animations m_gestureAnims;
    Mdl44Sequence::Data m_gestureSequences;
    std::vector<int> m_gestureMap;
    std::string m_gestureName;
    std::vector<int> m_loggedSceneLayers;
};
static Mdl44EntityPreview s_Mdl44EntityPreview;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(Mdl44EntityPreview, IMdl44EntityPreview, MDL44_ENTITY_PREVIEW_VERSION, s_Mdl44EntityPreview);
static void *CreatePreviousMdl44EntityPreview() { return static_cast<IMdl44EntityPreview *>(&s_Mdl44EntityPreview); }
static InterfaceReg s_BonesMdl44EntityPreview(CreatePreviousMdl44EntityPreview,MDL44_ENTITY_PREVIEW_BONES_VERSION);
static InterfaceReg s_PreviousMdl44EntityPreview(CreatePreviousMdl44EntityPreview,MDL44_ENTITY_PREVIEW_PREVIOUS_VERSION);
static InterfaceReg s_CompatMdl44EntityPreview(CreatePreviousMdl44EntityPreview,MDL44_ENTITY_PREVIEW_COMPAT_VERSION);
static InterfaceReg s_LegacyMdl44EntityPreview(CreatePreviousMdl44EntityPreview,MDL44_ENTITY_PREVIEW_LEGACY_VERSION);
void Mdl44EntityPreviewReleaseGpu() { Mdl44AnimatedEntityReleaseGpu(); Mdl44RigidEntityReleaseGpu(); s_Mdl44EntityPreview.ReleaseGpu(); }
void Mdl44EntityPreviewShutdown() { Mdl44AnimatedEntityShutdown(); Mdl44RigidEntityShutdown(); s_Mdl44EntityPreview.Shutdown(); s_StudioModelBuffers.Prune(); s_Mdl44AnimationBuffers.Prune(); }

// GPU geometry belongs to the loader's model entry; poses remain per entity.
static void Mdl44AnimatedEntityReleaseGpu()
{
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
        it->second->animatedGpu.reset();
}
static void Mdl44AnimatedEntityShutdown()
{
    Mdl44AnimatedEntityReleaseGpu();
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
    {
        Mdl44CachedModel *model=it->second.get();
        model->animatedAttempted=false; model->animatedValid=false;
        model->animatedLogged=false; model->animatedPoseWarning=false;
    }
}
static bool Mdl44ApplySequence(Mdl44CachedModel *cached, int sequence, float cycle, float weight,
                               const float *poseParameters, unsigned int poseCount, std::vector<Mdl44Animation::LocalPose> &pose)
{
    if(!cached || sequence<0 || static_cast<size_t>(sequence)>=cached->virtualModel.Sequences().size()) return false;
    const Mdl44Virtual::Entry &entry=cached->virtualModel.Sequences()[sequence];
    const Mdl44Virtual::Group &group=cached->virtualModel.Groups()[entry.group];
    Mdl44GroupSource *bytes=Mdl44GetGroupSource(cached,entry.group); if(!bytes) return false;
    std::vector<float> local(group.masterPose.size(),0.0f);
    for(size_t i=0;i<local.size();++i) if(poseParameters && group.masterPose[i]>=0 && static_cast<unsigned int>(group.masterPose[i])<poseCount) local[i]=poseParameters[group.masterPose[i]];
    Mdl44Pose::Source source=bytes->PoseSource(group,local);
    source.masterSkeleton=&cached->virtualModel.Groups()[0].skeleton;
    source.masterIKChains=&cached->ikChains; source.masterIKChainMap=&group.masterIKChain;
    return Mdl44Pose::Accumulate(source,entry.index,clamp(cycle,0.0f,1.0f),clamp(weight,0.0f,1.0f),pose);
}
// SE2007 samples light in the reference space, then moves light positions
// back into the model's world space before shading. Keep the cached world
// lights untouched: they can be shared by other models.
static void Mdl44RestoreLightPosition(LightDesc_t &light, const float *lightingOffset)
{
    if (!lightingOffset || light.m_Type == MATERIAL_LIGHT_DIRECTIONAL) return;
    matrix3x4_t offset; std::memcpy(&offset[0][0],lightingOffset,sizeof(offset));
    Vector restored; VectorITransform(light.m_Position,offset,restored); light.m_Position=restored;
}
static bool Mdl44AnimatedEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body,
                                    int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount,
                                    const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Mdl44DrawPass pass, const float *worldBones, unsigned int boneCount, void *proxyData)
{
    Mdl44CachedModel *cached=FindCached44(identity);
    if(!cached || cached->virtualModel.Groups().empty()) return false;
    const Mdl44Skeleton::Skeleton &skeleton=cached->virtualModel.Groups()[0].skeleton;
    if(skeleton.bones.empty()) return false;
    if(!cached->animatedAttempted)
    {
        cached->animatedAttempted=true;
        const std::shared_ptr<const Mdl44::StudioModel> geometry=AcquireModelGeometry44(cached->originalName,identity,false);
        cached->animatedValid=geometry && geometry==cached->geometry;
        if(!cached->animatedValid) Warning("MDL 44 animated entity: unable to load geometry for %s\n",name);
    }
    if(!cached->animatedValid || !cached->geometry) return false;
    if(!cached->animatedGpu)
    {
        IStudioRender *renderer = g_pStudioRender;
        if(!renderer || !materialSystemInterface) return false;
        std::shared_ptr<Studio44MeshOwner> gpu(new Studio44MeshOwner(renderer)); size_t skipped=0;
        if(!UploadStaticModel44(*cached->geometry,*gpu,skipped,true,cached->flexValid ? &cached->flex : NULL) || skipped)
        { if(!cached->animatedPoseWarning) { Warning("MDL 44 animated entity: cannot upload %s\n",name); cached->animatedPoseWarning=true; } return false; }
        cached->animatedGpu=gpu;
    }
    bool animated=true;
    std::vector<Mdl44Binding::Matrix> matrices, animatedBones;
    if (worldBones)
    {
        if (!Mdl44Binding::BuildSkinMatricesFromWorld(skeleton,transform,worldBones,boneCount,matrices,animatedBones)) return false;
    }
    else
    {
        std::vector<Mdl44Animation::LocalPose> pose(skeleton.bones.size());
        for(size_t i=0;i<pose.size();++i) {
            std::memcpy(pose[i].position,skeleton.bones[i].position,sizeof(pose[i].position));
            std::memcpy(pose[i].rotation,skeleton.bones[i].quaternion,sizeof(pose[i].rotation));
        }
        animated=Mdl44ApplySequence(cached,sequence,cycle,1.0f,poseParameters,poseCount,pose);
        if(!animated && !cached->animatedPoseWarning) { Warning("MDL 44 animated entity: unsupported sequence %d for %s; using bind pose\n",sequence,name); cached->animatedPoseWarning=true; }
        if(layers && layerCount<=8) for(unsigned int i=0;i<layerCount;++i)
            Mdl44ApplySequence(cached,layers[i].sequence,layers[i].cycle,layers[i].weight,poseParameters,poseCount,pose);
        if (!Mdl44Controllers::Apply(cached->nativeModel->Data(),cached->nativeModel->Size(),*cached->nativeModel->Header(),controllers,controllerCount,pose) ||
            !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices,&animatedBones)) return false;
    }
    if (matrices.empty()) return false;
    if(pass!=MDL44_DRAW_SHADOW && g_pStudioRender && materialSystemInterface)
    {
        Vector position;
        for(int r=0;r<3;++r) position[r]=transform[r*4+3]+transform[r*4]*cached->nativeModel->Header()->illumposition[0]+
            transform[r*4+1]*cached->nativeModel->Header()->illumposition[1]+transform[r*4+2]*cached->nativeModel->Header()->illumposition[2];
        if(lightingOffset) { Vector adjusted; for(int r=0;r<3;++r) adjusted[r]=lightingOffset[r*4+3]+lightingOffset[r*4]*position.x+lightingOffset[r*4+1]*position.y+lightingOffset[r*4+2]*position.z; position=adjusted; }
        LightingState_t light; ITexture *cubemap=LightcacheGet(position,light);
        if(cubemap) materialSystemInterface->BindLocalCubemap(cubemap);
        if(mat_fullbright.GetInt()==1) {
            Vector white[6];for(int i=0;i<6;++i)white[i].Init(1,1,1);
            materialSystemInterface->SetAmbientLight(1,1,1);g_pStudioRender->SetAmbientLightColors(white,white);g_pStudioRender->SetLocalLights(0,NULL);
        } else {
            materialSystemInterface->SetAmbientLight(0,0,0);g_pStudioRender->SetAmbientLightColors(light.r_boxcolor,light.totalboxcolor);
            LightDesc_t lights[MAXLOCALLIGHTS];int count=0;
            for(int i=0;i<light.numlights && count<MAXLOCALLIGHTS;++i) if(WorldLightToMaterialLight(light.locallight[i],lights[count])) {
                Mdl44RestoreLightPosition(lights[count],lightingOffset);
                int style=light.locallight[i]->style;float scale=(style>=0 && style<256) ? g_lightmapScale*d_lightstylevalue[style]/264.0f : 1.0f;
                for(int j=0;j<3;++j)lights[count].m_Color[j]*=scale;++count;
            }
            g_pStudioRender->SetLocalLights(count,lights);
        }
    }
    std::vector<float> flex;
    bool hasFlex=pass!=MDL44_DRAW_SHADOW && cached->flexValid && flexWeights && Mdl44Flex::Evaluate(cached->flex,flexWeights,flexCount,flex);
    std::vector<Studio44EyeState> eyeStates; Studio44MouthState mouthState;
    Studio44PrepareFace(cached,transform,animatedBones,viewTarget,hasFlex,flex,eyeStates,mouthState);
    if(r_mdl44_eye_debug.GetBool() && !eyeStates.empty()) {
        static double nextEyeLog=0; double now=Plat_FloatTime();
        if(now>=nextEyeLog) { Msg("MDL 44 entity eyes: %s, %u eyes, first valid %d\n",name,static_cast<unsigned>(eyeStates.size()),eyeStates[0].valid?1:0); nextEyeLog=now+2; }
    }
    if(!cached->animatedGpu->DrawSkinned(transform,skin,&matrices[0].m[0][0],static_cast<unsigned>(matrices.size()),
        cached->flexValid ? &cached->flex : NULL,hasFlex ? &flex : NULL,&eyeStates,&mouthState,body,name,pass,(cached->nativeModel->Header()->flags & STUDIOHDR_FLAGS_HASSHADOWLOD)!=0,proxyData)) return false;
    if(!cached->animatedLogged) { Msg("MDL 44 animated entity: %s, sequence %d%s\n",name,sequence,animated?"":" (bind pose)");cached->animatedLogged=true; }
    return true;
}

struct Mdl44MapCache
{
    std::shared_ptr<const Mdl44::StudioModel> model;
    std::shared_ptr<const StudioModelBuffer> source;
    const model_t *identity;
    std::shared_ptr<Studio44MeshOwner> gpu;
    std::string name;
    bool loggedOpaque, loggedTranslucent, loggedVariant;
    Mdl44MapCache() : identity( NULL ), loggedOpaque( false ), loggedTranslucent( false ), loggedVariant( false ) {}
};

Mdl44MapCache *Mdl44MapCacheCreate( const char *name, const model_t *identity )
{
    if ( !name ) return NULL;
    Mdl44MapCache *cache = new Mdl44MapCache;
    if ( !cache ) return NULL;
    cache->model=AcquireModelGeometry44( name, identity, true );
    if ( !cache->model ) { delete cache; return NULL; }
    cache->identity = identity;
    cache->source = Mdl44ModelCacheGetBuffer( identity );
    cache->name = name;
    return cache;
}

bool Mdl44MapCacheCreateGpu( Mdl44MapCache *cache )
{
    if ( !cache ) return false;
    const std::shared_ptr<const StudioModelBuffer> current=Mdl44ModelCacheGetBuffer(cache->identity);
    if ( current && current != cache->source )
    {
        // The model loader may have recached the MDL while GPU resources were
        // released. Rebind the static geometry before creating its new meshes.
        const std::shared_ptr<const Mdl44::StudioModel> replacement=
            AcquireModelGeometry44(cache->name,cache->identity,true);
        if ( !replacement ) return false;
        cache->gpu.reset();
        cache->model=replacement;
        cache->source=current;
        cache->loggedOpaque=cache->loggedTranslucent=cache->loggedVariant=false;
    }
    if ( cache->gpu ) return true;
    Mdl44CachedModel *cached=FindCached44(cache->identity);
    if ( cached && cached->nativeModel==cache->source && cached->geometry==cache->model )
    {
        cache->gpu=cached->staticGpu.lock();
        if ( cache->gpu ) return true;
    }
    IStudioRender *renderer = g_pStudioRender;
    if ( !renderer || !materialSystemInterface ) return false;
    std::shared_ptr<Studio44MeshOwner> gpu(new Studio44MeshOwner( renderer ));
    size_t skipped = 0;
    if ( !UploadStaticModel44( *cache->model, *gpu, skipped ) || skipped ) return false;
    cache->gpu = gpu;
    if ( cached && cached->nativeModel==cache->source && cached->geometry==cache->model )
        cached->staticGpu=gpu;
    return true;
}

bool Mdl44MapCacheReleaseGpu( Mdl44MapCache *cache )
{
    if ( !cache || !cache->gpu ) return false;
    cache->gpu.reset();
    return true;
}

void Mdl44MapCacheDestroy( Mdl44MapCache *cache )
{
    Mdl44MapCacheReleaseGpu( cache );
    delete cache;
}

bool Mdl44MapCacheBounds( const Mdl44MapCache *cache, float *mins, float *maxs, float *illumination )
{
    if ( !cache || !mins || !maxs || !illumination ) return false;
    const Studio44::studiohdr_t *header = cache->model ? cache->model->Header() : NULL;
    if ( !header || !Studio44::Bounds( *header, true, mins, maxs ) || !Studio44::ValidVector( header->illumposition ) ) return false;
    std::memcpy( illumination, header->illumposition, sizeof(header->illumposition) );
    return true;
}

bool Mdl44MapCacheDraw( Mdl44MapCache *cache, const float *transform, unsigned int skin, float alpha, Mdl44DrawPass pass, int body, const float *color, void *proxyData )
{
    if ( !cache || !cache->gpu || !cache->model || !transform || !cache->gpu->HasSkin( skin, body ) || !cache->gpu->Draw( transform, skin, alpha, pass, body,cache->name.c_str(),color, cache->model->Header() && (cache->model->Header()->flags & STUDIOHDR_FLAGS_HASSHADOWLOD), proxyData ) ) return false;
    if ( pass != MDL44_DRAW_TRANSLUCENT && cache->gpu->HasOpaque( skin ) && !cache->loggedOpaque )
    { Msg( "MDL 44 static prop opaque pass: %s\n", cache->name.c_str() ); cache->loggedOpaque = true; }
    if ( pass != MDL44_DRAW_OPAQUE && cache->gpu->HasTranslucent( skin ) && !cache->loggedTranslucent )
    { Msg( "MDL 44 static prop translucent pass: %s\n", cache->name.c_str() ); cache->loggedTranslucent = true; }
    if ( skin && !cache->loggedVariant )
    { Msg( "MDL 44 static prop skin %u: %s\n", skin, cache->name.c_str() ); cache->loggedVariant = true; }
    return true;
}

bool Mdl44MapCacheCanDraw( const Mdl44MapCache *cache, unsigned int skin )
{
    return cache && cache->gpu && cache->gpu->HasSkin( skin );
}

bool Mdl44MapCacheHasOpaque( const Mdl44MapCache *cache, unsigned int skin )
{ return cache && cache->gpu && cache->gpu->HasOpaque( skin ); }

bool Mdl44MapCacheHasTranslucent( const Mdl44MapCache *cache, unsigned int skin )
{ return cache && cache->gpu && cache->gpu->HasTranslucent( skin ); }

CON_COMMAND( mdl44_shared_gpu_test, "Verify shared static GPU data for a loaded MDL 44 model." )
{
    if ( Cmd_Argc()!=2 ) { Msg("Usage: mdl44_shared_gpu_test models/path/model.mdl\n"); return; }
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
    {
        Mdl44CachedModel *model=it->second.get();
        if (!Mdl44Sequence::EqualName(model->originalName,Cmd_Argv(1))) continue;
        Mdl44MapCache *first=Mdl44MapCacheCreate(model->originalName.c_str(),model->identity);
        Mdl44MapCache *second=Mdl44MapCacheCreate(model->originalName.c_str(),model->identity);
        bool ok=first && second && Mdl44MapCacheCreateGpu(first) && Mdl44MapCacheCreateGpu(second) &&
            first->gpu==second->gpu && first->gpu.get()!=NULL;
        if (ok)
        {
            Studio44MeshOwner *shared=second->gpu.get();
            ok=Mdl44MapCacheReleaseGpu(first) && second->gpu.get()==shared &&
               Mdl44MapCacheReleaseGpu(second);
        }
        Mdl44MapCacheDestroy(first);
        Mdl44MapCacheDestroy(second);
        if (ok) Msg("mdl44_shared_gpu_test: %s OK (shared mesh, independent release)\n",Cmd_Argv(1));
        else Warning("mdl44_shared_gpu_test: %s failed\n",Cmd_Argv(1));
        return;
    }
    Warning("mdl44_shared_gpu_test: %s is not cached\n",Cmd_Argv(1));
}

// Name-only requests are still needed by the compatibility bounds interface.
// Normal draws attach their rigid entry to the loader's model generation.
struct Mdl44RigidEntry
{
    std::string name;
    Mdl44MapCache *cache;
    bool logged;
    Mdl44RigidEntry() : cache(NULL), logged(false) {}
    ~Mdl44RigidEntry() { Mdl44MapCacheDestroy(cache); }
private:
    Mdl44RigidEntry(const Mdl44RigidEntry &);
    Mdl44RigidEntry &operator=(const Mdl44RigidEntry &);
};
static std::vector<std::shared_ptr<Mdl44RigidEntry> > s_Mdl44RigidFallbacks;
struct Mdl44RigidBoundsEntry
{
    std::string name;
    float mins[3], maxs[3];
    bool valid;
};
static std::vector<Mdl44RigidBoundsEntry> s_Mdl44RigidBounds;
static std::shared_ptr<Mdl44RigidEntry> CreateRigidEntity44(const char *name, const model_t *identity)
{
    std::shared_ptr<Mdl44RigidEntry> entry(new Mdl44RigidEntry);
    entry->name=name;
    entry->cache=Mdl44MapCacheCreate(name,identity);
    if (entry->cache && (!entry->cache->model->Header() || entry->cache->model->Header()->numbones!=1))
    { Mdl44MapCacheDestroy(entry->cache); entry->cache=NULL; }
    return entry;
}
static Mdl44RigidEntry *GetRigidEntity44(const char *name, const model_t *identity)
{
    if (!name || !*name) return NULL;
    Mdl44CachedModel *model=FindCached44(identity);
    if (model)
    {
        if (!model->rigid) model->rigid=CreateRigidEntity44(model->originalName.c_str(),identity);
        return model->rigid.get();
    }
    for(size_t i=0;i<s_Mdl44RigidFallbacks.size();++i)
        if(Mdl44Sequence::EqualName(s_Mdl44RigidFallbacks[i]->name,name)) return s_Mdl44RigidFallbacks[i].get();
    std::shared_ptr<Mdl44RigidEntry> entry=CreateRigidEntity44(name,NULL);
    s_Mdl44RigidFallbacks.push_back(entry);
    return entry.get();
}
static bool Mdl44RigidEntityBounds(const char *name,float *mins,float *maxs)
{
    if (!name || !*name || !mins || !maxs) return false;
    for (size_t i=0;i<s_Mdl44RigidBounds.size();++i)
    {
        const Mdl44RigidBoundsEntry &entry=s_Mdl44RigidBounds[i];
        if (!Mdl44Sequence::EqualName(entry.name,name)) continue;
        if (!entry.valid) return false;
        std::memcpy(mins,entry.mins,sizeof(entry.mins));
        std::memcpy(maxs,entry.maxs,sizeof(entry.maxs));
        return true;
    }
    Mdl44RigidBoundsEntry entry={}; entry.name=name;
    std::vector<unsigned char> bytes;
    Studio44::studiohdr_t header;
    entry.valid=ReadModelFile44(name,bytes) &&
        Studio44::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header) &&
        (header.flags & STUDIOHDR_FLAGS_STATIC_PROP) && header.numbones==1 &&
        Studio44::ValidVector(header.illumposition) &&
        Studio44::Bounds(header,true,entry.mins,entry.maxs);
    s_Mdl44RigidBounds.push_back(entry);
    if (!entry.valid) return false;
    std::memcpy(mins,entry.mins,sizeof(entry.mins));
    std::memcpy(maxs,entry.maxs,sizeof(entry.maxs));
    return true;
}

CON_COMMAND( mdl44_rigid_bounds_check, "Inspect rigid model bounds using the MDL header." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_rigid_bounds_check path/model.mdl\n"); return; }
    float mins[3],maxs[3];
    if (!Mdl44RigidEntityBounds(Cmd_Argv(1),mins,maxs))
    { Warning("mdl44_rigid_bounds_check: cannot read rigid bounds for %s\n",Cmd_Argv(1)); return; }
    Msg("mdl44_rigid_bounds_check: %s: (%.3f %.3f %.3f) to (%.3f %.3f %.3f)\n",
        Cmd_Argv(1),mins[0],mins[1],mins[2],maxs[0],maxs[1],maxs[2]);
}
static bool Mdl44RigidEntityDraw(const model_t *identity,const char *name,const float *transform,unsigned int skin,int body,const float *lightingOffset,Mdl44DrawPass pass,void *proxyData)
{
    Mdl44RigidEntry *entry=GetRigidEntity44(name,identity);
    if(!entry || !entry->cache || !Mdl44MapCacheCreateGpu(entry->cache)) return false;
    // Rigid entities bypass the normal studio renderer's lighting setup.
    // Recompute it for this instance instead of inheriting the previous draw.
    if(lightingOffset)
    {
        static bool loggedRelativeLighting=false;
        if(!loggedRelativeLighting) { Msg("MDL 44 relative lighting: using reference for %s\n",name); loggedRelativeLighting=true; }
    }
    if(g_pStudioRender && materialSystemInterface)
    {
        float mins[3],maxs[3],illumination[3];
        if(Mdl44MapCacheBounds(entry->cache,mins,maxs,illumination))
        {
            Vector position;
            for(int r=0;r<3;++r) position[r]=transform[r*4+3]+transform[r*4]*illumination[0]+
                transform[r*4+1]*illumination[1]+transform[r*4+2]*illumination[2];
            if(lightingOffset) { Vector adjusted; for(int r=0;r<3;++r) adjusted[r]=lightingOffset[r*4+3]+lightingOffset[r*4]*position.x+lightingOffset[r*4+1]*position.y+lightingOffset[r*4+2]*position.z; position=adjusted; }
            LightingState_t state; ITexture *cubemap=LightcacheGet(position,state);
            if(cubemap) materialSystemInterface->BindLocalCubemap(cubemap);
            if(mat_fullbright.GetInt()==1)
            {
                Vector white[6]; for(int i=0;i<6;++i) white[i].Init(1,1,1);
                materialSystemInterface->SetAmbientLight(1,1,1);
                g_pStudioRender->SetAmbientLightColors(white,white);
                g_pStudioRender->SetLocalLights(0,NULL);
            }
            else
            {
                materialSystemInterface->SetAmbientLight(0,0,0);
                g_pStudioRender->SetAmbientLightColors(state.r_boxcolor,state.totalboxcolor);
                LightDesc_t lights[MAXLOCALLIGHTS]; int count=0;
                for(int i=0;i<state.numlights && count<MAXLOCALLIGHTS;++i)
                    if(WorldLightToMaterialLight(state.locallight[i],lights[count]))
                    {
                        Mdl44RestoreLightPosition(lights[count],lightingOffset);
                        int style=state.locallight[i]->style;
                        float scale=(style>=0 && style<256) ? g_lightmapScale*d_lightstylevalue[style]/264.0f : 1.0f;
                        for(int c=0;c<3;++c) lights[count].m_Color[c]*=scale;
                        ++count;
                    }
                g_pStudioRender->SetLocalLights(count,lights);
            }
        }
    }
    if(!Mdl44MapCacheDraw(entry->cache,transform,skin,r_blend,pass,body,r_colormod,proxyData)) return false;
    if(!entry->logged) { Msg("MDL 44 rigid entity: %s\n",name); entry->logged=true; }
    return true;
}
static void Mdl44RigidEntityReleaseGpu()
{
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
        if (it->second->rigid) Mdl44MapCacheReleaseGpu(it->second->rigid->cache);
    for(size_t i=0;i<s_Mdl44RigidFallbacks.size();++i) Mdl44MapCacheReleaseGpu(s_Mdl44RigidFallbacks[i]->cache);
}
static void Mdl44RigidEntityShutdown()
{
    for (Mdl44ModelCache::iterator it=s_Mdl44Models.begin(); it!=s_Mdl44Models.end(); ++it)
        it->second->rigid.reset();
    s_Mdl44RigidFallbacks.clear();
    s_Mdl44RigidBounds.clear();
}

CON_COMMAND( mdl44_rigid_cache_test, "Test rigid model cache ownership and reload." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_rigid_cache_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    std::vector<unsigned char> bytes;
    if (!ReadModelFile44(name,bytes)) { Warning("mdl44_rigid_cache_test: cannot read %s\n",name); return; }
    model_t identity = {};
    Mdl44ModelCacheAttach(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *model=FindCached44(&identity);
    Mdl44RigidEntry *first=model ? GetRigidEntity44(name,&identity) : NULL;
    const bool created=first && first->cache && GetRigidEntity44(name,&identity)==first &&
        Mdl44MapCacheCreateGpu(first->cache);
    float expectedMins[3],expectedMaxs[3],illumination[3],actualMins[3],actualMaxs[3];
    const bool bounds=first && first->cache &&
        Mdl44MapCacheBounds(first->cache,expectedMins,expectedMaxs,illumination) &&
        Mdl44RigidEntityBounds(name,actualMins,actualMaxs) &&
        !std::memcmp(expectedMins,actualMins,sizeof(expectedMins)) &&
        !std::memcmp(expectedMaxs,actualMaxs,sizeof(expectedMaxs));
    std::weak_ptr<Mdl44RigidEntry> oldEntry=model ? model->rigid : std::shared_ptr<Mdl44RigidEntry>();
    Mdl44ModelCacheDetach(&identity);
    const bool detached=oldEntry.expired();
    Mdl44ModelCacheAttach(&identity,name,bytes.data(),bytes.size());
    model=FindCached44(&identity);
    Mdl44RigidEntry *reloaded=model ? GetRigidEntity44(name,&identity) : NULL;
    const bool restored=reloaded && reloaded->cache && Mdl44MapCacheCreateGpu(reloaded->cache);
    Mdl44ModelCacheDetach(&identity);
    if (created && bounds && detached && restored)
        Msg("mdl44_rigid_cache_test: %s OK (bounds, owned, detached, reloaded)\n",name);
    else Warning("mdl44_rigid_cache_test: %s failed (create %d, bounds %d, detach %d, reload %d)\n",name,created,bounds,detached,restored);
}

CON_COMMAND( mdl44_skeleton_check, "Validate an MDL 44 skeleton." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_skeleton_check models/path/model.mdl\n" ); return; }
    std::vector<unsigned char> data;
    Mdl44Skeleton::Skeleton skeleton;
    if ( !ReadModelFile44( Cmd_Argv( 1 ), data ) ||
         !Mdl44Skeleton::Parse( data.data(), data.size(), skeleton ) )
    { Warning( "mdl44_skeleton_check: could not parse %s\n", Cmd_Argv( 1 ) ); return; }
    size_t roots = 0;
    for ( size_t i = 0; i < skeleton.bones.size(); ++i )
        if ( skeleton.bones[i].parent == -1 ) ++roots;
    Msg( "mdl44_skeleton_check: %s: %u bones, %u roots, checksum %08x\n", Cmd_Argv( 1 ),
         static_cast<unsigned>( skeleton.bones.size() ), static_cast<unsigned>( roots ), skeleton.checksum );
}

CON_COMMAND( mdl44_binding_check, "Validate MDL 44 skeleton and VVD vertex influences." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_binding_check models/path/model.mdl\n" ); return; }
    const std::string name = Cmd_Argv(1);
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) )
    { Warning( "mdl44_binding_check: expected a .mdl file\n" ); return; }
    std::vector<unsigned char> mdl, vvd;
    Mdl44Skeleton::Skeleton skeleton; Vvd4Native::Vertices vertices;
    std::vector<Mdl44Binding::Vertex> bound;
    if ( !ReadModelFile44(name, mdl) || !Mdl44Skeleton::Parse(mdl.data(), mdl.size(), skeleton) ||
         !ReadModelFile44(name.substr(0, name.size()-4) + ".vvd", vvd) ||
         !Vvd4Native::Load(vvd.data(), vvd.size(), skeleton.checksum, 0, vertices) ||
         !Mdl44Binding::Bind(skeleton, vertices, bound) )
    { Warning( "mdl44_binding_check: invalid model, vertex data or bone influences: %s\n", name.c_str() ); return; }
    Msg( "mdl44_binding_check: %s: %u vertices linked to %u bones\n", name.c_str(),
         static_cast<unsigned>(bound.size()), static_cast<unsigned>(skeleton.bones.size()) );
}

CON_COMMAND( mdl44_animation_check, "Inspect MDL 44 animation descriptors and blocks." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_animation_check models/path/model.mdl\n" ); return; }
    const std::string name = Cmd_Argv(1);
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) )
    { Warning( "mdl44_animation_check: expected a .mdl file\n" ); return; }
    std::vector<unsigned char> mdl, ani; Mdl44Animation::Animations animations;
    if ( !ReadModelFile44(name, mdl) || !Mdl44Animation::Parse(mdl.data(), mdl.size(), animations) )
    { Warning( "mdl44_animation_check: invalid animation descriptors: %s\n", name.c_str() ); return; }
    ReadModelFile44(name.substr(0, name.size()-4) + ".ani", ani);
    size_t resolved = 0, external = 0, sectioned = 0;
    for ( size_t i = 0; i < animations.clips.size(); ++i )
    {
        const Mdl44Animation::Descriptor &clip = animations.clips[i]; Mdl44Animation::Data data;
        if ( clip.block > 0 ) ++external;
        if ( clip.sectionFrames ) ++sectioned;
        if ( Mdl44Animation::Resolve(mdl.data(), mdl.size(), ani.empty() ? NULL : ani.data(), ani.size(), animations, clip, data) ) ++resolved;
    }
    Msg( "mdl44_animation_check: %s: %u local clips, %u external-block clips, %u sectioned, %u data blocks resolved\n",
         name.c_str(), static_cast<unsigned>(animations.clips.size()), static_cast<unsigned>(external),
         static_cast<unsigned>(sectioned), static_cast<unsigned>(resolved) );
}

CON_COMMAND( mdl44_pose_check, "Sample a non-delta MDL 44 animation and deform vertices on the CPU." )
{
    if ( Cmd_Argc() != 4 ) { Msg( "Usage: mdl44_pose_check models/path/model.mdl <clip index> <frame>\n" ); return; }
    const std::string name=Cmd_Argv(1);
    if (name.size()<5 || _stricmp(name.c_str()+name.size()-4,".mdl"))
    { Warning("mdl44_pose_check: expected a .mdl file\n"); return; }
    const int clipIndex=atoi(Cmd_Argv(2)), frame=atoi(Cmd_Argv(3));
    std::vector<unsigned char> mdl,vvd,ani; Mdl44Skeleton::Skeleton skeleton; Vvd4Native::Vertices vertices;
    Mdl44Animation::Animations anims; std::vector<Mdl44Binding::Vertex> binding;
    if (!ReadModelFile44(name,mdl) || !Mdl44Skeleton::Parse(mdl.data(),mdl.size(),skeleton) ||
        !Mdl44Animation::Parse(mdl.data(),mdl.size(),anims) ||
        !ReadModelFile44(name.substr(0,name.size()-4)+".vvd",vvd) ||
        !Vvd4Native::Load(vvd.data(),vvd.size(),skeleton.checksum,0,vertices) ||
        !Mdl44Binding::Bind(skeleton,vertices,binding) || clipIndex<0 || static_cast<size_t>(clipIndex)>=anims.clips.size() || frame<0)
    { Warning("mdl44_pose_check: invalid model, vertex data or clip index: %s\n",name.c_str()); return; }
    ReadModelFile44(name.substr(0,name.size()-4)+".ani",ani);
    const Mdl44Animation::Descriptor &clip=anims.clips[clipIndex]; Mdl44Animation::Data data;
    std::vector<Mdl44Animation::LocalPose> pose; std::vector<Mdl44Binding::Matrix> matrices;
    if (!Mdl44Animation::Resolve(mdl.data(),mdl.size(),ani.empty()?NULL:ani.data(),ani.size(),anims,clip,data) ||
        !Mdl44Animation::SamplePose(data,clip,skeleton,frame,pose) || !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices))
    { Warning("mdl44_pose_check: cannot sample clip '%s' frame %d (delta, sectioned or invalid data)\n",clip.name.c_str(),frame); return; }
    float maxDisplacement=0;
    for (size_t i=0;i<binding.size();++i)
    {
        StudioVertexView::Vertex source; float result[3];
        if (!StudioVertexView::ReadVvd4(vertices.vertices[i].data,48,source) ||
            !Mdl44Binding::DeformPosition(source,binding[i],matrices,result))
        { Warning("mdl44_pose_check: could not deform vertex %u\n",static_cast<unsigned>(i)); return; }
        const float dx=result[0]-source.position[0],dy=result[1]-source.position[1],dz=result[2]-source.position[2];
        const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        if (distance>maxDisplacement) maxDisplacement=distance;
    }
    Msg("mdl44_pose_check: %s clip '%s' frame %d/%d: %u bones, %u vertices, max bind-pose displacement %.3f\n",
        name.c_str(),clip.name.c_str(),frame,clip.frames,static_cast<unsigned>(pose.size()),
        static_cast<unsigned>(binding.size()),maxDisplacement);
}

// GPU diagnostic: invoke during an active game frame. It draws once using the
// current camera; this is not entity integration or an animation player.
CON_COMMAND( mdl44_skin_draw_test, "Upload and draw one MDL 44 skinned pose for validation." )
{
    if ( Cmd_Argc() != 4 ) { Msg( "Usage: mdl44_skin_draw_test models/path/model.mdl <clip index> <frame>\n" ); return; }
    const std::string name=Cmd_Argv(1); const int clipIndex=atoi(Cmd_Argv(2)), frame=atoi(Cmd_Argv(3));
    if (name.size()<5 || _stricmp(name.c_str()+name.size()-4,".mdl") || clipIndex<0 || frame<0)
    { Warning("mdl44_skin_draw_test: invalid arguments\n"); return; }
    std::vector<unsigned char> mdl,ani; Mdl44Skeleton::Skeleton skeleton; Mdl44Animation::Animations anims; Mdl44::StudioModel model;
    if (!ReadModelFile44(name,mdl) || !Mdl44Skeleton::Parse(mdl.data(),mdl.size(),skeleton) ||
        !Mdl44Animation::Parse(mdl.data(),mdl.size(),anims) || static_cast<size_t>(clipIndex)>=anims.clips.size() ||
        !LoadModelGeometry44(name,model,false))
    { Warning("mdl44_skin_draw_test: invalid model or clip index: %s\n",name.c_str()); return; }
    ReadModelFile44(name.substr(0,name.size()-4)+".ani",ani);
    const Mdl44Animation::Descriptor &clip=anims.clips[clipIndex]; Mdl44Animation::Data data;
    std::vector<Mdl44Animation::LocalPose> pose; std::vector<Mdl44Binding::Matrix> matrices;
    if (!Mdl44Animation::Resolve(mdl.data(),mdl.size(),ani.empty()?NULL:ani.data(),ani.size(),anims,clip,data) ||
        !Mdl44Animation::SamplePose(data,clip,skeleton,frame,pose) || !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices))
    { Warning("mdl44_skin_draw_test: cannot sample clip '%s' frame %d\n",clip.name.c_str(),frame); return; }
    IStudioRender *renderer = g_pStudioRender;
    if (!renderer || !materialSystemInterface) { Warning("mdl44_skin_draw_test: StudioRender 44 unavailable\n"); return; }
    Studio44MeshOwner gpu(renderer); size_t skipped=0;
    if (!UploadStaticModel44(model,gpu,skipped,true)) { Warning("mdl44_skin_draw_test: upload failed\n"); return; }
    const float transform[12]={1,0,0,0, 0,1,0,0, 0,0,1,0};
    if (!gpu.DrawSkinned(transform,0,&matrices[0].m[0][0],static_cast<unsigned>(matrices.size())))
    { Warning("mdl44_skin_draw_test: GPU draw failed\n"); return; }
    Msg("mdl44_skin_draw_test: %s clip '%s' frame %d: draw completed, %u hardware groups and %u software groups uploaded; %u skipped\n",
        name.c_str(),clip.name.c_str(),frame,static_cast<unsigned>(gpu.Count()-gpu.SoftwareCount()),
        static_cast<unsigned>(gpu.SoftwareCount()),static_cast<unsigned>(skipped));
}

CON_COMMAND( mdl44_check, "Validate and inspect a static MDL 44 model and its VVD/VTX files." )
{
    if ( Cmd_Argc() != 2 )
    {
        Msg( "Usage: mdl44_check models/path/model.mdl\n" );
        return;
    }
    const std::string name( Cmd_Argv( 1 ) );
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) )
    {
        Warning( "mdl44_check: expected a .mdl path\n" );
        return;
    }
    Mdl44::StaticModel model;
    if ( !LoadStaticModel44( name, model ) )
    {
        Warning( "mdl44_check: unsupported or inconsistent static model %s\n", name.c_str() );
        return;
    }
    const Studio44::studiohdr_t *header = model.Header();
    if ( !header ) return;
    size_t meshes = 0;
    for ( int b = 0; b < header->numbodyparts; ++b )
    {
        Studio44::bodypart_t part;
        if ( !model.BodyPart( b, part ) ) return;
        for ( int m = 0; m < part.modelCount; ++m )
        {
            Studio44::model_t submodel;
            if ( !model.SubModel( b, m, submodel ) ) return;
            meshes += submodel.meshCount;
        }
    }
    Msg( "mdl44_check: %s OK: %u body parts, %u meshes, %u materials, %u skin families\n",
         name.c_str(), static_cast<unsigned>( header->numbodyparts ), static_cast<unsigned>( meshes ),
         static_cast<unsigned>( header->numtextures ), static_cast<unsigned>( header->numskinfamilies ) );
}

CON_COMMAND( mdl44_upload, "Test creation and release of static MDL 44 GPU meshes." )
{
    if ( Cmd_Argc() != 2 && Cmd_Argc() != 3 ) { Msg( "Usage: mdl44_upload models/path/model.mdl [unit_sphere_pixels]\n" ); return; }
    const std::string name( Cmd_Argv( 1 ) );
    Mdl44::StaticModel model;
    if ( !LoadStaticModel44( name, model ) ) { Warning( "mdl44_upload: could not load static model %s\n", name.c_str() ); return; }
    IStudioRender *renderer = g_pStudioRender;
    if ( !renderer || !materialSystemInterface ) { Warning( "mdl44_upload: StudioRender 44 is unavailable\n" ); return; }

    Studio44MeshOwner handles( renderer );
    size_t skipped = 0;
    const bool ok = UploadStaticModel44( model, handles, skipped );
    const size_t uploaded = handles.Count();
    if (ok && Cmd_Argc()==3)
    {
        const float pixels=static_cast<float>(atof(Cmd_Argv(2))); unsigned int lod; float metric;
        if (handles.LodForPixelWidth(pixels,lod,metric))
            Msg("mdl44_upload: %s unit sphere %.3f pixels, metric %.3f, candidate LOD %u (rendering still uses LOD 0)\n",name.c_str(),pixels,metric,lod);
        else Warning("mdl44_upload: invalid pixel width or LOD data\n");
    }
    handles.Clear();
    if ( ok && uploaded )
        Msg( "mdl44_upload: %s OK: created and released %u GPU meshes with materials, skipped %u groups\n", name.c_str(), static_cast<unsigned>( uploaded ), static_cast<unsigned>( skipped ) );
    else
        Warning( "mdl44_upload: could not upload all meshes for %s (created %u, skipped %u)\n", name.c_str(), static_cast<unsigned>( uploaded ), static_cast<unsigned>( skipped ) );
}

CON_COMMAND( mdl44_cache_test, "Test releasing and recreating a static MDL 44 GPU cache." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_cache_test models/path/model.mdl\n" ); return; }
    const char *name = Cmd_Argv( 1 );
    Mdl44MapCache *cache = Mdl44MapCacheCreate( name );
    if ( !cache ) { Warning( "mdl44_cache_test: could not load %s\n", name ); return; }
    const bool first = Mdl44MapCacheCreateGpu( cache );
    const bool released = Mdl44MapCacheReleaseGpu( cache );
    const bool second = Mdl44MapCacheCreateGpu( cache );
    const bool releasedAgain = Mdl44MapCacheReleaseGpu( cache );
    Mdl44MapCacheDestroy( cache );
    if ( first && released && second && releasedAgain )
        Msg( "mdl44_cache_test: %s OK: GPU cache created and released twice\n", name );
    else
        Warning( "mdl44_cache_test: %s failed (create %d, release %d, recreate %d, release %d)\n", name, first, released, second, releasedAgain );
}
