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
#include "studio_model_render_info.h"
#include "engine/ivmodelrender.h"
#include "studio_flex_delay.h"
#include "imdl44modelinfo.h"
#include "studio_metadata_internal.h"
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
#include "modelloader.h"
#include "gl_model_private.h"
#include "gl_model.h"
#include "cache.h"
#include "ModelInfo.h"
#include "l_studio.h"
#include "interface.h"
#include "mdl44_model.h"
#include "studio.h"
#include "mdl44_mapcache.h"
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
#include "lightcache.h"
#include "istudiorender.h"
#include "bspfile.h"
extern IStudioRender *g_pStudioRender;
extern ConVar r_lod;
extern ConVar r_shadowlod;
#include <climits>
#include <unordered_map>

// memdbgon must be the last include file.
#include "tier0/memdbgon.h"

// Metadata storage and parsing live with the model loader.
static ConVar r_mdl44_autoplay("r_mdl44_autoplay", "1", 0, "Evaluate automatic studio model sequences.");
static ConVar r_mdl44_modelcache("r_mdl44_modelcache", "1", 0, "Compatibility option; native MDL 44 model caching is always enabled.");
typedef StudioMetadataCache::Entries Mdl44ModelCache;
static Mdl44CachedModel *FindCached44(const model_t *identity)
{
    return modelloader->StudioMetadata().Find(identity);
}
CON_COMMAND( mdl44_included_cache_test, "Verify shared included MDLs for two loaded models." )
{
    if (Cmd_Argc()!=3) { Msg("Usage: mdl44_included_cache_test model1.mdl model2.mdl\n"); return; }
    Mdl44CachedModel *first=NULL,*second=NULL;
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin();it!=modelloader->StudioMetadata().All().end();++it)
    {
        Mdl44CachedModel *item=it->second.get();
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(1))) first=item;
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(2))) second=item;
    }
    if (!first || !second || first==second)
    { Warning("mdl44_included_cache_test: two distinct loaded models are required\n"); return; }
    unsigned int common=0,shared=0;
    const std::vector<StudioVirtual::Group> &a=first->studioVirtual->model.Groups(),&b=second->studioVirtual->model.Groups();
    for (size_t i=1;i<a.size();++i) for (size_t j=1;j<b.size();++j)
        if (Mdl44Sequence::EqualName(a[i].name,b[j].name))
        {
            ++common;
            if (i<first->studioVirtual->sources.size() && j<second->studioVirtual->sources.size() && first->studioVirtual->sources[i].buffer &&
                first->studioVirtual->sources[i].buffer==second->studioVirtual->sources[j].buffer) ++shared;
        }
    if (common && common==shared) Msg("mdl44_included_cache_test: OK (%u shared groups)\n",shared);
    else Warning("mdl44_included_cache_test: %u of %u groups share data\n",shared,common);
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
    virtual bool GetStudioHeader(const model_t *model, StudioFormat::Header &out) const
    {
        return modelinfo && modelinfo->GetStudioHeader(model,out);
    }
    virtual const char *OriginalName(const model_t *model) const
    { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? c->originalName.c_str() : NULL; }
    virtual int SequenceCount(const model_t *model) const
    { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? c->StudioHeader().GetNumSeq() : 0; }
    virtual int FindSequence(const model_t *model, const char *name) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || !name) return -1;
        return c->StudioHeader().FindSequence(name);
    }
    virtual int FindActivity(const model_t *model, const char *activity) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if(!c || !activity) return -1;
        return c->StudioHeader().FindActivity(activity);
    }
    virtual int ActivitySequences(const model_t *model, const char *activity, Studio44ActivitySequence *out, unsigned int capacity) const
    {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        if(!c || !activity || !*activity || (capacity && !out)) return 0;
        int count=0; const CStudioHdr studio=c->StudioHeader();
        for(size_t i=0;i<c->studioVirtual->model.Sequences().size();++i)
        {
            const char *name=studio.SequenceString(static_cast<int>(i),true); int weight;
            if(!name || !Mdl44Sequence::EqualName(name,activity) || !studio.SequenceActivityWeight(static_cast<int>(i),weight)) continue;
            if(static_cast<unsigned int>(count)<capacity) { out[count].sequence=static_cast<int>(i); out[count].weight=weight; }
            ++count;
        }
        return count;
    }
    virtual const char *SequenceName(const model_t *model, int sequence) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached ? cached->StudioHeader().SequenceString(sequence,false) : NULL;
    }
    virtual const char *SequenceActivityName(const model_t *model, int sequence) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached ? cached->StudioHeader().SequenceString(sequence,true) : NULL;
    }
    virtual bool SequenceActivityWeight(const model_t *model, int sequence, int &weight) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->StudioHeader().SequenceActivityWeight(sequence,weight);
    }
    virtual bool SequenceInfo(const model_t *model, int sequence, int &flags, float &duration) const
    {
        return Mdl44SequenceInfoForPose(FindOrLoadCached44(model),sequence,NULL,0,flags,duration);
    }
    virtual bool SequenceFadeOutTime(const model_t *model, int sequence, float &seconds) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); float fadeIn,fadeOut;
        if (!cached || !cached->StudioHeader().SequenceFade(sequence,fadeIn,fadeOut) || !std::isfinite(fadeOut) || fadeOut<0.0f) return false;
        seconds=fadeOut; return true;
    }
    virtual bool SequenceFadeInTime(const model_t *model, int sequence, float &seconds) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); float fadeIn,fadeOut;
        if (!cached || !cached->StudioHeader().SequenceFade(sequence,fadeIn,fadeOut) || !std::isfinite(fadeIn) || fadeIn<0.0f) return false;
        seconds=fadeIn; return true;
    }
    virtual bool SequenceTransitionTime(const model_t *model, int previous, int next, float &seconds) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        if (!cached) return false;
        const CStudioHdr studio=cached->StudioHeader();
        const Mdl44Sequence::Sequence *to=studio.pSeqdesc(next);
        float fromIn,fromOut,toIn,toOut;
        return to && studio.SequenceFade(previous,fromIn,fromOut) && studio.SequenceFade(next,toIn,toOut) &&
            Mdl44Sequence::TransitionTime(fromOut,toIn,to->flags,seconds);
    }
    virtual bool SequenceBounds(const model_t *model, int sequence, float *mins, float *maxs) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->StudioHeader().SequenceBounds(sequence,mins,maxs);
    }
    virtual bool SequenceNodes(const model_t *model,int sequence,int &entry,int &exit,int &flags,float &exitPhase) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && sequence>=0 && cached->studioVirtual->model.SequenceNodes(static_cast<size_t>(sequence),entry,exit,flags,exitPhase);
    }
    virtual int FindTransitionSequence(const model_t *model,int current,int goal,int &direction) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached ? cached->studioVirtual->model.FindTransitionSequence(current,goal,direction) : goal;
    }
    virtual int PoseParameterCount(const model_t *model) const { Mdl44CachedModel *c=FindOrLoadCached44(model); return c ? c->StudioHeader().GetNumPoseParameters() : 0; }
    virtual bool PoseParameter(const model_t *model,int index,const char *&name,float &start,float &end,float &loop) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model); if (!c) return false;
        const Mdl44Blend::PoseParameter *p=c->StudioHeader().pPoseParameter(index); if (!p) return false;
        name=p->name; start=p->start; end=p->end; loop=p->loop; return true;
    }
    virtual bool SequenceUsesPoseParameter(const model_t *model,int sequence,int parameter) const { return Mdl44SequenceUsesPose(FindOrLoadCached44(model),sequence,parameter); }
    virtual bool SequenceInfoForPose(const model_t *model,int sequence,const float *pose,unsigned int count,int &flags,float &duration) const { return Mdl44SequenceInfoForPose(FindOrLoadCached44(model),sequence,pose,count,flags,duration); }
    virtual bool SequenceMovement(const model_t *model,int sequence,const float *pose,unsigned int count,float from,float to,float *delta,float &yaw) const { return Mdl44SequenceMovement(FindOrLoadCached44(model),sequence,pose,count,from,to,delta,yaw); }
    virtual bool SequenceVelocity(const model_t *model,int sequence,const float *pose,unsigned int count,float cycle,float *velocity) const { return Mdl44SequenceVelocity(FindOrLoadCached44(model),sequence,pose,count,cycle,velocity); }
    virtual bool SequenceDistanceCycle(const model_t *model,int sequence,const float *pose,unsigned int count,float distance,float &cycle) const { return Mdl44SequenceDistanceCycle(FindOrLoadCached44(model),sequence,pose,count,distance,cycle); }
    const Mdl44Sequence::Sequence *GetSequence(const model_t *model,int sequence) const {
        Mdl44CachedModel *c=FindOrLoadCached44(model);
        return c ? c->StudioHeader().pSeqdesc(sequence) : NULL;
    }
    virtual int SequenceEventCount(const model_t *model,int sequence) const {
        const Mdl44Sequence::Sequence *s=GetSequence(model,sequence); return s ? static_cast<int>(s->events.size()) : 0;
    }
    virtual bool SequenceEvent(const model_t *model,int sequence,int index,float &cycle,int &event,int &type,const char *&options,const char *&name) const {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); Mdl44Sequence::EventData e;
        if (!cached || !cached->StudioHeader().SequenceEvent(sequence,index,e)) return false;
        cycle=e.cycle; event=e.event; type=e.type; options=e.options; name=e.name; return true;
    }
    virtual bool FlexDescription(const model_t *model, int index, const char *&name) const {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && StudioFormat::FlexDescription(data.bytes,data.length,*data.header,index,name);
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
        const StudioFormat::Header &h=*data.header;
        if(h.length<0 || static_cast<size_t>(h.length)>data.length || h.numbodyparts<0 || h.bodypartindex<0 ||
           static_cast<size_t>(h.bodypartindex)>static_cast<size_t>(h.length) ||
           static_cast<size_t>(h.numbodyparts)>(static_cast<size_t>(h.length)-static_cast<size_t>(h.bodypartindex))/sizeof(StudioFormat::bodypart_t)) return 0;
        return h.numbodyparts;
    }
    virtual bool BodyGroup(const model_t *model,int index,const char *&name,int &modelCount,int &base) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && StudioFormat::BodyPart(data.bytes,data.length,*data.header,index,name,modelCount,base);
    }
    virtual int HitboxSetCount(const model_t *model) const
    {
        StudioModelData data;
        if(!modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) || data.header->numhitboxsets<0) return 0;
        for(int i=0;i<data.header->numhitboxsets;++i)
        { const char *name; int boxes; if(!StudioFormat::HitboxSet(data.bytes,data.length,*data.header,i,name,boxes)) return 0; }
        return data.header->numhitboxsets;
    }
    virtual bool HitboxSet(const model_t *model, int index, const char *&name, int &boxCount) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && StudioFormat::HitboxSet(data.bytes,data.length,*data.header,index,name,boxCount);
    }
    virtual bool Hitbox(const model_t *model, int set, int index, StudioFormat::hitbox_t &box, const char *&name) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) && StudioFormat::Hitbox(data.bytes,data.length,*data.header,set,index,box,name);
    }
    virtual int FindBone(const model_t *model, const char *name) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached ? cached->StudioHeader().FindBone(name) : -1;
    }
    virtual bool PhysicsBone(const model_t *model, int index, int &physicsBone) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); StudioFormat::bone_t bone; const char *name, *surface;
        if (!cached || !cached->StudioHeader().pBone(index,bone,name,surface)) return false;
        physicsBone=bone.physicsBone; return true;
    }
    virtual bool BoneCollisionInfo(const model_t *model, int index, int &contents, const char *&surfaceProperty) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); StudioFormat::bone_t bone; const char *name, *surface;
        if (!cached || !cached->StudioHeader().pBone(index,bone,name,surface)) return false;
        contents=bone.contents; surfaceProperty=surface; return true;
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
            StudioFormat::SurfaceProperty(data.bytes,data.length,*data.header,name);
    }
    virtual bool BoneController(const model_t *model, int index, StudioFormat::bonecontroller_t &out) const
    {
        StudioModelData data;
        return modelloader->GetOrLoadStudioModelData(const_cast<model_t *>(model),data) &&
            StudioFormat::BoneController(data.bytes,data.length,*data.header,index,out);
    }
    virtual bool AnimationSummary(const model_t *model, int &count, bool &singleFrame) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->StudioHeader().AnimationSummary(count,singleFrame);
    }
    virtual bool LocalBonePoses(const model_t *model, float time, int sequence, float cycle, const float *pose, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *positions, float *rotations, unsigned int capacity, unsigned int &count) const;
    virtual int FindMatchingAttachments(const model_t *model, const char *substring, int *out, unsigned int capacity) const;
    virtual int AttachmentCount(const model_t *model) const
    { Mdl44CachedModel *cached=FindOrLoadCached44(model); return cached ? cached->StudioHeader().GetNumAttachments() : 0; }
    virtual int AttachmentFlags(const model_t *model, int attachment) const;
    virtual bool BoneName(const model_t *model, int index, const char *&name) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); StudioFormat::BoneView bone;
        if (!cached || !cached->StudioHeader().pBoneView(index,bone)) return false;
        name=bone.Name(); return true;
    }
    virtual bool BoneParent(const model_t *model, int index, int &parent) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model); StudioFormat::BoneView bone;
        if (!cached || !cached->StudioHeader().pBoneView(index,bone)) return false;
        parent=bone.Parent(); return true;
    }
    virtual bool BoneToBoneTransform(const model_t *model, int inputBone, int outputBone, float *matrix3x4) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->StudioHeader().BoneToBoneTransform(inputBone,outputBone,matrix3x4);
    }
    virtual bool AttachmentBone(const model_t *model, int attachment, int &bone) const;
    virtual bool ChainKneeDirection(const model_t *model, const int bones[3], float direction[3]) const;
    virtual int EyeballCount(const model_t *model) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->flexValid ? static_cast<int>(cached->flex.eyes.size()) : 0;
    }
    virtual bool Eyeball(const model_t *model, int index, int &bone, float origin[3]) const
    {
        Mdl44CachedModel *cached=FindOrLoadCached44(model);
        return cached && cached->flexValid && Mdl44Flex::Eyeball(cached->flex,index,bone,origin);
    }
    virtual int LayeredGroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
        const Studio44Layer *layers, unsigned int layerCount, Studio44GroundIKTarget *out, unsigned int capacity) const;
    virtual int GroundIKTargets(const model_t *model, int sequence, float cycle, const float *pose, unsigned int poseCount,
                                Studio44GroundIKTarget *out, unsigned int capacity) const;
};
static Mdl44ModelInfo s_Mdl44ModelInfo;
IMdl44ModelInfo *GetNativeStudioModelInfo() { return &s_Mdl44ModelInfo; }
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(Mdl44ModelInfo, IMdl44ModelInfo, MDL44_MODEL_INFO_VERSION, s_Mdl44ModelInfo);
static void *CreatePreviousMdl44ModelInfo() { return static_cast<IMdl44ModelInfo *>(&s_Mdl44ModelInfo); }
static InterfaceReg s_V044Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V044);
static InterfaceReg s_V043Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V043);
static InterfaceReg s_V042Mdl44ModelInfo(CreatePreviousMdl44ModelInfo,MDL44_MODEL_INFO_V042);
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
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
    {
        Mdl44CachedModel *c = entry->second.get();
        if(!Mdl44Sequence::EqualName(c->originalName,Cmd_Argv(1))) continue;
        StudioFormat::Header header;
        if (!s_Mdl44ModelInfo.GetStudioHeader(c->identity,header)) return;
        Msg("MDL 44 cache: %s: header version %d, %d sequences\n",c->originalName.c_str(),header.version,s_Mdl44ModelInfo.SequenceCount(c->identity));
        if (c->StudioHeader().HasIK())
        {
            Msg("  IK chains: %u\n", static_cast<unsigned>(c->StudioHeader().IKChains().size()));
            for (size_t j=0; j<c->StudioHeader().IKChains().size(); ++j)
                Msg("    %s: %u links\n", c->StudioHeader().IKChains()[j].name, static_cast<unsigned>(c->StudioHeader().IKChains()[j].links.size()));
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
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const std::vector<StudioVirtual::Group> &groups=cached->studioVirtual->model.Groups();
        if (static_cast<size_t>(groupIndex)>=groups.size()) { Msg("Group index out of range (%u groups)\n",static_cast<unsigned>(groups.size())); return; }
        const StudioVirtual::Group &group=groups[static_cast<size_t>(groupIndex)];
        for (size_t j=0;j<group.animations.clips.size();++j)
        {
            const Mdl44Animation::Descriptor &clip=group.animations.clips[j];
            if (!Mdl44Sequence::EqualName(clip.name,Cmd_Argv(3))) continue;
            Mdl44GroupSource *source=Mdl44GetGroupSource(cached,static_cast<size_t>(groupIndex));
            std::vector<Mdl44IK::Rule> rules;
            if (!source || !Mdl44IK::ParseRules(source->Data(),source->Size(),source->AnimationData(),
                    source->AnimationSize(),clip,rules))
            { Msg("Cannot read IK rules for %s in %s\n",clip.name,group.name.c_str()); return; }
            Msg("IK rules for %s in %s: %u\n",clip.name,group.name.c_str(),static_cast<unsigned>(rules.size()));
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
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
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
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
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
    StudioVirtual::Model model; std::vector<std::string> stack; std::vector<Mdl44GroupSource> sources;
    if(!StudioLoadVirtualGroup(*modelloader,Cmd_Argv(1),model,stack,sources)) return;
    Msg("MDL 44 virtual model: %u groups, %u sequences, %u animations\n",
        static_cast<unsigned>(model.Groups().size()),static_cast<unsigned>(model.Sequences().size()),
        static_cast<unsigned>(model.Animations().size()));
    for(size_t i=0;i<model.Groups().size();++i)
    {
        const StudioVirtual::Group &group=model.Groups()[i]; size_t mapped=0,invalid=0;
        for(size_t j=0;j<group.masterBone.size();++j) if(group.masterBone[j]>=0) ++mapped;
        for(size_t j=0;j<group.sequences.sequences.size();++j)
            for(size_t k=0;k<group.sequences.sequences[j].layers.size();++k)
                if(!group.sequences.sequences[j].layers[k].validTiming) ++invalid;
        Msg("  %s: %u/%u bones mapped, %u invalid layers\n",group.name.c_str(),static_cast<unsigned>(mapped),
            static_cast<unsigned>(group.masterBone.size()),static_cast<unsigned>(invalid));
    }
    if(Cmd_Argc()==3)
    {
        const StudioVirtual::Entry *entry=model.FindSequence(Cmd_Argv(2));
        if(entry) Msg("  sequence %s -> %s (local %u)\n",Cmd_Argv(2),model.Groups()[entry->group].name.c_str(),static_cast<unsigned>(entry->index));
        else Msg("  sequence %s not found\n",Cmd_Argv(2));
    }
}

CON_COMMAND( mdl44_geometry_cache_test, "Verify shared geometry for a loaded MDL 44 model." )
{
    if ( Cmd_Argc()!=2 ) { Msg("Usage: mdl44_geometry_cache_test models/path/model.mdl\n"); return; }
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin(); it!=modelloader->StudioMetadata().All().end(); ++it)
    {
        Mdl44CachedModel *cached=it->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const std::shared_ptr<const Mdl44::StudioModel> first=modelloader->GetStudioGeometry(cached->identity,false);
        const std::shared_ptr<const Mdl44::StudioModel> second=modelloader->GetStudioGeometry(cached->identity,false);
        const std::shared_ptr<const Mdl44::StudioModel> asStatic=modelloader->GetStudioGeometry(cached->identity,true);
        const StudioFormat::Header *header=cached->studioVirtual->RootBuffer()->Header();
        const bool staticEligible=header && (header->flags & STUDIOHDR_FLAGS_STATIC_PROP) && header->numbones==1;
        if (first && first==second && first==modelloader->GetCachedStudioGeometry(cached->identity,cached->studioVirtual->RootBuffer()) &&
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
struct StudioEyeState { StudioEyeOutput projection; bool valid; };
static bool Studio44EyeProjection(const Mdl44Flex::Eye &eye, const Mdl44Binding::Matrix &bone,
                                  const float *target, float *weights, unsigned int weightCount, StudioEyeState &out)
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
    StudioEyelidInput eyelid={}; eyelid.radius=eye.radius; eyelid.nonFACS=eye.nonFACS;
    std::memcpy(eyelid.up,eye.up,sizeof(eyelid.up));
    std::memcpy(eyelid.upper,eye.upper,sizeof(eyelid.upper)); std::memcpy(eyelid.lower,eye.lower,sizeof(eyelid.lower));
    std::memcpy(eyelid.upperTarget,eye.upperTarget,sizeof(eyelid.upperTarget)); std::memcpy(eyelid.lowerTarget,eye.lowerTarget,sizeof(eyelid.lowerTarget));
    eyelid.upperLid=eye.upperLid; eyelid.lowerLid=eye.lowerLid;
    StudioEyeOutput result;
    if (!g_pStudioRender->ComputeEyeSetup(input,weights ? &eyelid : NULL,weights,weightCount,result)) return false;
    out.projection=result; out.valid=true; return true;
}
struct Studio44MouthState { Vector forward; float illumination; bool valid; Studio44MouthState() : illumination(0), valid(false) {} };

// Exposes validated MDL 44 flex records without transferring their ownership.
class Studio44MeshFlexSource : public IStudioMeshFlexSource
{
public:
    Studio44MeshFlexSource() : m_mesh(NULL), m_weights(NULL), m_delayed(NULL) {}
    void Set( const Mdl44Flex::Mesh *mesh, const std::vector<float> *weights, const float *delayed ) { m_mesh=mesh; m_weights=weights; m_delayed=delayed; }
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
        out.hasDelayedWeights=m_delayed!=NULL;
        out.delayedLeftWeight=m_delayed ? m_delayed[flex.desc] : out.leftWeight;
        out.delayedRightWeight=m_delayed && flex.pair ? m_delayed[flex.pair] : out.delayedLeftWeight;
        out.deltas=flex.deltas.empty() ? NULL : &flex.deltas[0];
        out.deltaCount=static_cast<unsigned int>(flex.deltas.size());
        return true;
    }
private:
    const Mdl44Flex::Mesh *m_mesh;
    const std::vector<float> *m_weights;
    const float *m_delayed;
};

// Supplies format-specific face data while StudioRender owns blending and drawing.
class Studio44MeshDrawCallback : public IStudioMeshFaceCallback
{
public:
    Studio44MeshDrawCallback( const Mdl44Flex::Data *data, const std::vector<float> *weights, const float *delayed,
        const std::vector<StudioEyeState> *eyes, const Studio44MouthState *mouth )
        : m_data(data), m_weights(weights), m_delayed(delayed), m_eyes(eyes), m_mouth(mouth) {}
    virtual bool Prepare( const StudioMeshGroupInfo &entry, const IStudioMeshFlexSource *&flex,
                          StudioMeshFace &face )
    {
        if (m_data && m_eyes) for (size_t j=0;j<m_data->eyeMeshes.size();++j)
        {
            const Mdl44Flex::EyeMesh &binding=m_data->eyeMeshes[j];
            if (binding.body==entry.body && binding.model==entry.model && binding.mesh==entry.mesh && binding.eye<m_eyes->size() && (*m_eyes)[binding.eye].valid)
            {
                const StudioEyeOutput &eye=(*m_eyes)[binding.eye].projection;
                face.eye=true; face.glint=eye.glintValid;
                std::memcpy(face.eyeOrigin,eye.origin,sizeof(face.eyeOrigin));
                std::memcpy(face.eyeUp,eye.localUp,sizeof(face.eyeUp));
                std::memcpy(face.irisU,eye.irisU,sizeof(face.irisU)); std::memcpy(face.irisV,eye.irisV,sizeof(face.irisV));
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
            m_source.Set(&mesh,m_weights,m_delayed); flex=&m_source; break;
        }
        return true;
    }
private:
    const Mdl44Flex::Data *m_data;
    const std::vector<float> *m_weights;
    const float *m_delayed;
    const std::vector<StudioEyeState> *m_eyes;
    const Studio44MouthState *m_mouth;
    Studio44MeshFlexSource m_source;
};

// The owner must be destroyed before StudioRender and the material system.
static ConVar r_mdl44_lod_debug("r_mdl44_lod_debug", "", 0, "Log selected MDL 44 LODs for model names containing this text.");
class StudioModelGpuData
{
public:
    explicit StudioModelGpuData( IStudioRender *renderer ) : m_renderer( renderer ), m_handles( renderer->CreateModelMeshCollection() ) {}
    ~StudioModelGpuData() { m_renderer->DestroyModelMeshCollection( m_handles ); }
    void Clear() { if ( m_handles ) m_handles->Clear(); }
    bool Load(const StudioGeometryDataView &data, bool allowSoftware, unsigned int &skipped)
    { return m_handles && m_handles->LoadStudioGeometryData(data,allowSoftware,skipped); }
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
    bool HasPass( unsigned int skin, bool translucent, void *proxyData ) const
    { return m_handles && m_handles->HasPassWithProxy(skin,0,translucent,proxyData); }
    bool HasOpaque( unsigned int skin, void *proxyData = NULL ) const { return HasPass(skin,false,proxyData); }
    bool HasTranslucent( unsigned int skin, void *proxyData = NULL ) const { return HasPass(skin,true,proxyData); }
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
    bool Draw( const float *transform, unsigned int skin, float alpha, StudioModelDrawPass pass, int body = 0, const char *name = NULL, const float *color = NULL, bool hasShadowLod = false, void *proxyData = NULL, unsigned int *selectedLod = NULL ) const
    {
        if ( !m_handles ) return false;
        if ( pass == STUDIO_MODEL_DRAW_SHADOW )
        {
            const unsigned int lod=StudioShadowLod::Select(*m_handles,hasShadowLod,r_shadowlod.GetInt(),skin,body);
            return m_handles->DrawAtLodWithProxy(transform,skin,1.0f,STUDIO_MESH_ALL,body,lod,proxyData);
        }
        StudioMeshDrawPass renderPass = STUDIO_MESH_ALL;
        if ( pass == STUDIO_MODEL_DRAW_OPAQUE ) renderPass = STUDIO_MESH_OPAQUE;
        else if ( pass == STUDIO_MODEL_DRAW_TRANSLUCENT ) renderPass = STUDIO_MESH_TRANSLUCENT;
        const int forced=r_lod.GetInt(); const float pixels=LodPixels(transform,forced);
        unsigned int lod=0; float metric=0;
        const bool drawn=m_handles->DrawModelWithProxy(transform,skin,alpha,color,renderPass,body,pixels,forced,lod,metric,proxyData);
        if (drawn && selectedLod) *selectedLod=lod;
        LogLod(name,lod,forced,pixels,metric,alpha,color,renderPass); return drawn;
    }
    bool DrawSkinned( const float *transform, unsigned int skin, const float *bones, unsigned int boneCount,
                      const Mdl44Flex::Data *flexData = NULL, const std::vector<float> *flexWeights = NULL,
                      const float *delayedWeights = NULL, const std::vector<StudioEyeState> *eyes = NULL, const Studio44MouthState *mouth = NULL, int body = 0, const char *name = NULL, StudioModelDrawPass pass = STUDIO_MODEL_DRAW_ALL, bool hasShadowLod = false, void *proxyData = NULL, unsigned int *selectedLod = NULL ) const
    {
        if ( !m_handles ) return false;
        if ( pass == STUDIO_MODEL_DRAW_SHADOW )
        {
            const unsigned int lod=StudioShadowLod::Select(*m_handles,hasShadowLod,r_shadowlod.GetInt(),skin,body);
            return m_handles->DrawSkinnedFaceAtLodWithProxy(transform,skin,bones,boneCount,body,NULL,lod,proxyData);
        }
        Studio44MeshDrawCallback callback( flexData, flexWeights, delayedWeights, eyes, mouth );
        const int forced=r_lod.GetInt(); const float pixels=LodPixels(transform,forced);
        unsigned int lod=0; float metric=0;
        StudioMeshDrawPass renderPass=STUDIO_MESH_ALL;
        if (pass==STUDIO_MODEL_DRAW_OPAQUE) renderPass=STUDIO_MESH_OPAQUE;
        else if (pass==STUDIO_MODEL_DRAW_TRANSLUCENT) renderPass=STUDIO_MESH_TRANSLUCENT;
        const bool drawn=m_handles->DrawSkinnedModelWithProxy(transform,skin,bones,boneCount,body,&callback,r_blend,r_colormod,renderPass,pixels,forced,lod,metric,proxyData);
        if (drawn && selectedLod) *selectedLod=lod;
        LogLod(name,lod,forced,pixels,metric,r_blend,r_colormod,renderPass); return drawn;
    }
private:
    StudioModelGpuData( const StudioModelGpuData & );
    StudioModelGpuData &operator=( const StudioModelGpuData & );
    IStudioRender *m_renderer;
    IStudioMeshCollection *m_handles;
};

static bool UploadStaticModel44( const Mdl44::StaticModel &model, StudioModelGpuData &handles, size_t &skipped, bool allowSoftware = false, const Mdl44Flex::Data *flexData = NULL )
{
    if (skipped>UINT_MAX) return false;
    // Keep the same MDL generation pinned while StudioRender consumes the
    // borrowed geometry view. VVD and VTX stay owned by model for this call.
    const StudioModelData header=model.HeaderData();
    StudioGeometryDataView data;
    if (!header.header || !model.GeometryData(flexData!=NULL,data) ||
        data.mdl!=header.bytes || data.mdlSize!=header.length) return false;
    unsigned int count=static_cast<unsigned int>(skipped);
    const bool loaded=handles.Load(data,allowSoftware,count); skipped=count; return loaded;
}

static Mdl44GroupSource *Mdl44GetGroupSource(Mdl44CachedModel *cached, size_t index)
{
    return cached ? cached->GetGroupSource(*modelloader,index) : NULL;
}

CON_COMMAND( mdl44_included_ani_test, "Verify shared ANI data for two loaded models." )
{
    if (Cmd_Argc()!=3) { Msg("Usage: mdl44_included_ani_test model1.mdl model2.mdl\n"); return; }
    Mdl44CachedModel *first=NULL,*second=NULL;
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin();it!=modelloader->StudioMetadata().All().end();++it)
    {
        Mdl44CachedModel *item=it->second.get();
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(1))) first=item;
        if (Mdl44Sequence::EqualName(item->originalName,Cmd_Argv(2))) second=item;
    }
    if (!first || !second || first==second)
    { Warning("mdl44_included_ani_test: two distinct loaded models are required\n"); return; }
    const std::vector<StudioVirtual::Group> &a=first->studioVirtual->model.Groups(),&b=second->studioVirtual->model.Groups();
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

static bool Mdl44GridForSequence(Mdl44CachedModel *cached,int sequence,Mdl44Blend::Grid &grid,const StudioVirtual::Group *&group,const Mdl44Sequence::Sequence *&seq)
{
    size_t groupIndex,localSequence;
    if(!cached || !cached->StudioHeader().SequenceGroup(sequence,groupIndex,localSequence,group,seq)) return false;
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,groupIndex);
    if (!source) return false;
    auto found=source->blendGridCache.find(localSequence);
    if (found==source->blendGridCache.end())
    {
        Mdl44Blend::Grid parsed;
        if (!Mdl44Blend::ParseGrid(source->Data(),source->Size(),localSequence,parsed)) return false;
        found=source->blendGridCache.emplace(localSequence,std::move(parsed)).first;
    }
    grid=found->second; return true;
}
static bool Mdl44CollectSequenceIKTargets(Mdl44CachedModel *cached,int sequence,float cycle,const float *pose,unsigned int poseCount,std::vector<Mdl44IK::Target> &targets)
{
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if (!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const StudioVirtual::Entry &entry=cached->studioVirtual->model.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group); if (!source) return false;
    std::vector<float> local;
    if (!cached->StudioHeader().LocalPoseParameters(sequence,pose,poseCount,local)) return false;
    Mdl44Blend::Weights weights;
    return Mdl44Blend::Calculate(grid,local.empty()?NULL:local.data(),local.size(),weights) &&
        Mdl44IK::CollectSequenceTargets(source->Data(),source->Size(),source->AnimationData(),
                                        source->AnimationSize(),*group,*seq,weights,cycle,targets);
}
// Accumulate IK dependencies in the same order as the sequence pose and its autolayers.
static bool Mdl44CollectIKWithLayers(Mdl44CachedModel *cached,int sequence,float cycle,float weight,
    const float *pose,unsigned int poseCount,std::vector<Mdl44IK::Target> &targets,unsigned int depth)
{
    if (depth>16 || sequence<0 || static_cast<size_t>(sequence)>=cached->studioVirtual->model.Sequences().size()) return false;
    const StudioVirtual::Entry &entry=cached->studioVirtual->model.Sequences()[sequence];
    const StudioVirtual::Group &group=cached->studioVirtual->model.Groups()[entry.group];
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
            const int childIndex=cached->StudioHeader().iRelativeSeq(sequence,layer.sequence);
            if (childIndex<0) return false;
            const size_t child=static_cast<size_t>(childIndex);
            float value=0;
            if (!local && (layer.flags & 0x4000))
            {
                const int master=cached->StudioHeader().GetSharedPoseParameter(childIndex,layer.pose);
                if (master>=0)
                {
                    const Mdl44Blend::PoseParameter *desc=cached->StudioHeader().pPoseParameter(master);
                    if (desc)
                    {
                        const float normalized=pose && static_cast<unsigned int>(master)<poseCount ? pose[master] : 0;
                        value=desc->start+normalized*(desc->end-desc->start);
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
    if (!cached || !cached->StudioHeader().HasIK() || !bones || !direction) return false;
    const Mdl44IK::Chain *match=NULL;
    for(size_t i=0;i<cached->StudioHeader().IKChains().size();++i)
    {
        const Mdl44IK::Chain &chain=cached->StudioHeader().IKChains()[i];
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
    if (!cached || (capacity && !out) || !cached->StudioHeader().HasIK() || layerCount>STUDIO_MODEL_MAX_LAYERS || (layerCount && !layers)) return -1;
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
            target.chain<0 || static_cast<size_t>(target.chain)>=cached->StudioHeader().IKChains().size()) continue;
        const Mdl44IK::Chain &chain=cached->StudioHeader().IKChains()[target.chain];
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
    if(parameter<0) return false; Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    for(int axis=0;axis<2;++axis) if(cached->StudioHeader().GetSharedPoseParameter(sequence,grid.axis[axis].parameter)==parameter) return true;
    return false;
}
static bool Mdl44SequenceInfoForPose(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,int &flags,float &duration)
{
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    return cached->StudioHeader().SequenceInfoForPose(sequence,grid,pose,count,flags,duration);
}


static bool Mdl44SequenceMovement(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float from,float to,float *delta,float &yaw)
{
    if(!delta) return false;
    delta[0]=delta[1]=delta[2]=yaw=0;
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const StudioVirtual::Entry &entry=cached->studioVirtual->model.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group); Mdl44Movement::Motion result;
    if(!source || !Mdl44Movement::Sequence(source->Data(),source->Size(),*group,*seq,grid,pose,count,from,to,result)) return false;
    for(int i=0;i<3;++i) delta[i]=result.position[i]; yaw=result.yaw; return true;
}

static bool Mdl44SequenceVelocity(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float cycle,float *velocity)
{
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const StudioVirtual::Entry &entry=cached->studioVirtual->model.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group);
    return source && Mdl44Movement::SequenceVelocity(source->Data(),source->Size(),*group,*seq,grid,pose,count,cycle,velocity);
}
static bool Mdl44SequenceDistanceCycle(Mdl44CachedModel *cached,int sequence,const float *pose,unsigned int count,float distance,float &cycle)
{
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if(!Mdl44GridForSequence(cached,sequence,grid,group,seq)) return false;
    const StudioVirtual::Entry &entry=cached->studioVirtual->model.Sequences()[sequence];
    Mdl44GroupSource *source=Mdl44GetGroupSource(cached,entry.group);
    return source && Mdl44Movement::SequenceDistanceCycle(source->Data(),source->Size(),*group,*seq,grid,pose,count,distance,cycle);
}

// Attachment indices refer to the merged virtual model. The local matrix is
// retained from its source group; its bone is remapped to the root skeleton.
static bool Mdl44VirtualAttachment(Mdl44CachedModel *cached, int index,
                                   const StudioVirtual::Attachment *&attachment, int &bone)
{
    return cached && cached->StudioHeader().pAttachment(index,attachment,bone);
}
bool Mdl44ModelInfo::AttachmentBone(const model_t *model, int attachment, int &bone) const
{
    const StudioVirtual::Attachment *record; int rootBone;
    if (!Mdl44VirtualAttachment(FindOrLoadCached44(model),attachment,record,rootBone)) return false;
    bone=rootBone; return true;
}
int Mdl44ModelInfo::AttachmentFlags(const model_t *model, int attachment) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); int flags=0;
    return cached && cached->StudioHeader().AttachmentFlags(attachment,flags) ? flags : 0;
}
bool Mdl44ModelInfo::AttachmentLocalTransform(const model_t *model, int attachment, float *output) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    return cached && cached->StudioHeader().AttachmentLocalTransform(attachment,output);
}
bool Mdl44ModelInfo::AttachmentPositionInBoneSpace(const model_t *model, int attachment, int bone, float *position) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); const StudioVirtual::Attachment *record; int masterBone;
    if (!position || !cached || !Mdl44VirtualAttachment(cached,attachment,record,masterBone)) return false;
    const CStudioHdr studio=cached->StudioHeader(); Mdl44Binding::Matrix local,transform;
    return studio.AttachmentLocalTransform(attachment,&local.m[0][0]) &&
        studio.BoneToBoneTransform(masterBone,bone,&transform.m[0][0]) &&
        Mdl44Binding::TransformAttachmentPosition(transform,local,position);
}
int Mdl44ModelInfo::FindAttachment(const model_t *model, const char *name) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); if (!cached || !name) return -1;
    const CStudioHdr studio=cached->StudioHeader();
    for(int i=0;i<studio.GetNumAttachments();++i)
    {
        const StudioVirtual::Attachment *record; int bone;
        if (studio.pAttachment(i,record,bone) && !Q_stricmp(record->name,name)) return i;
    }
    return -1;
}
int Mdl44ModelInfo::FindMatchingAttachments(const model_t *model, const char *substring, int *out, unsigned int capacity) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !substring || (capacity && !out)) return 0;
    int count=0;
    const CStudioHdr studio=cached->StudioHeader();
    for(int i=0;i<studio.GetNumAttachments();++i)
    {
        const StudioVirtual::Attachment *record; int bone;
        if (!studio.pAttachment(i,record,bone) || !std::strstr(record->name,substring)) continue;
        if (static_cast<unsigned int>(count)<capacity) out[count]=i;
        ++count;
    }
    return count;
}
static bool Mdl44ApplySequence(Mdl44CachedModel *cached, int sequence, float cycle, float weight,
                               const float *poseParameters, unsigned int poseCount, std::vector<Mdl44Animation::LocalPose> &pose,
                               unsigned int depth=0);
struct StudioVirtualLayerContext
{
    Mdl44CachedModel *cached; size_t group;
    const float *parameters; unsigned int parameterCount;
};
static int StudioResolveLayer(void *opaque,int localSequence)
{
    StudioVirtualLayerContext &context=*static_cast<StudioVirtualLayerContext *>(opaque);
    return context.cached->StudioHeader().GroupSequence(context.group,localSequence);
}
static float StudioLayerPoseValue(void *opaque,int sequence,int localParameter)
{
    StudioVirtualLayerContext &context=*static_cast<StudioVirtualLayerContext *>(opaque);
    const int shared=context.cached->StudioHeader().GetSharedPoseParameter(sequence,localParameter);
    const Mdl44Blend::PoseParameter *desc=context.cached->StudioHeader().pPoseParameter(shared);
    if (!desc) return 0;
    const float value=context.parameters && static_cast<unsigned int>(shared)<context.parameterCount ? context.parameters[shared] : 0;
    return desc->start+value*(desc->end-desc->start);
}
static bool StudioAccumulateVirtualLayer(void *opaque,int sequence,float cycle,float weight,
                                         std::vector<Mdl44Animation::LocalPose> &pose,unsigned int depth)
{
    StudioVirtualLayerContext &context=*static_cast<StudioVirtualLayerContext *>(opaque);
    return Mdl44ApplySequence(context.cached,sequence,cycle,weight,context.parameters,context.parameterCount,pose,depth);
}
static int StudioLocalLayer(void *opaque,int sequence)
{
    StudioVirtualLayerContext &context=*static_cast<StudioVirtualLayerContext *>(opaque);
    return context.cached->StudioHeader().GroupLocalSequence(context.group,sequence);
}
CON_COMMAND( studio_virtual_layer_mapping_test, "Check virtual autolayer and child pose-parameter mappings." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_virtual_layer_mapping_test models/path/model.mdl\n"); return; }
    const model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached) { Warning("studio_virtual_layer_mapping_test: cannot load model\n"); return; }
    float parameters[64]; for (int i=0;i<64;++i) parameters[i]=static_cast<float>(i)/64;
    size_t tested=0,overrides=0,errors=0;
    const StudioVirtual::Model &vm=cached->studioVirtual->model;
    for (size_t i=0;i<vm.Sequences().size();++i)
    {
        const StudioVirtual::Entry &where=vm.Sequences()[i];
        const Mdl44Sequence::Sequence *seq=vm.GetSequence(i);
        if (!seq || where.group>=vm.Groups().size()) { ++errors; continue; }
        const StudioVirtual::Group &group=vm.Groups()[where.group];
        StudioVirtualLayerContext context={cached,where.group,parameters,64};
        for (size_t j=0;j<seq->layers.size();++j)
        {
            const Mdl44Sequence::Layer &layer=seq->layers[j];
            if (!layer.validTiming) continue;
            const int child=StudioResolveLayer(&context,layer.sequence);
            if (child<0 || static_cast<size_t>(layer.sequence)>=group.masterSequence.size() ||
                static_cast<size_t>(child)!=group.masterSequence[layer.sequence]) { ++errors; continue; }
            if (vm.Sequences()[child].group!=where.group) ++overrides;
            const int expectedLocal=vm.Sequences()[child].group==where.group ? static_cast<int>(vm.Sequences()[child].index) : -1;
            if (StudioLocalLayer(&context,child)!=expectedLocal) ++errors;
            if (layer.flags & 0x4000)
            {
                const int shared=cached->StudioHeader().GetSharedPoseParameter(child,layer.pose);
                float expected=0;
                if (shared>=0 && static_cast<size_t>(shared)<vm.PoseParameters().size())
                {
                    const Mdl44Blend::PoseParameter &p=vm.PoseParameters()[shared];
                    expected=p.start+(shared<64 ? parameters[shared] : 0)*(p.end-p.start);
                }
                if (StudioLayerPoseValue(&context,child,layer.pose)!=expected) ++errors;
            }
            ++tested;
        }
    }
    if (tested && !errors) Msg("studio_virtual_layer_mapping_test: %s OK (%u layers, %u cross-group)\n",Cmd_Argv(1),static_cast<unsigned>(tested),static_cast<unsigned>(overrides));
    else Warning("studio_virtual_layer_mapping_test: %s failed (%u layers, %u errors)\n",Cmd_Argv(1),static_cast<unsigned>(tested),static_cast<unsigned>(errors));
}
static void Mdl44PoseKeyFloat(std::vector<uint32_t> &key, float value)
{
    uint32_t bits; std::memcpy(&bits,&value,sizeof(bits)); key.push_back(bits);
}
static bool Mdl44ApplyAutoplayDelta(const StudioAutoplayCacheEntry &entry, std::vector<Mdl44Animation::LocalPose> &pose)
{
    std::vector<Mdl44Animation::LocalPose> result; result.reserve(entry.bones.size());
    for (size_t i=0;i<entry.bones.size();++i)
    {
        const StudioAutoplayBoneDelta &item=entry.bones[i]; if(item.bone>=pose.size()) return false;
        Mdl44Animation::LocalPose dst=pose[item.bone];
        for(int j=0;j<3;++j) { dst.position[j]+=item.delta.position[j]; if(!std::isfinite(dst.position[j])) return false; }
        float q[4];
        if (!(entry.post ? Mdl44Pose::Multiply(dst.rotation,item.delta.rotation,q) : Mdl44Pose::Multiply(item.delta.rotation,dst.rotation,q))) return false;
        std::memcpy(dst.rotation,q,sizeof(q)); result.push_back(dst);
    }
    for (size_t i=0;i<entry.bones.size();++i) pose[entry.bones[i].bone]=result[i];
    return true;
}
static void Mdl44BuildAutoplayDeltas(const std::vector<Mdl44Animation::LocalPose> &delta, StudioAutoplayCacheEntry &entry)
{
    for (size_t i=0;i<delta.size();++i)
    {
        const Mdl44Animation::LocalPose &d=delta[i];
        if (d.position[0]==0 && d.position[1]==0 && d.position[2]==0 && d.rotation[0]==0 && d.rotation[1]==0 && d.rotation[2]==0 && d.rotation[3]==1) continue;
        StudioAutoplayBoneDelta item; item.bone=i; item.delta=d; entry.bones.push_back(item);
    }
}
// Cache only simple additive sequences: their local translation and rotation
// deltas are independent of the current base pose. All other sequences keep
// the normal SE2007-order accumulation path.
// A delta with no nested layers or locks depends only on the two grid axes.
// Translate local parameters through the virtual model before indexing them.
static bool Mdl44AutoplayInputs(Mdl44CachedModel *cached, int sequence, uint64_t &inputs)
{
    const CStudioHdr header=cached->StudioHeader();
    Mdl44Blend::Grid grid; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *seq;
    if (!Mdl44GridForSequence(cached,sequence,grid,group,seq) || !(seq->flags & 4) ||
        (seq->flags & (0x0200|0x4000)) || !seq->layers.empty() || !seq->ikLocks.empty()) return false;
    inputs=0;
    for (int axis=0;axis<2;++axis)
    {
        const int local=grid.axis[axis].parameter;
        if (local<0) continue;
        const int mapped=header.GetSharedPoseParameter(sequence,local);
        if (mapped<0 || mapped>=64) return false;
        inputs |= uint64_t(1)<<mapped;
    }
    return true;
}

static bool Mdl44ApplyCachedAutoplay(Mdl44CachedModel *cached, int sequence, float phase,
    const float *parameters, unsigned int parameterCount, std::vector<Mdl44Animation::LocalPose> &pose)
{
    if (!cached || sequence<0 || static_cast<size_t>(sequence)>=cached->studioVirtual->model.Sequences().size() || parameterCount>64) return false;
    uint64_t inputs;
    if (!Mdl44AutoplayInputs(cached,sequence,inputs)) return false;
    const Mdl44Sequence::Sequence *seq=cached->studioVirtual->model.GetSequence(sequence);
    std::vector<uint32_t> key; key.reserve(4);
    key.push_back(static_cast<uint32_t>(sequence)); Mdl44PoseKeyFloat(key,phase);
    for (unsigned int i=0;inputs;++i,inputs>>=1)
        if (inputs & 1) Mdl44PoseKeyFloat(key,parameters && i<parameterCount ? parameters[i] : 0.0f);
    const StudioAutoplayCacheEntry *entry=NULL;
    for (size_t i=cached->autoplayCache.size();i>0;--i)
        if (cached->autoplayCache[i-1].key==key) { entry=&cached->autoplayCache[i-1]; break; }
    if (!entry)
    {
        std::vector<Mdl44Animation::LocalPose> delta; StudioBoneBlend::InitDeltaPose(pose.size(),delta);
        if (!Mdl44ApplySequence(cached,sequence,phase,1.0f,parameters,parameterCount,delta)) return false;
        StudioAutoplayCacheEntry built; built.key.swap(key); built.post=(seq->flags & 16)!=0;
        Mdl44BuildAutoplayDeltas(delta,built);
        if (cached->autoplayCache.size()>=64) cached->autoplayCache.erase(cached->autoplayCache.begin());
        cached->autoplayCache.push_back(std::move(built)); entry=&cached->autoplayCache.back();
    }
    return Mdl44ApplyAutoplayDelta(*entry,pose);
}
// Combine static additive autoplay layers with the same multiplication order.
// The result is independent of the current base sequence and can be reused.
static bool Mdl44ApplyCachedAutoplayStack(Mdl44CachedModel *cached, const float *parameters, unsigned int count,
    std::vector<Mdl44Animation::LocalPose> &pose)
{
    if (!cached || count>64 || cached->StudioHeader().AutoplaySequences().empty() || cached->StudioHeader().AutoplaySequences().size()!=cached->StudioHeader().AutoplayDynamic().size()) return false;
    // A static delta stack without layers or locks only reads its blend axes.
    // Aim, movement and other unrelated pose changes must not evict it.
    if (!cached->autoplayInputsReady)
    {
        const CStudioHdr header=cached->StudioHeader();
        uint64_t inputs=0;
        bool post=false;
        for (size_t i=0;i<header.AutoplaySequences().size();++i)
        {
            const int sequence=header.AutoplaySequences()[i];
            uint64_t axes;
            if (header.AutoplayDynamic()[i] || !Mdl44AutoplayInputs(cached,sequence,axes)) return false;
            inputs |= axes;
            const bool after=(cached->studioVirtual->model.GetSequence(sequence)->flags & 16)!=0;
            if (!i) post=after; else if (post!=after) return false;
        }
        cached->autoplayInputs=inputs;
        cached->autoplayPost=post;
        cached->autoplayInputsReady=true;
    }
    const bool post=cached->autoplayPost;
    std::vector<uint32_t> key; key.reserve(count+2); key.push_back(UINT_MAX); key.push_back(parameters ? count+1 : 0);
    if (parameters) for (unsigned int i=0;i<count;++i)
        if (cached->autoplayInputs & (uint64_t(1)<<i)) Mdl44PoseKeyFloat(key,parameters[i]);
    const StudioAutoplayCacheEntry *entry=NULL;
    for (size_t i=cached->autoplayCache.size();i>0;--i)
        if (cached->autoplayCache[i-1].key==key) { entry=&cached->autoplayCache[i-1]; break; }
    if (!entry)
    {
        std::vector<Mdl44Animation::LocalPose> delta; StudioBoneBlend::InitDeltaPose(pose.size(),delta);
        for (size_t i=0;i<cached->StudioHeader().AutoplaySequences().size();++i)
            if (!Mdl44ApplyCachedAutoplay(cached,cached->StudioHeader().AutoplaySequences()[i],0.0f,parameters,count,delta)) return false;
        StudioAutoplayCacheEntry built; built.key.swap(key); built.post=post; Mdl44BuildAutoplayDeltas(delta,built);
        if (cached->autoplayCache.size()>=64) cached->autoplayCache.erase(cached->autoplayCache.begin());
        cached->autoplayCache.push_back(std::move(built)); entry=&cached->autoplayCache.back();
    }
    return Mdl44ApplyAutoplayDelta(*entry,pose);
}
static bool Mdl44SampleBonePose(Mdl44CachedModel *cached, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, std::vector<Mdl44Animation::LocalPose> &pose, bool *baseApplied = NULL, StudioPoseCacheEntry **result = NULL)
{
    if (!cached || !cached->StudioHeader().RootBones() || layerCount>STUDIO_MODEL_MAX_LAYERS || (layerCount && !layers)) return false;
    // The same entity pose is queried repeatedly in a frame for collision,
    // attachments and drawing. Key all inputs, including autoplay time.
    const bool cacheable=poseCount<=64 && controllerCount<=64;
    std::vector<uint32_t> key;
    if (cacheable)
    {
        const bool autoplay=r_mdl44_autoplay.GetBool() && std::isfinite(time) &&
            (!cached->StudioHeader().AutoplaySequences().empty() || !cached->StudioHeader().AutoplayLocks().empty());
        bool timed=autoplay && cached->StudioHeader().AutoplayDynamic().size()!=cached->StudioHeader().AutoplaySequences().size();
        if (autoplay) for (size_t i=0;i<cached->StudioHeader().AutoplayDynamic().size();++i) if (cached->StudioHeader().AutoplayDynamic()[i]) { timed=true; break; }
        key.reserve(8+layerCount*3+poseCount+controllerCount);
        key.push_back(static_cast<uint32_t>(sequence)); Mdl44PoseKeyFloat(key,cycle);
        key.push_back(autoplay ? 1 : 0); if (timed) Mdl44PoseKeyFloat(key,time);
        key.push_back(layerCount);
        for (unsigned int i=0;i<layerCount;++i)
        { key.push_back(static_cast<uint32_t>(layers[i].sequence)); Mdl44PoseKeyFloat(key,layers[i].cycle); Mdl44PoseKeyFloat(key,layers[i].weight); }
        key.push_back(poseParameters ? poseCount+1 : 0);
        if (poseParameters) for (unsigned int i=0;i<poseCount;++i) Mdl44PoseKeyFloat(key,poseParameters[i]);
        key.push_back(controllers ? controllerCount+1 : 0);
        if (controllers) for (unsigned int i=0;i<controllerCount;++i) Mdl44PoseKeyFloat(key,controllers[i]);
        for (size_t i=cached->poseCache.size();i>0;--i)
            if (cached->poseCache[i-1].key==key)
            {
                StudioPoseCacheEntry &entry=cached->poseCache[i-1];
                if (result) *result=&entry;
                if (!result || entry.world.empty()) pose=entry.pose;
                if (baseApplied) *baseApplied=entry.baseApplied;
                return true;
            }
    }
    const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
    Mdl44GroupSource *src=Mdl44GetGroupSource(cached,0); if (!src) return false;
    if (!StudioBoneBlend::InitPose(skeleton,pose)) return false;
    const bool animated=Mdl44ApplySequence(cached,sequence,cycle,1.0f,poseParameters,poseCount,pose);
    if (baseApplied) *baseApplied=animated;
    if (layers && layerCount<=STUDIO_MODEL_MAX_LAYERS) for(unsigned int i=0;i<layerCount;++i)
        Mdl44ApplySequence(cached,layers[i].sequence,layers[i].cycle,layers[i].weight,poseParameters,poseCount,pose);
    // SE2007 captures global locks after overlays, applies autoplay, then
    // resolves the saved contacts before adding bone controllers.
    const bool runAutoplay=r_mdl44_autoplay.GetBool() && std::isfinite(time);
    std::vector<Mdl44Pose::SequenceLockTarget> autoplayLocks;
    if (runAutoplay && !StudioBoneIK::WithLocks(cached->StudioHeader().HasIK() && !cached->StudioHeader().AutoplayLocks().empty(),
        [&]() { return Mdl44Pose::CaptureAutoplayLocks(skeleton,cached->StudioHeader().IKChains(),cached->StudioHeader().AutoplayLocks(),pose,autoplayLocks); },
        [&]() {
        if (!Mdl44ApplyCachedAutoplayStack(cached,poseParameters,poseCount,pose))
          for (size_t i=0;i<cached->StudioHeader().AutoplaySequences().size();++i)
        {
            const int autoplay=cached->StudioHeader().AutoplaySequences()[i]; double phase=0;
            if (i>=cached->StudioHeader().AutoplayDynamic().size() || cached->StudioHeader().AutoplayDynamic()[i])
            {
                int flags=0; float duration=0;
                if (!Mdl44SequenceInfoForPose(cached,autoplay,poseParameters,poseCount,flags,duration)) continue;
                if (std::isfinite(duration) && duration>0)
                { phase=std::fmod(static_cast<double>(time)/duration,1.0); if (phase<0) phase+=1.0; }
            }
            if (!Mdl44ApplyCachedAutoplay(cached,autoplay,static_cast<float>(phase),poseParameters,poseCount,pose))
                Mdl44ApplySequence(cached,autoplay,static_cast<float>(phase),1.0f,poseParameters,poseCount,pose);
        }
        return true;
        },
        [&]() {
        if (autoplayLocks.empty()) return true;
        Mdl44Pose::Source lockSource={}; lockSource.masterSkeleton=&skeleton;
        std::vector<Mdl44Animation::LocalPose> locked=pose;
        if (!Mdl44Pose::SolveSequenceLocks(lockSource,autoplayLocks,locked)) return false;
        pose.swap(locked); return true;
        })) return false;
    if (!Mdl44Controllers::Apply(cached->studioVirtual->RootBuffer()->Data(),cached->studioVirtual->RootBuffer()->Size(),*cached->studioVirtual->RootBuffer()->Header(),controllers,controllerCount,pose)) return false;
    if (cacheable)
    {
        if (cached->poseCache.size()>=16) cached->poseCache.erase(cached->poseCache.begin());
        StudioPoseCacheEntry entry; entry.key.swap(key); entry.pose=pose; entry.baseApplied=animated;
        cached->poseCache.push_back(std::move(entry));
        if (result) *result=&cached->poseCache.back();
    }
    return true;
}

CON_COMMAND( mdl44_ik_solve_check, "Test a model's IK chain against an offset target without changing the model." )
{
    if (Cmd_Argc()!=6 && Cmd_Argc()!=8) { Msg("Usage: mdl44_ik_solve_check model chain dx dy dz [sequence cycle]\n"); return; }
    char *end=NULL; const long index=strtol(Cmd_Argv(2),&end,10);
    if (!end || *end || end==Cmd_Argv(2) || index<0) { Msg("Invalid chain index\n"); return; }
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        if (!cached->StudioHeader().HasIK() || static_cast<size_t>(index)>=cached->StudioHeader().IKChains().size()) { Msg("IK chain not found\n"); return; }
        const Mdl44IK::Chain &chain=cached->StudioHeader().IKChains()[index];
        if (chain.links.size()!=3) { Msg("IK chain does not have three links\n"); return; }
        const int sequence=Cmd_Argc()==8 ? s_Mdl44ModelInfo.FindSequence(cached->identity,Cmd_Argv(6)) : 0;
        const float cycle=Cmd_Argc()==8 ? static_cast<float>(atof(Cmd_Argv(7))) : 0.0f;
        if (sequence<0 || !std::isfinite(cycle)) { Msg("Invalid sequence or cycle\n"); return; }
        std::vector<Mdl44Animation::LocalPose> pose;
        const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
        std::vector<Mdl44Binding::Matrix> skin,bones;
        if (!Mdl44SampleBonePose(cached,0.0f,sequence,cycle,NULL,0,NULL,0,NULL,0,pose) ||
            !Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&bones)) { Msg("Cannot build model pose\n"); return; }
        Mdl44IK::Point target=Mdl44IK::Column(bones[chain.links[2].bone],3);
        target.x+=static_cast<float>(atof(Cmd_Argv(3))); target.y+=static_cast<float>(atof(Cmd_Argv(4))); target.z+=static_cast<float>(atof(Cmd_Argv(5)));
        if (!Mdl44IK::SolveTwoBone(chain.links[0].bone,chain.links[1].bone,chain.links[2].bone,target,bones))
        { Msg("IK solve unavailable for %s\n",chain.name); return; }
        const Mdl44IK::Point result=Mdl44IK::Column(bones[chain.links[2].bone],3);
        Msg("IK %s solved endpoint %.3f %.3f %.3f (target %.3f %.3f %.3f)\n",chain.name,result.x,result.y,result.z,target.x,target.y,target.z);
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

CON_COMMAND( mdl44_ik_ground_check, "Trace and solve ground IK for a model pose without changing the model." )
{
    if (Cmd_Argc()!=7) { Msg("Usage: mdl44_ik_ground_check model sequence cycle x y z\n"); return; }
    for (Mdl44ModelCache::const_iterator entry = modelloader->StudioMetadata().All().begin(); entry != modelloader->StudioMetadata().All().end(); ++entry)
    {
        Mdl44CachedModel *cached = entry->second.get();
        if (!Mdl44Sequence::EqualName(cached->originalName,Cmd_Argv(1))) continue;
        const int sequence=s_Mdl44ModelInfo.FindSequence(cached->identity,Cmd_Argv(2));
        const float cycle=static_cast<float>(atof(Cmd_Argv(3)));
        std::vector<Mdl44IK::Target> targets; std::vector<Mdl44Animation::LocalPose> pose;
        std::vector<Mdl44Binding::Matrix> skin,bones;
        if (sequence<0 || !cached->StudioHeader().HasIK() || !Mdl44CollectSequenceIKTargets(cached,sequence,cycle,NULL,0,targets) ||
            !Mdl44SampleBonePose(cached,0.0f,sequence,cycle,NULL,0,NULL,0,NULL,0,pose) ||
            !Mdl44Binding::BuildSkinMatrices(*cached->StudioHeader().RootBones(),pose,skin,&bones) || !g_pEngineTraceClient)
        { Msg("Cannot prepare ground IK\n"); return; }
        Mdl44Binding::Matrix root={}; root.m[0][0]=root.m[1][1]=root.m[2][2]=1;
        for(int j=0;j<3;++j) root.m[j][3]=static_cast<float>(atof(Cmd_Argv(4+j)));
        for(size_t j=0;j<bones.size();++j) bones[j]=Mdl44Binding::Multiply(root,bones[j]);
        for(size_t j=0;j<targets.size();++j)
        {
            const Mdl44IK::Target &target=targets[j];
            if (target.type!=Mdl44IK::Ground || target.chain<0 || static_cast<size_t>(target.chain)>=cached->StudioHeader().IKChains().size()) continue;
            const Mdl44IK::Chain &chain=cached->StudioHeader().IKChains()[target.chain];
            if (chain.links.size()!=3 || chain.links[2].bone<0 || static_cast<size_t>(chain.links[2].bone)>=bones.size()) continue;
            Mdl44IK::GroundProbe probe;
            if (!Mdl44IK::BuildGroundProbe(root,bones[chain.links[2].bone],target,probe)) continue;
            const Vector start(probe.start.x,probe.start.y,probe.start.z), end(probe.end.x,probe.end.y,probe.end.z);
            Ray_t ray; ray.Init(start,end,Vector(-probe.radius,-probe.radius,0),Vector(probe.radius,probe.radius,probe.radius*2));
            CTraceFilterWorldOnly filter; trace_t trace; g_pEngineTraceClient->TraceRay(ray,MASK_SOLID,&filter,&trace);
            if (trace.startsolid || trace.fraction>=1.0f) { Msg("IK %s: no usable ground contact\n",chain.name); continue; }
            Mdl44Binding::Matrix goal;
            const Mdl44IK::Point hit={trace.endpos.x,trace.endpos.y,trace.endpos.z}, normal={trace.plane.normal.x,trace.plane.normal.y,trace.plane.normal.z};
            if (!Mdl44IK::GroundFootTarget(probe,hit,normal,true,goal) ||
                !Mdl44IK::SolveTwoBone(chain.links[0].bone,chain.links[1].bone,chain.links[2].bone,Mdl44IK::Column(goal,3),bones))
            { Msg("IK %s: contact found, solve failed\n",chain.name); continue; }
            const Mdl44IK::Point result=Mdl44IK::Column(bones[chain.links[2].bone],3);
            Msg("IK %s: ground %.3f, solved foot %.3f %.3f %.3f\n",chain.name,trace.endpos.z,result.x,result.y,result.z);
        }
        return;
    }
    Msg("MDL 44 cache: %s is not cached\n",Cmd_Argv(1));
}

bool Mdl44ModelInfo::LocalBonePoses(const model_t *model, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *positions, float *rotations, unsigned int capacity, unsigned int &count) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !positions || !rotations || !cached->StudioHeader().RootBones() ||
        cached->StudioHeader().RootBones()->size()>capacity) return false;
    std::vector<Mdl44Animation::LocalPose> local;
    return Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,local) &&
        Mdl44Binding::CopyLocalPoses(local,positions,rotations,capacity,count);
}

bool Mdl44ModelInfo::BoneTransform(const model_t *model, int bone, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *output) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!cached || !output || !cached->StudioHeader().RootBones()) return false;
    const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
    if (bone<0 || static_cast<size_t>(bone)>=skeleton.size()) return false;
    std::vector<Mdl44Animation::LocalPose> pose;
    if (!Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,pose)) return false;
    std::vector<int> chain;
    for (int b=bone; b!=-1; ) {
        if (b<0 || static_cast<size_t>(b)>=skeleton.size() || chain.size()>=skeleton.size()) return false;
        chain.push_back(b); b=skeleton[b].Parent();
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
    if (!cached || !matrices || !cached->StudioHeader().RootBones()) return false;
    const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
    if (skeleton.size()>capacity) return false;
    std::vector<Mdl44Animation::LocalPose> pose;
    // Reuse model-space transforms for the same pose across attachments,
    // collision and draw passes. Entity-to-world is still applied by the caller.
    StudioPoseCacheEntry *entry=NULL;
    if (!Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,layerCount,controllers,controllerCount,pose,NULL,&entry)) return false;
    std::vector<Mdl44Binding::Matrix> temporary;
    std::vector<Mdl44Binding::Matrix> &world=entry ? entry->world : temporary;
    if (world.empty())
    {
        std::vector<Mdl44Binding::Matrix> skin;
        if (!Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&world)) return false;
    }
    for(size_t i=0;i<world.size();++i) std::memcpy(matrices+i*12,world[i].m,sizeof(world[i].m));
    count=static_cast<unsigned int>(world.size()); return true;
}

bool Mdl44ModelInfo::AttachmentTransform(const model_t *model, int attachment, float time, int sequence, float cycle, const float *poseParameters, unsigned int poseCount, const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, float *output) const
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model); const StudioVirtual::Attachment *record; int bone;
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
    std::vector<StudioEyeState> &eyeStates, Studio44MouthState &mouthState)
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
                    Studio44EyeProjection(eye,eyeBone,eyeTarget,
                        haveFlex && !flexResult.empty() ? &flexResult[0] : NULL,
                        static_cast<unsigned int>(flexResult.size()),eyeStates[i]);
                }
            }
        }

}

static bool Mdl44AnimatedEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body,
                                    float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount,
                                    const float *flexWeights, unsigned int flexCount, StudioFlexDelayState *flexDelay, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, StudioModelDrawPass pass, const float *worldBones, unsigned int boneCount, ModelInstanceHandle_t instance, void *proxyData, void *decals);
static void Mdl44AnimatedEntityShutdown();
static void Mdl44AnimatedEntityReleaseGpu();
static bool Mdl44RigidEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body, const float *lightingOffset, StudioModelDrawPass pass, ModelInstanceHandle_t instance, void *proxyData, void *decals);

static void Mdl44RigidEntityReleaseGpu();
static void Mdl44RigidEntityShutdown();

bool Mdl44DrawStudioModel( const StudioModelRenderInfo &info )
{
    if (!info.model || !info.name || !info.modelToWorld || info.pass < STUDIO_MODEL_DRAW_ALL || info.pass > STUDIO_MODEL_DRAW_SHADOW ||
        (!info.worldBones && info.boneCount)) return false;
    const StudioModelDrawPass pass=info.pass;
    void *decals=info.hasModelInstance ? StudioFindNativeDecals(info.modelInstance,info.proxyData,info.model) : NULL;
    return Mdl44AnimatedEntityDraw(info.model,info.name,info.modelToWorld,info.skin,info.body,
        info.time,info.sequence,info.cycle,info.layers,info.layerCount,info.flexWeights,info.flexCount,
        info.flexDelay,info.viewTarget,info.lightingOffset,info.poseParameters,info.poseCount,info.controllers,info.controllerCount,
        pass,info.worldBones,info.boneCount,info.hasModelInstance ? info.modelInstance : MODEL_INSTANCE_INVALID,info.proxyData,decals) ||
        (!info.worldBones && Mdl44RigidEntityDraw(info.model,info.name,info.modelToWorld,info.skin,info.body,
            info.lightingOffset,pass,info.hasModelInstance ? info.modelInstance : MODEL_INSTANCE_INVALID,info.proxyData,decals));
}

// Build the same bind-pose-to-decal matrices used by SE2007 StudioRender.
bool Mdl44AddNativeDecal( void *list, const model_t *model, const matrix3x4_t *worldBones,
    const Ray_t &ray, const Vector &up, IMaterial *material, float radius, int body, bool noPokeThru, int maxLod )
{
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    if (!list || !cached || !worldBones || !g_pStudioRender || !cached->StudioHeader().RootBones()) return false;
    const StudioFormat::BoneTable &bones=*cached->StudioHeader().RootBones();
    if (bones.empty() || bones.size()>MAXSTUDIOBONES) return false;
    const std::shared_ptr<const Mdl44::StudioModel> geometry=modelloader->GetStudioGeometry(model,false);
    StudioGeometryDataView view;
    if (!geometry || !geometry->GeometryData(cached->flexValid,view)) return false;
    Vector normal, u, v;
    VectorMultiply(ray.m_Delta,-1.0f,normal);
    if (VectorNormalize(normal)==0.0f) return false;
    CrossProduct(up,normal,u);
    if (VectorNormalize(u)<1e-3f)
    {
        const Vector fixup(up.y,up.z,up.x); CrossProduct(fixup,normal,u);
        if (VectorNormalize(u)<1e-3f) return false;
    }
    CrossProduct(normal,u,v);
    Mdl44Binding::Matrix worldToDecal={};
    const Vector axes[3]={u,v,normal};
    for(int r=0;r<3;++r)
    {
        for(int c=0;c<3;++c) worldToDecal.m[r][c]=axes[r][c];
        worldToDecal.m[r][3]=-DotProduct(ray.m_Start,axes[r]);
    }
    std::vector<Mdl44Binding::Matrix> poseToDecal(bones.size());
    for(size_t i=0;i<bones.size();++i)
    {
        Mdl44Binding::Matrix world,bind;
        std::memcpy(world.m,&worldBones[i][0][0],sizeof(world.m));
        if (!bones[i].ReadPoseToBone(bind.m)) return false;
        poseToDecal[i]=Mdl44Binding::Multiply(worldToDecal,Mdl44Binding::Multiply(world,bind));
    }
    return g_pStudioRender->AddNativeDecal(list,view,&poseToDecal[0].m[0][0],
        static_cast<unsigned int>(poseToDecal.size()),material,radius,body,noPokeThru,maxLod);
}

CON_COMMAND( studio_native_decal_storage_test, "Test native decal construction and ownership for a model." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_native_decal_storage_test models/path/model.mdl\n"); return; }
    model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_NOTLOADEDORREFERENCED);
    Mdl44CachedModel *cached=model ? FindOrLoadCached44(model) : NULL;
    std::shared_ptr<const Mdl44::StudioModel> geometry=model ? modelloader->GetStudioGeometry(model,false) : std::shared_ptr<const Mdl44::StudioModel>();
    StudioGeometryDataView view; bool found=false;
    IMaterial *material=materialSystemInterface->FindMaterial("debug/debugdrawflat",&found,false);
    if (!cached || !cached->StudioHeader().RootBones() || !geometry || !geometry->GeometryData(cached->flexValid,view) ||
        !material || !found || !g_pStudioRender) { Warning("studio_native_decal_storage_test: model or material unavailable\n"); return; }
    const unsigned int count=static_cast<unsigned int>(cached->StudioHeader().RootBones()->size());
    if (!count || count>MAXSTUDIOBONES) { Warning("studio_native_decal_storage_test: invalid skeleton\n"); return; }
    std::vector<Mdl44Binding::Matrix> matrices(count);
    for(unsigned int i=0;i<count;++i) for(int r=0;r<3;++r) for(int c=0;c<4;++c) matrices[i].m[r][c]=(r==c) ? 1.0f : 0.0f;
    void *list=g_pStudioRender->CreateNativeDecalList();
    const bool added=list && g_pStudioRender->AddNativeDecal(list,view,&matrices[0].m[0][0],count,material,32.0f,0,false,ADDDECAL_TO_ALL_LODS);
    const unsigned int before=g_pStudioRender->NativeDecalCount(list);
    const bool rejected=!g_pStudioRender->AddNativeDecal(list,view,&matrices[0].m[0][0],count,material,-1.0f,0,false,ADDDECAL_TO_ALL_LODS);
    const bool noLods=!g_pStudioRender->AddNativeDecal(list,view,&matrices[0].m[0][0],count,material,32.0f,0,false,0);
    const bool intact=noLods && g_pStudioRender->NativeDecalCount(list)==before;
    matrix3x4_t worldBones[MAXSTUDIOBONES]={};
    for(unsigned int i=0;i<count;++i) for(int r=0;r<3;++r) worldBones[i][r][r]=1.0f;
    Ray_t ray; ray.Init(Vector(0,0,1),Vector(0,0,0));
    const bool enginePath=Mdl44AddNativeDecal(list,model,worldBones,ray,Vector(0,1,0),material,32.0f,0,false,ADDDECAL_TO_ALL_LODS);
    void *other=g_pStudioRender->CreateNativeDecalList();
    const bool independent=other && g_pStudioRender->NativeDecalCount(other)==0 &&
        g_pStudioRender->AddNativeDecal(other,view,&matrices[0].m[0][0],count,material,32.0f,0,false,ADDDECAL_TO_ALL_LODS) &&
        g_pStudioRender->NativeDecalCount(other)==1;
    const float identity[12]={1,0,0,0,0,1,0,0,0,0,1,0};
    const bool drawn=g_pStudioRender->DrawNativeDecals(list,identity,&matrices[0].m[0][0],count,0,0,NULL,NULL,1.0f,NULL);
    g_pStudioRender->DestroyNativeDecalList(list);
    const bool survives=g_pStudioRender->NativeDecalCount(other)==1;
    g_pStudioRender->DestroyNativeDecalList(other);
    if (added && before==1 && rejected && intact && enginePath && independent && survives && drawn) Msg("studio_native_decal_storage_test: %s OK (storage, projection, draw, isolated instances, release)\n",Cmd_Argv(1));
    else Warning("studio_native_decal_storage_test: %s failed (added %d, count %u, rejected %d, intact %d, engine %d, independent %d, survives %d, drawn %d)\n",Cmd_Argv(1),added,before,rejected,intact,enginePath,independent,survives,drawn);
}

void StudioModelRenderReleaseGpu() { Mdl44AnimatedEntityReleaseGpu(); Mdl44RigidEntityReleaseGpu(); }
void StudioModelRenderShutdown() { Mdl44AnimatedEntityShutdown(); Mdl44RigidEntityShutdown(); }

// GPU geometry belongs to the loader's model entry; poses remain per entity.
static void Mdl44AnimatedEntityReleaseGpu()
{
    modelloader->ReleaseStudioGpuResources();
}
static void Mdl44AnimatedEntityShutdown()
{
    Mdl44AnimatedEntityReleaseGpu();
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin(); it!=modelloader->StudioMetadata().All().end(); ++it)
    {
        Mdl44CachedModel *model=it->second.get();
        model->animatedAttempted=false; model->animatedValid=false;
        model->animatedLogged=false; model->animatedPoseWarning=false;
    }
}
static bool Mdl44ApplySequence(Mdl44CachedModel *cached, int sequence, float cycle, float weight,
                               const float *poseParameters, unsigned int poseCount, std::vector<Mdl44Animation::LocalPose> &pose,
                               unsigned int depth)
{
    size_t groupIndex,localSequence; const StudioVirtual::Group *group; const Mdl44Sequence::Sequence *desc;
    if(!cached || !cached->StudioHeader().SequenceGroup(sequence,groupIndex,localSequence,group,desc)) return false;
    Mdl44GroupSource *bytes=Mdl44GetGroupSource(cached,groupIndex); if(!bytes) return false;
    StudioVirtualLayerContext context={cached,groupIndex,poseParameters,poseCount};
    Mdl44Pose::LayerResolver resolver={&context,StudioResolveLayer,StudioLayerPoseValue,StudioAccumulateVirtualLayer,StudioLocalLayer};
    return cached->StudioHeader().AccumulatePose(sequence,*bytes,cycle,weight,poseParameters,poseCount,pose,&resolver,depth);
}
// Both rigid and animated models use the same lighting origin and render
// state, just as they share StudioSetupLighting in SE2007.
static void StudioSetupNativeModelLighting(const float *transform, const float *illumination,
                                           const float *lightingOffset, StudioModelDrawPass pass, ModelInstanceHandle_t instance)
{
    if (pass==STUDIO_MODEL_DRAW_SHADOW || !g_pStudioRender || !materialSystemInterface) return;
    Vector position;
    for (int r=0;r<3;++r) position[r]=transform[r*4+3]+transform[r*4]*illumination[0]+
        transform[r*4+1]*illumination[1]+transform[r*4+2]*illumination[2];
    if (lightingOffset)
    {
        Vector adjusted;
        for (int r=0;r<3;++r) adjusted[r]=lightingOffset[r*4+3]+lightingOffset[r*4]*position.x+
            lightingOffset[r*4+1]*position.y+lightingOffset[r*4+2]*position.z;
        position=adjusted;
    }
    LightingState_t state;
    ITexture *cubemap=LightcacheGet(position,state);
    StudioApplyInterpolatedModelLighting(state,cubemap,lightingOffset,instance);
}
static bool Mdl44AnimatedEntityDraw(const model_t *identity, const char *name, const float *transform, unsigned int skin, int body,
                                    float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount,
                                    const float *flexWeights, unsigned int flexCount, StudioFlexDelayState *flexDelay, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, StudioModelDrawPass pass, const float *worldBones, unsigned int boneCount, ModelInstanceHandle_t instance, void *proxyData, void *decals)
{
    Mdl44CachedModel *cached=FindOrLoadCached44(identity);
    if(!cached || !cached->StudioHeader().RootBones()) return false;
    const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
    if(skeleton.empty()) return false;
    std::shared_ptr<const Mdl44::StudioModel> geometry=modelloader->GetCachedStudioGeometry(identity,cached->studioVirtual->RootBuffer());
    // Physics and other consumers can populate the shared geometry cache before
    // the first animated draw. That geometry is just as valid for rendering.
    if (geometry)
    {
        cached->animatedAttempted=true;
        cached->animatedValid=true;
    }
    if (!geometry && (!cached->animatedAttempted || cached->animatedValid))
    {
        // A newly loaded geometry generation must not reuse old GPU meshes.
        if (cached->animatedValid) modelloader->InvalidateStudioGpuData(identity);
        cached->animatedAttempted=true;
        geometry=modelloader->GetStudioGeometry(identity,false);
        cached->animatedValid=static_cast<bool>(geometry);
        if(!cached->animatedValid) Warning("MDL 44 animated entity: unable to load geometry for %s\n",name);
    }
    if(!cached->animatedValid || !geometry) return false;
    std::shared_ptr<StudioModelGpuData> gpu=modelloader->GetStudioGpuData(identity,geometry,true);
    if(!gpu)
    {
        IStudioRender *renderer = g_pStudioRender;
        if(!renderer || !materialSystemInterface) return false;
        gpu.reset(new StudioModelGpuData(renderer)); size_t skipped=0;
        if(!UploadStaticModel44(*geometry,*gpu,skipped,true,cached->flexValid ? &cached->flex : NULL) || skipped)
        { if(!cached->animatedPoseWarning) { Warning("MDL 44 animated entity: cannot upload %s\n",name); cached->animatedPoseWarning=true; } return false; }
        if(!modelloader->StoreStudioGpuData(identity,geometry,gpu,true)) return false;
    }
    bool animated=true;
    std::vector<Mdl44Binding::Matrix> matrices, animatedBones;
    if (worldBones)
    {
        if (!Mdl44Binding::BuildSkinMatricesFromWorld(skeleton,transform,worldBones,boneCount,matrices,animatedBones)) return false;
    }
    else
    {
        std::vector<Mdl44Animation::LocalPose> pose;
        const unsigned int validLayers=layers && layerCount<=STUDIO_MODEL_MAX_LAYERS ? layerCount : 0;
        if (!Mdl44SampleBonePose(cached,time,sequence,cycle,poseParameters,poseCount,layers,validLayers,
                controllers,controllerCount,pose,&animated) ||
            !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices,&animatedBones)) return false;
        if(!animated && !cached->animatedPoseWarning) { Warning("MDL 44 animated entity: unsupported sequence %d for %s; using bind pose\n",sequence,name); cached->animatedPoseWarning=true; }
    }
    if (matrices.empty()) return false;
    StudioSetupNativeModelLighting(transform,cached->studioVirtual->RootBuffer()->Header()->illumposition,lightingOffset,pass,instance);
    std::vector<float> flex;
    bool hasFlex=pass!=STUDIO_MODEL_DRAW_SHADOW && cached->flexValid && flexWeights && Mdl44Flex::Evaluate(cached->flex,flexWeights,flexCount,flex);
    std::vector<StudioEyeState> eyeStates; Studio44MouthState mouthState;
    Studio44PrepareFace(cached,transform,animatedBones,viewTarget,hasFlex,flex,eyeStates,mouthState);
    const float *delayedWeights=NULL;
    if (hasFlex && flexDelay && !flex.empty() && StudioFlexDelay::Update(*flexDelay,flex.data(),static_cast<unsigned int>(flex.size())))
        delayedWeights=flexDelay->weights;
    if(r_mdl44_eye_debug.GetBool() && !eyeStates.empty()) {
        static double nextEyeLog=0; double now=Plat_FloatTime();
        if(now>=nextEyeLog) { Msg("MDL 44 entity eyes: %s, %u eyes, first valid %d\n",name,static_cast<unsigned>(eyeStates.size()),eyeStates[0].valid?1:0); nextEyeLog=now+2; }
    }
    unsigned int selectedLod=0;
    if(!gpu->DrawSkinned(transform,skin,&matrices[0].m[0][0],static_cast<unsigned>(matrices.size()),
        cached->flexValid ? &cached->flex : NULL,hasFlex ? &flex : NULL,delayedWeights,&eyeStates,&mouthState,body,name,pass,(cached->studioVirtual->RootBuffer()->Header()->flags & STUDIOHDR_FLAGS_HASSHADOWLOD)!=0,proxyData,&selectedLod)) return false;
    if(decals && pass!=STUDIO_MODEL_DRAW_SHADOW && pass!=STUDIO_MODEL_DRAW_TRANSLUCENT)
    {
        Studio44MeshDrawCallback callback(cached->flexValid ? &cached->flex : NULL,hasFlex ? &flex : NULL,delayedWeights,&eyeStates,&mouthState);
        g_pStudioRender->DrawNativeDecals(decals,transform,&matrices[0].m[0][0],static_cast<unsigned int>(matrices.size()),body,selectedLod,&callback,proxyData,r_blend,r_colormod);
    }
    if(!cached->animatedLogged) { Msg("MDL 44 animated entity: %s, sequence %d%s\n",name,sequence,animated?"":" (bind pose)");cached->animatedLogged=true; }
    return true;
}

struct Mdl44MapCache
{
    std::shared_ptr<const Mdl44::StudioModel> model;
    std::shared_ptr<const StudioModelBuffer> source;
    const model_t *identity;
    std::shared_ptr<StudioModelGpuData> gpu;
    std::string name;
    bool loggedOpaque, loggedTranslucent, loggedVariant;
    Mdl44MapCache() : identity( NULL ), loggedOpaque( false ), loggedTranslucent( false ), loggedVariant( false ) {}
};

static Mdl44MapCache *Mdl44MapCacheCreateInternal( const char *name, const model_t *identity )
{
    if ( !name ) return NULL;
    Mdl44MapCache *cache = new Mdl44MapCache;
    if ( !cache ) return NULL;
    cache->model=identity ? modelloader->GetStudioGeometry( identity, true ) :
        modelloader->LoadStandaloneStudioGeometry( name, true );
    if ( !cache->model ) { delete cache; return NULL; }
    cache->identity = identity;
    cache->source = modelloader->StudioMetadata().GetBuffer( identity );
    cache->name = name;
    return cache;
}

Mdl44MapCache *Mdl44MapCacheCreate( const model_t *identity )
{
    Mdl44CachedModel *model=identity ? FindOrLoadCached44(identity) : NULL;
    if (!model) return NULL;
    const std::string name=model->originalName;
    return Mdl44MapCacheCreateInternal(name.c_str(),identity);
}

static Mdl44MapCache *Mdl44MapCacheCreateStandalone( const char *name )
{
    return Mdl44MapCacheCreateInternal(name,NULL);
}

bool Mdl44MapCacheCreateGpu( Mdl44MapCache *cache )
{
    if ( !cache ) return false;
    // A model identity must always resolve to the loader's current header.
    // Standalone diagnostic caches have no identity and keep their own data.
    if ( cache->identity && !FindOrLoadCached44(cache->identity) ) return false;
    const std::shared_ptr<const StudioModelBuffer> current=modelloader->StudioMetadata().GetBuffer(cache->identity);
    if ( cache->identity && !current ) return false;
    if ( current )
    {
        // Detach/reload can reuse the same pinned header allocation while the
        // loader has replaced its geometry entry. Check both generations.
        const std::shared_ptr<const Mdl44::StudioModel> replacement=
            modelloader->GetStudioGeometry(cache->identity,true);
        if ( !replacement ) return false;
        if ( current != cache->source || replacement != cache->model )
        {
            cache->gpu.reset();
            cache->model=replacement;
            cache->source=current;
            cache->loggedOpaque=cache->loggedTranslucent=cache->loggedVariant=false;
        }
    }
    if ( cache->gpu ) return true;
    Mdl44CachedModel *cached=FindCached44(cache->identity);
    if ( cached && cached->studioVirtual->RootBuffer()==cache->source && modelloader->GetCachedStudioGeometry(cache->identity,cache->source)==cache->model )
    {
        cache->gpu=modelloader->GetStudioGpuData(cache->identity,cache->model,false);
        if ( cache->gpu ) return true;
    }
    IStudioRender *renderer = g_pStudioRender;
    if ( !renderer || !materialSystemInterface ) return false;
    std::shared_ptr<StudioModelGpuData> gpu(new StudioModelGpuData( renderer ));
    size_t skipped = 0;
    if ( !UploadStaticModel44( *cache->model, *gpu, skipped ) || skipped ) return false;
    if ( cached && cached->studioVirtual->RootBuffer()==cache->source && modelloader->GetCachedStudioGeometry(cache->identity,cache->source)==cache->model &&
         !modelloader->StoreStudioGpuData(cache->identity,cache->model,gpu,false) ) return false;
    cache->gpu = gpu;
    return true;
}

// Only refresh an existing GPU generation here. Device restoration owns
// creation of released caches; this avoids repeated failed uploads per prop.
bool Mdl44MapCacheRefreshGpu( Mdl44MapCache *cache )
{
    return cache && cache->gpu && !g_LostVideoMemory && Mdl44MapCacheCreateGpu(cache);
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
    // The pinned geometry can outlive its loader entry. Never return bounds
    // from a previous model generation, even when GPU data is not needed.
    if ( cache->identity )
    {
        const std::shared_ptr<const StudioModelBuffer> current=modelloader->StudioMetadata().GetBuffer(cache->identity);
        if ( !current || current!=cache->source ||
             modelloader->GetCachedStudioGeometry(cache->identity,current)!=cache->model ) return false;
    }
    const StudioFormat::Header *header = cache->model ? cache->model->Header() : NULL;
    if ( !header || !StudioFormat::Bounds( *header, true, mins, maxs ) || !StudioFormat::ValidVector( header->illumposition ) ) return false;
    std::memcpy( illumination, header->illumposition, sizeof(header->illumposition) );
    return true;
}

bool Mdl44MapCacheDraw( Mdl44MapCache *cache, const float *transform, unsigned int skin, float alpha, StudioModelDrawPass pass, int body, const float *color, void *proxyData, void *decals )
{
    unsigned int selectedLod=0;
    if ( !Mdl44MapCacheCanDraw( cache, skin ) || !cache->model || !transform || !cache->gpu->HasSkin( skin, body ) || !cache->gpu->Draw( transform, skin, alpha, pass, body,cache->name.c_str(),color, cache->model->Header() && (cache->model->Header()->flags & STUDIOHDR_FLAGS_HASSHADOWLOD), proxyData, &selectedLod ) ) return false;
    if(decals && pass!=STUDIO_MODEL_DRAW_SHADOW && pass!=STUDIO_MODEL_DRAW_TRANSLUCENT)
    {
        const float identity[12]={1,0,0,0,0,1,0,0,0,0,1,0};
        g_pStudioRender->DrawNativeDecals(decals,transform,identity,1,body,selectedLod,NULL,proxyData,alpha,color);
    }
    if ( pass != STUDIO_MODEL_DRAW_TRANSLUCENT && cache->gpu->HasOpaque( skin ) && !cache->loggedOpaque )
    { Msg( "MDL 44 static prop opaque pass: %s\n", cache->name.c_str() ); cache->loggedOpaque = true; }
    if ( pass != STUDIO_MODEL_DRAW_OPAQUE && cache->gpu->HasTranslucent( skin ) && !cache->loggedTranslucent )
    { Msg( "MDL 44 static prop translucent pass: %s\n", cache->name.c_str() ); cache->loggedTranslucent = true; }
    if ( skin && !cache->loggedVariant )
    { Msg( "MDL 44 static prop skin %u: %s\n", skin, cache->name.c_str() ); cache->loggedVariant = true; }
    return true;
}

bool Mdl44MapCacheCanDraw( const Mdl44MapCache *cache, unsigned int skin )
{
    if ( !cache || !cache->gpu || !cache->gpu->HasSkin( skin ) ) return false;
    if ( !cache->identity ) return true; // Standalone diagnostics.
    const std::shared_ptr<const StudioModelBuffer> current=modelloader->StudioMetadata().GetBuffer(cache->identity);
    return current && current==cache->source &&
        modelloader->GetCachedStudioGeometry(cache->identity,current)==cache->model;
}

bool Mdl44MapCacheHasOpaque( const Mdl44MapCache *cache, unsigned int skin, void *proxyData )
{
    if (!Mdl44MapCacheCanDraw(cache,skin)) return false;
    const StudioFormat::Header *header=cache->model ? cache->model->Header() : NULL;
    return (header && (header->flags & STUDIOHDR_FLAGS_FORCE_OPAQUE)) || cache->gpu->HasOpaque(skin,proxyData);
}

bool Mdl44MapCacheHasTranslucent( const Mdl44MapCache *cache, unsigned int skin, void *proxyData )
{
    if (!Mdl44MapCacheCanDraw(cache,skin)) return false;
    const StudioFormat::Header *header=cache->model ? cache->model->Header() : NULL;
    return !(header && (header->flags & STUDIOHDR_FLAGS_FORCE_OPAQUE)) && cache->gpu->HasTranslucent(skin,proxyData);
}

CON_COMMAND( mdl44_shared_gpu_test, "Verify shared static GPU data for a loaded MDL 44 model." )
{
    if ( Cmd_Argc()!=2 ) { Msg("Usage: mdl44_shared_gpu_test models/path/model.mdl\n"); return; }
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin(); it!=modelloader->StudioMetadata().All().end(); ++it)
    {
        Mdl44CachedModel *model=it->second.get();
        if (!Mdl44Sequence::EqualName(model->originalName,Cmd_Argv(1))) continue;
        Mdl44MapCache *first=Mdl44MapCacheCreate(model->identity);
        Mdl44MapCache *second=Mdl44MapCacheCreate(model->identity);
        bool ok=first && second && Mdl44MapCacheCreateGpu(first) && Mdl44MapCacheCreateGpu(second) &&
            first->gpu==second->gpu && first->gpu.get()!=NULL;
        if (ok)
        {
            StudioModelGpuData *shared=second->gpu.get();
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

// Rigid draw data belongs to the loader's model generation.
struct Mdl44RigidEntry
{
    Mdl44MapCache *cache;
    bool logged;
    Mdl44RigidEntry() : cache(NULL), logged(false) {}
    ~Mdl44RigidEntry() { Mdl44MapCacheDestroy(cache); }
private:
    Mdl44RigidEntry(const Mdl44RigidEntry &);
    Mdl44RigidEntry &operator=(const Mdl44RigidEntry &);
};
static std::shared_ptr<Mdl44RigidEntry> CreateRigidEntity44(const model_t *identity)
{
    std::shared_ptr<Mdl44RigidEntry> entry(new Mdl44RigidEntry);
    entry->cache=Mdl44MapCacheCreate(identity);
    if (entry->cache && (!entry->cache->model->Header() || entry->cache->model->Header()->numbones!=1))
    { Mdl44MapCacheDestroy(entry->cache); entry->cache=NULL; }
    return entry;
}
static Mdl44RigidEntry *GetRigidEntity44(const model_t *identity)
{
    if (!identity) return NULL;
    Mdl44CachedModel *model=FindOrLoadCached44(identity);
    if (!model) return NULL;
    if (!model->rigid) model->rigid=CreateRigidEntity44(identity);
    return model->rigid.get();
}
bool Mdl44RigidEntityBounds(const char *name,float *mins,float *maxs)
{
    if (!name || !*name || *name=='*' || !mins || !maxs || std::strlen(name)>=sizeof(model_t::name)) return false;
    const size_t length=std::strlen(name);
    if (length<4 || Q_stricmp(name+length-4,".mdl")) return false;
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_NOTLOADEDORREFERENCED);
    StudioModelData data;
    const char *actual=model ? modelloader->StudioMetadata().GetName(model) : NULL;
    // A missing model may be substituted with error.mdl by the loader. This
    // query promises the requested model's bounds, not its replacement's.
    if (!actual || !Mdl44Sequence::EqualName(actual,name) ||
        !modelloader->GetStudioModelData(model,data) ||
        !(data.header->flags & STUDIOHDR_FLAGS_STATIC_PROP) || data.header->numbones!=1 ||
        !StudioFormat::ValidVector(data.header->illumposition)) return false;
    return StudioFormat::Bounds(*data.header,true,mins,maxs);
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
CON_COMMAND( studio_rigid_bounds_cache_test, "Verify rigid bounds follow the loader's header generation." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_rigid_bounds_cache_test path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData initial;
    float mins[3],maxs[3],expectedMins[3],expectedMaxs[3];
    const bool loaded=model && modelloader->GetStudioModelData(model,initial) && initial.header &&
        StudioFormat::Bounds(*initial.header,true,expectedMins,expectedMaxs) &&
        Mdl44RigidEntityBounds(name,mins,maxs) && !std::memcmp(mins,expectedMins,sizeof(mins)) &&
        !std::memcmp(maxs,expectedMaxs,sizeof(maxs));
    if (!loaded) { Warning("studio_rigid_bounds_cache_test: invalid rigid model %s\n",name); return; }
    modelloader->DetachStudioMetadata(model);
    const bool evicted=!modelloader->GetStudioModelData(model,initial);
    const bool reloaded=Mdl44RigidEntityBounds(name,mins,maxs) &&
        !std::memcmp(mins,expectedMins,sizeof(mins)) && !std::memcmp(maxs,expectedMaxs,sizeof(maxs));
    StudioModelData restored;
    const bool owned=modelloader->GetStudioModelData(model,restored) && restored.header && restored.header->version==44;
    const bool rejected=!Mdl44RigidEntityBounds("models/codex_missing_rigid_test.mdl",mins,maxs) &&
        !Mdl44RigidEntityBounds("*1",mins,maxs);
    if (evicted && reloaded && owned && rejected)
        Msg("studio_rigid_bounds_cache_test: %s OK (evicted, reloaded, owned, invalid rejected)\n",name);
    else Warning("studio_rigid_bounds_cache_test: %s failed (evicted %d, reload %d, owned %d, rejected %d)\n",
        name,evicted,reloaded,owned,rejected);
}
static bool Mdl44RigidEntityDraw(const model_t *identity,const char *name,const float *transform,unsigned int skin,int body,const float *lightingOffset,StudioModelDrawPass pass,ModelInstanceHandle_t instance,void *proxyData,void *decals)
{
    Mdl44RigidEntry *entry=GetRigidEntity44(identity);
    if(!entry || !entry->cache || !Mdl44MapCacheCreateGpu(entry->cache)) return false;
    // Rigid entities bypass the normal studio renderer's lighting setup.
    // Recompute it for this instance instead of inheriting the previous draw.
    if(lightingOffset)
    {
        static bool loggedRelativeLighting=false;
        if(!loggedRelativeLighting) { Msg("MDL 44 relative lighting: using reference for %s\n",name); loggedRelativeLighting=true; }
    }
    float mins[3],maxs[3],illumination[3];
    if (Mdl44MapCacheBounds(entry->cache,mins,maxs,illumination))
        StudioSetupNativeModelLighting(transform,illumination,lightingOffset,pass,instance);
    if(!Mdl44MapCacheDraw(entry->cache,transform,skin,r_blend,pass,body,r_colormod,proxyData,decals)) return false;
    if(!entry->logged) { Msg("MDL 44 rigid entity: %s\n",name); entry->logged=true; }
    return true;
}
static void Mdl44RigidEntityReleaseGpu()
{
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin(); it!=modelloader->StudioMetadata().All().end(); ++it)
        if (it->second->rigid) Mdl44MapCacheReleaseGpu(it->second->rigid->cache);
}
static void Mdl44RigidEntityShutdown()
{
    for (Mdl44ModelCache::const_iterator it=modelloader->StudioMetadata().All().begin(); it!=modelloader->StudioMetadata().All().end(); ++it)
        it->second->rigid.reset();
}

CON_COMMAND( mdl44_missing_include_test, "Test a model with a missing included MDL." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_missing_include_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    std::vector<unsigned char> bytes; StudioFormat::Header header;
    if (!StudioReadModelFile(name,bytes) || !StudioFormat::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header) ||
        header.numincludemodels<1 || header.includemodelindex<0 ||
        static_cast<size_t>(header.includemodelindex)>bytes.size() || bytes.size()-header.includemodelindex<8)
    { Warning("mdl44_missing_include_test: model has no valid includes\n"); return; }
    const size_t record=static_cast<size_t>(header.includemodelindex);
    const int offset=StudioFormat::ReadI32(bytes.data(),record+4);
    std::string original;
    if (!Mdl44Sequence::RelativeString(bytes.data(),header.length,record,offset,original) || original.empty())
    { Warning("mdl44_missing_include_test: invalid include name\n"); return; }
    model_t identity={};
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *baseline=FindCached44(&identity);
    const size_t groupCount=baseline ? baseline->studioVirtual->model.Groups().size() : 0;
    const size_t localSequences=baseline ? baseline->studioVirtual->model.Groups()[0].sequences.sequences.size() : 0;
    // Replace the first character without changing any record offsets.
    bytes[record+static_cast<size_t>(offset)]='?';
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *partial=FindCached44(&identity);
    const bool ok=groupCount>1 && partial && partial->studioVirtual->model.Groups().size()<groupCount &&
        partial->studioVirtual->model.Groups().size()==partial->studioVirtual->sources.size() &&
        partial->studioVirtual->model.Groups()[0].sequences.sequences.size()==localSequences;
    modelloader->DetachStudioMetadata(&identity);
    if (ok) Msg("mdl44_missing_include_test: %s OK (root retained, missing group skipped)\n",name);
    else Warning("mdl44_missing_include_test: %s failed\n",name);
}

CON_COMMAND( mdl44_native_queries_test, "Compare native sequence, bone and attachment queries with parsed metadata." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_native_queries_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1); std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_native_queries_test: cannot read %s\n",name); return; }
    model_t identity={}; identity.type=mod_studio; modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *cached=FindCached44(&identity);
    size_t sequences=0,bones=0,attachments=0,errors=0,included=0;
    StudioModelData retainedGroup; int retainedChecksum=0;
    std::unique_ptr<CStudioHdr> retainedHeader;
    std::weak_ptr<StudioVirtualModelData> virtualLifetime;
    int retainedSequence=-1,retainedAttachment=-1,retainedLayerSequence=-1,retainedLockSequence=-1,retainedEventSequence=-1; Mdl44Sequence::Layer retainedLayer={}; Mdl44Sequence::IKLock retainedSequenceLock={}; unsigned int retainedFirstAnimation=0; float retainedFirstWeight=0; std::string retainedLabel,retainedAttachmentName,retainedIKName;
    bool retainedIKValid=false; size_t retainedIKCount=0; std::string retainedPoseName,retainedNodeName;
    std::string retainedEventOptions,retainedEventName; int retainedEventId=0,retainedEventType=0; float retainedEventCycle=0;
    std::vector<int> retainedAutoplay; std::vector<unsigned char> retainedDynamic; size_t retainedLockCount=0; int retainedTransition=-1; bool hasRetainedTransition=false;
    if (!cached || !cached->StudioHeader().RootBones()) ++errors;
    else
    {
        const StudioVirtual::Model &vm=cached->studioVirtual->model;
        const CStudioHdr studio=cached->StudioHeader();
        const StudioModelData rootData=studio.GroupStudioHeader(0);
        std::vector<Mdl44IK::Chain> parsedChains;
        const bool parsedIK=rootData.header && Mdl44IK::Parse(rootData.bytes,rootData.length,parsedChains);
        if (cached->StudioHeader().HasIK()!=parsedIK || &cached->StudioHeader().IKChains()!=&vm.Groups()[0].ikChains ||
            (parsedIK && parsedChains.size()!=cached->StudioHeader().IKChains().size())) ++errors;
        else if (parsedIK) for (size_t i=0;i<parsedChains.size();++i)
        {
            const Mdl44IK::Chain &a=parsedChains[i],&b=cached->StudioHeader().IKChains()[i];
            if (!Mdl44IK::SameName(a.name,b.name) || a.linkType!=b.linkType || a.links.size()!=b.links.size()) { ++errors; continue; }
            for (size_t j=0;j<a.links.size();++j)
                if (a.links[j].bone!=b.links[j].bone || std::memcmp(a.links[j].kneeDirection,b.links[j].kneeDirection,sizeof(a.links[j].kneeDirection))) ++errors;
        }
        retainedHeader.reset(new CStudioHdr(studio));
        retainedIKValid=studio.HasIK(); retainedIKCount=studio.IKChains().size();
        retainedAutoplay=studio.AutoplaySequences(); retainedDynamic=studio.AutoplayDynamic(); retainedLockCount=studio.AutoplayLocks().size();
        if (retainedIKCount) retainedIKName=studio.IKChains()[0].name;
        if (studio.GetNumPoseParameters()) retainedPoseName=studio.pPoseParameter(0)->name;
        if (studio.GetNumNodes())
        {
            retainedNodeName=studio.NodeName(1);
            hasRetainedTransition=studio.GetTransition(1,1,retainedTransition);
        }
        virtualLifetime=cached->studioVirtual;
        for (size_t i=0;i<vm.Sequences().size();++i)
            if (vm.Sequences()[i].group && studio.pSeqdesc(static_cast<int>(i)))
            {
                retainedSequence=static_cast<int>(i);
                retainedLabel=studio.pSeqdesc(retainedSequence)->label;
                if (!studio.pSeqdesc(retainedSequence)->animations.empty()) retainedFirstAnimation=studio.pSeqdesc(retainedSequence)->animations[0];
                if (!studio.pSeqdesc(retainedSequence)->boneWeights.empty()) retainedFirstWeight=studio.pSeqdesc(retainedSequence)->boneWeights[0];
                break;
            }
        for (size_t i=0;i<vm.Attachments().size();++i)
            if (vm.Attachments()[i].group)
            {
                const StudioVirtual::Attachment *attachment=NULL; int bone=-1;
                if (studio.pAttachment(static_cast<int>(i),attachment,bone))
                { retainedAttachment=static_cast<int>(i); retainedAttachmentName=attachment->name; break; }
            }
        if (studio.GetRenderHdr()!=cached->studioVirtual->RootBuffer()->Header() ||
            studio.GroupStudioHeader(0).header!=studio.GetRenderHdr() || studio.GetNumSeq()!=static_cast<int>(vm.Sequences().size()) ||
            studio.pSeqdesc(-1) || studio.pSeqdesc(studio.GetNumSeq()) || studio.FindSequence(NULL)!=-1 || studio.FindBone(NULL)!=-1 ||
            studio.iRelativeSeq(-1,0)!=-1 || studio.iRelativeAnim(studio.GetNumSeq(),0)!=-1 ||
            studio.GetSharedPoseParameter(-1,0)!=-1) ++errors;
        for (size_t g=0;g<vm.Groups().size();++g)
        {
            const StudioModelData group=studio.GroupStudioHeader(g);
            if (!group.header || group.header!=cached->studioVirtual->sources[g].buffer->Header()) { ++errors; continue; }
            if (g==1) { retainedGroup=group; retainedChecksum=group.header->checksum; }
            const StudioVirtual::Group &entry=vm.Groups()[g];
            if (entry.sequences.owner!=cached->studioVirtual->sources[g].buffer ||
                entry.animations.owner!=cached->studioVirtual->sources[g].buffer ||
                entry.sourceOwner!=cached->studioVirtual->sources[g].buffer) ++errors;
            std::vector<Mdl44Blend::PoseParameter> directPoses;
            if (!Mdl44Blend::ParseParameters(group.bytes,group.length,directPoses) || directPoses.size()!=entry.poseDescriptions.size()) ++errors;
            else for (size_t j=0;j<directPoses.size();++j)
            {
                const Mdl44Blend::PoseParameter &a=directPoses[j],&b=entry.poseDescriptions[j];
                if (a.name!=b.name || a.start!=b.start || a.end!=b.end || a.loop!=b.loop) ++errors;
            }
            for (size_t j=0;j<entry.masterAttachment.size();++j)
                if (studio.RemapGroupAttachment(g,static_cast<int>(j))!=entry.masterAttachment[j]) ++errors;
            const size_t nodeCount=entry.sequences.nodes.size();
            if (entry.sequences.transitions.size!=nodeCount*nodeCount ||
                (nodeCount && entry.sequences.transitions.data!=group.bytes+group.header->localnodeindex) ||
                (!nodeCount && entry.sequences.transitions.data)) ++errors;
            if (entry.masterNode.size()!=entry.sequences.nodes.size()) ++errors;
            else for (size_t j=0;j<entry.masterNode.size();++j)
            {
                const int global=entry.masterNode[j]+1;
                if (!studio.NodeName(global) || !Mdl44Sequence::EqualName(studio.NodeName(global),entry.sequences.nodes[j])) ++errors;
            }
        }
        if (studio.GroupStudioHeader(vm.Groups().size()).header || studio.pSeqStudioHdr(-1).header || studio.pAnimStudioHdr(-1).header) ++errors;
        for (size_t i=0;i<vm.Animations().size();++i)
        {
            const StudioVirtual::Entry &where=vm.Animations()[i];
            if (studio.pAnimStudioHdr(static_cast<int>(i)).header!=cached->studioVirtual->sources[where.group].buffer->Header()) ++errors;
        }
        float parameters[64]; for (int p=0;p<64;++p) parameters[p]=static_cast<float>(p)/64;
        for (size_t i=0;i<vm.Sequences().size();++i)
        {
            const Mdl44Sequence::Sequence *seq=vm.GetSequence(i);
            if (!seq) { ++errors; continue; }
            if (studio.pSeqStudioHdr(static_cast<int>(i)).header!=cached->studioVirtual->sources[vm.Sequences()[i].group].buffer->Header()) ++errors;
            const char *label=s_Mdl44ModelInfo.SequenceName(&identity,static_cast<int>(i));
            const char *activity=s_Mdl44ModelInfo.SequenceActivityName(&identity,static_cast<int>(i));
            const StudioVirtual::Entry &seqEntry=vm.Sequences()[i];
            const StudioModelData seqGroup=studio.GroupStudioHeader(seqEntry.group); const char *rawActivity=NULL; int rawWeight=0,actualWeight=0;
            if (seqGroup.header && seqEntry.index<=INT_MAX)
            {
                const size_t at=static_cast<size_t>(seqGroup.header->localseqindex)+seqEntry.index*212;
                const int32_t count=StudioFormat::ReadI32(seqGroup.bytes,at+56), offset=StudioFormat::ReadI32(seqGroup.bytes,at+60);
                if (count<=0 || offset<0 || seq->animations.size()!=static_cast<size_t>(count) || seq->animations.data!=seqGroup.bytes+at+offset) ++errors;
                const int32_t weightOffset=StudioFormat::ReadI32(seqGroup.bytes,at+156);
                if (weightOffset<0 || seq->boneWeights.size()!=static_cast<size_t>(seqGroup.header->numbones) ||
                    (seq->boneWeights.size() && seq->boneWeights.data!=seqGroup.bytes+at+weightOffset)) ++errors;
                const int32_t layerCount=StudioFormat::ReadI32(seqGroup.bytes,at+148), layerOffset=StudioFormat::ReadI32(seqGroup.bytes,at+152);
                if (layerCount<0 || layerOffset<0 || seq->layers.size()!=static_cast<size_t>(layerCount) ||
                    (layerCount && seq->layers.data!=seqGroup.bytes+at+layerOffset)) ++errors;
                if (retainedLayerSequence<0 && seqEntry.group && !seq->layers.empty())
                { retainedLayerSequence=static_cast<int>(i); retainedLayer=seq->layers[0]; }
                const int32_t lockCount=StudioFormat::ReadI32(seqGroup.bytes,at+164), lockOffset=StudioFormat::ReadI32(seqGroup.bytes,at+168);
                if (lockCount<0 || lockOffset<0 || seq->ikLocks.size()!=static_cast<size_t>(lockCount) ||
                    (lockCount && seq->ikLocks.data!=seqGroup.bytes+at+lockOffset)) ++errors;
                if (retainedLockSequence<0 && seqEntry.group && !seq->ikLocks.empty())
                { retainedLockSequence=static_cast<int>(i); retainedSequenceLock=seq->ikLocks[0]; }
                const int32_t eventCount=StudioFormat::ReadI32(seqGroup.bytes,at+24), eventOffset=StudioFormat::ReadI32(seqGroup.bytes,at+28);
                if (eventCount<0 || eventOffset<0 || seq->events.rawCount!=static_cast<size_t>(eventCount) ||
                    (eventCount && seq->events.data!=seqGroup.bytes+at+eventOffset)) ++errors;
                if (retainedEventSequence<0 && seqEntry.group && !seq->events.empty())
                {
                    Mdl44Sequence::EventData event;
                    if (!studio.SequenceEvent(static_cast<int>(i),0,event)) ++errors;
                    else { retainedEventSequence=static_cast<int>(i); retainedEventCycle=event.cycle; retainedEventId=event.event;
                        retainedEventType=event.type; retainedEventOptions=event.options; retainedEventName=event.name; }
                }
            }
            if (studio.pSeqdesc(static_cast<int>(i))!=seq || !label || seq->label!=label || !seqGroup.header || seqEntry.index>INT_MAX ||
                !StudioFormat::LocalSequenceString(seqGroup.bytes,seqGroup.length,*seqGroup.header,static_cast<int>(seqEntry.index),true,rawActivity) ||
                rawActivity!=activity || !StudioFormat::LocalSequenceActivityWeight(seqGroup.bytes,seqGroup.length,*seqGroup.header,static_cast<int>(seqEntry.index),rawWeight) ||
                !s_Mdl44ModelInfo.SequenceActivityWeight(&identity,static_cast<int>(i),actualWeight) || rawWeight!=actualWeight) ++errors;
            const StudioVirtual::Group &group=vm.Groups()[vm.Sequences()[i].group];
            const StudioVirtual::Entry &boundsEntry=vm.Sequences()[i];
            const StudioModelData boundsGroup=studio.GroupStudioHeader(boundsEntry.group);
            float directMin[3],directMax[3],queryMin[3],queryMax[3];
            const bool directBounds=boundsGroup.header && boundsEntry.index<=INT_MAX &&
                StudioFormat::LocalSequenceBounds(boundsGroup.bytes,boundsGroup.length,*boundsGroup.header,static_cast<int>(boundsEntry.index),directMin,directMax);
            const bool queryBounds=s_Mdl44ModelInfo.SequenceBounds(&identity,static_cast<int>(i),queryMin,queryMax);
            float sourceIn=0,sourceOut=0,queryIn=0,queryOut=0;
            const bool sourceFade=boundsGroup.header && boundsEntry.index<=INT_MAX &&
                StudioFormat::LocalSequenceFade(boundsGroup.bytes,boundsGroup.length,*boundsGroup.header,static_cast<int>(boundsEntry.index),sourceIn,sourceOut);
            const bool validIn=sourceFade && std::isfinite(sourceIn) && sourceIn>=0.0f;
            const bool validOut=sourceFade && std::isfinite(sourceOut) && sourceOut>=0.0f;
            const bool queryInOK=s_Mdl44ModelInfo.SequenceFadeInTime(&identity,static_cast<int>(i),queryIn);
            const bool queryOutOK=s_Mdl44ModelInfo.SequenceFadeOutTime(&identity,static_cast<int>(i),queryOut);
            if (validIn!=queryInOK || validOut!=queryOutOK || (validIn && sourceIn!=queryIn) || (validOut && sourceOut!=queryOut)) ++errors;
            if (directBounds!=queryBounds || (directBounds && (std::memcmp(directMin,queryMin,sizeof(directMin)) ||
                std::memcmp(directMax,queryMax,sizeof(directMax))))) ++errors;
            if (s_Mdl44ModelInfo.SequenceEventCount(&identity,static_cast<int>(i))!=static_cast<int>(seq->events.size())) ++errors;
            const StudioModelData eventGroup=studio.pSeqStudioHdr(static_cast<int>(i));
            for (size_t j=0;j<seq->events.size();++j)
            {
                Mdl44Sequence::EventData raw; float cycle=0; int event=0,type=0; const char *options=NULL,*name=NULL;
                if (!eventGroup.header || !Mdl44Sequence::ReadEvent(eventGroup.bytes,eventGroup.length,seq->events[j].offset,raw) ||
                    !s_Mdl44ModelInfo.SequenceEvent(&identity,static_cast<int>(i),static_cast<int>(j),cycle,event,type,options,name) ||
                    cycle!=raw.cycle || event!=raw.event || type!=raw.type || options!=raw.options || name!=raw.name) ++errors;
            }
            for (size_t j=0;j<group.masterBone.size();++j)
                if (studio.RemapSeqBone(static_cast<int>(i),static_cast<int>(j))!=group.masterBone[j]) ++errors;
            for (size_t j=0;j<group.masterIKChain.size();++j)
                if (studio.RemapSeqIKChain(static_cast<int>(i),static_cast<int>(j))!=
                    (group.ikValid ? group.masterIKChain[j] : -1)) ++errors;
            if (studio.RemapSeqBone(static_cast<int>(i),-1)!=-1 ||
                studio.RemapSeqIKChain(static_cast<int>(i),static_cast<int>(group.masterIKChain.size()))!=-1) ++errors;
            for (size_t j=0;j<group.masterSequence.size();++j)
                if (studio.iRelativeSeq(static_cast<int>(i),static_cast<int>(j))!=static_cast<int>(group.masterSequence[j]) ||
                    studio.GroupSequence(vm.Sequences()[i].group,static_cast<int>(j))!=static_cast<int>(group.masterSequence[j])) ++errors;
            for (size_t j=0;j<group.masterAnimation.size();++j)
                if (studio.iRelativeAnim(static_cast<int>(i),static_cast<int>(j))!=static_cast<int>(group.masterAnimation[j])) ++errors;
            std::vector<float> local;
            if (!studio.LocalPoseParameters(static_cast<int>(i),parameters,64,local) || local.size()!=group.masterPose.size()) ++errors;
            else for (size_t j=0;j<local.size();++j)
            {
                const int shared=group.masterPose[j];
                if (studio.GetSharedPoseParameter(static_cast<int>(i),static_cast<int>(j))!=shared ||
                    local[j]!=(shared>=0 && shared<64 ? parameters[shared] : 0.0f)) ++errors;
            }
            if (studio.iRelativeSeq(static_cast<int>(i),-1)!=-1 ||
                studio.iRelativeAnim(static_cast<int>(i),static_cast<int>(group.masterAnimation.size()))!=-1) ++errors;
            if (vm.Sequences()[i].group) ++included;
            ++sequences;
        }
        // Verify lookup and weighted listings against included group records.
        if (studio.GetNumPoseParameters()!=static_cast<int>(vm.PoseParameters().size()) || studio.pPoseParameter(-1) ||
            studio.pPoseParameter(studio.GetNumPoseParameters())) ++errors;
        for (int i=0;i<studio.GetNumPoseParameters();++i)
        {
            const Mdl44Blend::PoseParameter *p=studio.pPoseParameter(i); const char *name=NULL; float start=0,end=0,loop=0;
            if (!p || !s_Mdl44ModelInfo.PoseParameter(&identity,i,name,start,end,loop) || name!=p->name ||
                start!=p->start || end!=p->end || loop!=p->loop) ++errors;
        }
        const char *targetActivity="ACT_IDLE"; int expectedCount=0,expectedBest=-1,bestWeight=-1;
        std::vector<Studio44ActivitySequence> listed(vm.Sequences().size());
        const int listedCount=s_Mdl44ModelInfo.ActivitySequences(&identity,targetActivity,listed.empty()?NULL:listed.data(),static_cast<unsigned int>(listed.size()));
        for (size_t i=0;i<vm.Sequences().size();++i)
        {
            const char *activity=studio.SequenceString(static_cast<int>(i),true); int weight=0;
            if (!activity || !Mdl44Sequence::EqualName(activity,targetActivity)) continue;
            if (!studio.SequenceActivityWeight(static_cast<int>(i),weight)) { ++errors; continue; }
            if (expectedCount>=listedCount || listed[expectedCount].sequence!=static_cast<int>(i) || listed[expectedCount].weight!=weight) ++errors;
            ++expectedCount; const int rank=weight>0 ? weight : 1;
            if (rank>bestWeight) { bestWeight=rank; expectedBest=static_cast<int>(i); }
        }
        if (listedCount!=expectedCount || s_Mdl44ModelInfo.FindActivity(&identity,targetActivity)!=expectedBest) ++errors;
        const StudioFormat::BoneTable &skeleton=vm.Groups()[0].bones;
        StudioFormat::BoneView invalidView={NULL};
        if (studio.pBoneView(-1,invalidView) || invalidView.record ||
            studio.pBoneView(static_cast<int>(skeleton.size()),invalidView) || invalidView.record) ++errors;
        float invalidTransform[12]; for (int i=0;i<12;++i) invalidTransform[i]=123.0f;
        if (studio.BoneToBoneTransform(-1,0,invalidTransform) ||
            studio.BoneToBoneTransform(0,static_cast<int>(skeleton.size()),invalidTransform) ||
            studio.BoneToBoneTransform(0,0,NULL)) ++errors;
        for (int i=0;i<12;++i) if (invalidTransform[i]!=123.0f) ++errors;
        for (size_t i=0;i<skeleton.size();++i)
        {
            const StudioFormat::BoneView &bone=skeleton[i]; int parent=0,physics=0,contents=0; const char *surface=NULL, *boneName=NULL;
            StudioFormat::bone_t rawBone; const char *rawName=NULL, *rawSurface=NULL;
            if (!studio.pBone(static_cast<int>(i),rawBone,rawName,rawSurface)) { ++errors; continue; }
            StudioFormat::BoneView direct;
            if (!studio.pBoneView(static_cast<int>(i),direct) || direct.record!=bone.record ||
                direct.Name()!=rawName || direct.Parent()!=rawBone.parent) ++errors;
            Mdl44Binding::Matrix expectedTransform; float actualTransform[12],rawTransform[12];
            const StudioModelData rootData=studio.GroupStudioHeader(0);
            if (!Mdl44Binding::BoneToBone(skeleton,0,static_cast<int>(i),expectedTransform) ||
                !Studio44BoneQueries::BoneToBone(rootData,0,static_cast<int>(i),rawTransform) ||
                !s_Mdl44ModelInfo.BoneToBoneTransform(&identity,0,static_cast<int>(i),actualTransform) ||
                std::memcmp(expectedTransform.m,actualTransform,sizeof(actualTransform)) ||
                std::memcmp(rawTransform,actualTransform,sizeof(actualTransform))) ++errors;
            if (s_Mdl44ModelInfo.FindBone(&identity,bone.Name())!=static_cast<int>(i) ||
                !s_Mdl44ModelInfo.BoneName(&identity,static_cast<int>(i),boneName) || !boneName || bone.Name()!=boneName ||
                !s_Mdl44ModelInfo.BoneParent(&identity,static_cast<int>(i),parent) || parent!=bone.Parent() ||
                !s_Mdl44ModelInfo.PhysicsBone(&identity,static_cast<int>(i),physics) || physics!=rawBone.physicsBone ||
                !s_Mdl44ModelInfo.BoneCollisionInfo(&identity,static_cast<int>(i),contents,surface) ||
                contents!=rawBone.contents || !surface || std::strcmp(surface,rawSurface)) ++errors;
            ++bones;
        }
        for (size_t i=0;i<vm.Attachments().size();++i)
        {
            const StudioVirtual::Attachment *record=NULL; int expected=-1,actual=-1,flags=0; float local[12],rawLocal[12];
            const StudioVirtual::Entry &where=vm.Attachments()[i];
            const StudioModelData group=studio.GroupStudioHeader(where.group);
            if (!vm.GetAttachment(i,record,expected) || !group.header || where.index>INT_MAX ||
                !StudioFormat::AttachmentLocalTransform(group.bytes,group.length,*group.header,static_cast<int>(where.index),rawLocal) ||
                !StudioFormat::AttachmentFlags(group.bytes,group.length,*group.header,static_cast<int>(where.index),flags) ||
                !s_Mdl44ModelInfo.AttachmentBone(&identity,static_cast<int>(i),actual) || actual!=expected ||
                s_Mdl44ModelInfo.AttachmentFlags(&identity,static_cast<int>(i))!=flags ||
                !s_Mdl44ModelInfo.AttachmentLocalTransform(&identity,static_cast<int>(i),local) ||
                std::memcmp(local,rawLocal,sizeof(local))) ++errors;
            if (skeleton.size())
            {
                Mdl44Binding::Matrix attachmentMatrix; float oldPosition[3],newPosition[3];
                const bool direct=s_Mdl44ModelInfo.AttachmentLocalTransform(&identity,static_cast<int>(i),&attachmentMatrix.m[0][0]) &&
                    Mdl44Binding::AttachmentPositionInBoneSpace(skeleton,expected,0,attachmentMatrix,oldPosition);
                const bool current=s_Mdl44ModelInfo.AttachmentPositionInBoneSpace(&identity,static_cast<int>(i),0,newPosition);
                if (direct!=current || (direct && std::memcmp(oldPosition,newPosition,sizeof(oldPosition)))) ++errors;
            }
            ++attachments;
        }
    }
    modelloader->DetachStudioMetadata(&identity);
    if (retainedGroup.header && (retainedGroup.header->version!=44 || retainedGroup.header->checksum!=retainedChecksum)) ++errors;
    if (retainedHeader)
    {
        if (virtualLifetime.expired() || !retainedHeader->GetRenderHdr() ||
            (retainedSequence>=0 && (!retainedHeader->pSeqdesc(retainedSequence) ||
             retainedHeader->pSeqdesc(retainedSequence)->label!=retainedLabel ||
             retainedHeader->pSeqdesc(retainedSequence)->animations.empty() ||
             retainedHeader->pSeqdesc(retainedSequence)->animations[0]!=retainedFirstAnimation ||
             (retainedHeader->pSeqdesc(retainedSequence)->boneWeights.size() && retainedHeader->pSeqdesc(retainedSequence)->boneWeights[0]!=retainedFirstWeight) ||
             !retainedHeader->pSeqStudioHdr(retainedSequence).header))) ++errors;
        if (retainedEventSequence>=0)
        {
            Mdl44Sequence::EventData event;
            if (!retainedHeader->SequenceEvent(retainedEventSequence,0,event) || event.cycle!=retainedEventCycle ||
                event.event!=retainedEventId || event.type!=retainedEventType || event.options!=retainedEventOptions || event.name!=retainedEventName) ++errors;
        }
        if (retainedLockSequence>=0)
        {
            const Mdl44Sequence::Sequence *seq=retainedHeader->pSeqdesc(retainedLockSequence);
            if (!seq || seq->ikLocks.empty()) ++errors;
            else
            {
                const Mdl44Sequence::IKLock lock=seq->ikLocks[0];
                if (lock.chain!=retainedSequenceLock.chain || lock.flags!=retainedSequenceLock.flags ||
                    lock.positionWeight!=retainedSequenceLock.positionWeight || lock.localRotationWeight!=retainedSequenceLock.localRotationWeight) ++errors;
            }
        }
        if (retainedLayerSequence>=0)
        {
            const Mdl44Sequence::Sequence *seq=retainedHeader->pSeqdesc(retainedLayerSequence);
            if (!seq || seq->layers.empty()) ++errors;
            else
            {
                const Mdl44Sequence::Layer layer=seq->layers[0];
                if (layer.sequence!=retainedLayer.sequence || layer.pose!=retainedLayer.pose || layer.flags!=retainedLayer.flags ||
                    layer.validTiming!=retainedLayer.validTiming || std::memcmp(&layer.start,&retainedLayer.start,sizeof(float)*4)) ++errors;
            }
        }
        int afterTransition=-1;
        if (hasRetainedTransition && (!retainedHeader->GetTransition(1,1,afterTransition) || afterTransition!=retainedTransition)) ++errors;
        if ((!retainedNodeName.empty() && (!retainedHeader->NodeName(1) || retainedHeader->NodeName(1)!=retainedNodeName)) ||
            retainedHeader->NodeName(0) || retainedHeader->NodeName(retainedHeader->GetNumNodes()+1)) ++errors;
        if ((!retainedPoseName.empty() && (!retainedHeader->pPoseParameter(0) || retainedHeader->pPoseParameter(0)->name!=retainedPoseName)) ||
            retainedHeader->pPoseParameter(-1) || retainedHeader->pPoseParameter(retainedHeader->GetNumPoseParameters())) ++errors;
        if (!retainedHeader->RootBones() || retainedHeader->RootBones()->size()!=bones ||
            !retainedHeader->GetRenderHdr() || retainedHeader->RootBones()->records!=reinterpret_cast<const unsigned char *>(retainedHeader->GetRenderHdr())+retainedHeader->GetRenderHdr()->boneindex) ++errors;
        if (retainedHeader->AutoplaySequences()!=retainedAutoplay || retainedHeader->AutoplayDynamic()!=retainedDynamic ||
            retainedHeader->AutoplayLocks().size()!=retainedLockCount) ++errors;
        if (retainedHeader->HasIK()!=retainedIKValid || retainedHeader->IKChains().size()!=retainedIKCount ||
            (retainedIKCount && retainedHeader->IKChains()[0].name!=retainedIKName)) ++errors;
        if (retainedAttachment>=0)
        {
            const StudioVirtual::Attachment *attachment=NULL; int bone=-1;
            if (!retainedHeader->pAttachment(retainedAttachment,attachment,bone) || attachment->name!=retainedAttachmentName) ++errors;
        }
        retainedHeader.reset();
        if (!virtualLifetime.expired()) ++errors;
    }
    if (!errors) Msg("mdl44_native_queries_test: %s OK (%u sequences, %u included, %u bones, %u attachments)\n",name,
        static_cast<unsigned>(sequences),static_cast<unsigned>(included),static_cast<unsigned>(bones),static_cast<unsigned>(attachments));
    else Warning("mdl44_native_queries_test: %s failed (%u mismatches)\n",name,static_cast<unsigned>(errors));
}

CON_COMMAND( mdl44_autoplay_cache_test, "Compare cached autoplay deltas with full accumulation." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_autoplay_cache_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1); std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_autoplay_cache_test: cannot read %s\n",name); return; }
    model_t identity={}; identity.type=mod_studio; modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *cached=FindCached44(&identity); if (!cached) { Warning("mdl44_autoplay_cache_test: invalid model\n"); return; }
    const int old=r_mdl44_autoplay.GetInt(); r_mdl44_autoplay.SetValue(0);
    unsigned int tested=0,errors=0;
    // Vary one axis at a time as well, so cache hits on unrelated changes
    // are compared with the uncached result.
    for (int k=0;k<27;++k)
    {
        float params[24];
        for(int i=0;i<24;++i) params[i]=k<3 ? 0.1f+0.4f*k : (i==k-3 ? 0.9f : 0.1f);
        std::vector<Mdl44Animation::LocalPose> base;
        if (!Mdl44SampleBonePose(cached,1.3f,0,0.43f,params,24,NULL,0,NULL,0,base)) { ++errors; break; }
        for (size_t i=0;i<cached->StudioHeader().AutoplaySequences().size();++i)
        {
            const int seq=cached->StudioHeader().AutoplaySequences()[i]; const Mdl44Sequence::Sequence *desc=cached->studioVirtual->model.GetSequence(seq);
            if (!desc || !(desc->flags & 4) || (desc->flags & (0x0200|0x4000)) || !desc->layers.empty() || !desc->ikLocks.empty()) continue;
            std::vector<Mdl44Animation::LocalPose> expected=base,actual=base;
            if (!Mdl44ApplySequence(cached,seq,0.0f,1.0f,params,24,expected) ||
                !Mdl44ApplyCachedAutoplay(cached,seq,0.0f,params,24,actual) || actual.size()!=expected.size()) { ++errors; continue; }
            for (size_t b=0;b<actual.size();++b)
            {
                float dot=0; for(int j=0;j<4;++j) dot+=actual[b].rotation[j]*expected[b].rotation[j];
                if (std::fabs(std::fabs(dot)-1.0f)>0.0001f) { ++errors; break; }
                bool bad=false; for(int j=0;j<3;++j) if(std::fabs(actual[b].position[j]-expected[b].position[j])>0.0001f) bad=true;
                if (bad) { ++errors; break; }
            }
            ++tested;
        }
        // Check the combined stack against sequential full accumulation too.
        std::vector<Mdl44Animation::LocalPose> expected=base,actual=base; bool valid=true;
        for (size_t i=0;i<cached->StudioHeader().AutoplaySequences().size();++i)
            if (!Mdl44ApplySequence(cached,cached->StudioHeader().AutoplaySequences()[i],0.0f,1.0f,params,24,expected)) { valid=false; break; }
        if (valid && Mdl44ApplyCachedAutoplayStack(cached,params,24,actual))
        {
            for (size_t bone=0;bone<actual.size();++bone)
            {
                float dot=0; for(int j=0;j<4;++j) dot+=actual[bone].rotation[j]*expected[bone].rotation[j];
                if (std::fabs(std::fabs(dot)-1.0f)>0.0001f) { ++errors; break; }
                bool bad=false; for(int j=0;j<3;++j) if(std::fabs(actual[bone].position[j]-expected[bone].position[j])>0.0001f) bad=true;
                if (bad) { ++errors; break; }
            }
            ++tested;
        }
    }
    r_mdl44_autoplay.SetValue(old); modelloader->DetachStudioMetadata(&identity);
    if (tested && !errors) Msg("mdl44_autoplay_cache_test: %s OK (%u comparisons)\n",name,tested);
    else Warning("mdl44_autoplay_cache_test: %s failed (%u comparisons, %u errors)\n",name,tested,errors);
}

CON_COMMAND( mdl44_autoplay_locks_test, "Check global autoplay foot locks on a loaded model." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_autoplay_locks_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1); std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_autoplay_locks_test: cannot read %s\n",name); return; }
    model_t identity={}; identity.type=mod_studio; modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *cached=FindCached44(&identity);
    if (!cached || !cached->StudioHeader().HasIK() || !cached->StudioHeader().RootBones())
    { Warning("mdl44_autoplay_locks_test: invalid model\n"); modelloader->DetachStudioMetadata(&identity); return; }
    const int old=r_mdl44_autoplay.GetInt(); r_mdl44_autoplay.SetValue(0);
    float params[24]; for(int i=0;i<24;++i) params[i]=0.7f;
    std::vector<Mdl44Animation::LocalPose> pose;
    std::vector<Mdl44Pose::SequenceLockTarget> locks; const StudioFormat::BoneTable &skeleton=*cached->StudioHeader().RootBones();
    bool ok=Mdl44SampleBonePose(cached,1.0f,0,0.3f,params,24,NULL,0,NULL,0,pose) &&
        Mdl44Pose::CaptureAutoplayLocks(skeleton,cached->StudioHeader().IKChains(),cached->StudioHeader().AutoplayLocks(),pose,locks) && !locks.empty();
    if (ok) for (size_t i=0;i<cached->StudioHeader().AutoplaySequences().size();++i)
        if (!Mdl44ApplySequence(cached,cached->StudioHeader().AutoplaySequences()[i],0.0f,1.0f,params,24,pose)) { ok=false; break; }
    std::vector<Mdl44Binding::Matrix> skin,before,after;
    ok=ok && Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&before);
    Mdl44Pose::Source source={}; source.masterSkeleton=&skeleton;
    ok=ok && Mdl44Pose::SolveSequenceLocks(source,locks,pose) && Mdl44Binding::BuildSkinMatrices(skeleton,pose,skin,&after);
    float beforeError=0,afterError=0;
    if (ok) for (size_t i=0;i<locks.size();++i)
    {
        const int bone=locks[i].bones[2];
        for(int j=0;j<3;++j) { beforeError+=std::fabs(before[bone].m[j][3]-locks[i].target.m[j][3]); afterError+=std::fabs(after[bone].m[j][3]-locks[i].target.m[j][3]); }
    }
    // Compare the public pose pipeline (including cached autoplay) with the
    // independently accumulated and solved result above.
    r_mdl44_autoplay.SetValue(1); cached->poseCache.clear();
    std::vector<Mdl44Animation::LocalPose> integrated;
    bool matches=ok && Mdl44SampleBonePose(cached,1.0f,0,0.3f,params,24,NULL,0,NULL,0,integrated) && integrated.size()==pose.size();
    if (matches) for (size_t i=0;i<pose.size();++i)
    {
        float dot=0; for(int j=0;j<4;++j) dot+=integrated[i].rotation[j]*pose[i].rotation[j];
        if (std::fabs(std::fabs(dot)-1.0f)>0.0005f) { matches=false; break; }
        for(int j=0;j<3;++j) if(std::fabs(integrated[i].position[j]-pose[i].position[j])>0.0005f) matches=false;
        if (!matches) break;
    }
    const unsigned int count=static_cast<unsigned int>(locks.size());
    ok=ok && matches && beforeError>0.001f && afterError<=beforeError+0.02f;
    r_mdl44_autoplay.SetValue(old); modelloader->DetachStudioMetadata(&identity);
    if (ok) Msg("mdl44_autoplay_locks_test: %s OK (%u locks, foot error %.4f -> %.4f)\n",name,count,beforeError,afterError);
    else Warning("mdl44_autoplay_locks_test: %s failed (%u locks, foot error %.4f -> %.4f)\n",name,count,beforeError,afterError);
}

CON_COMMAND( mdl44_pose_cache_test, "Verify pose cache keys against full recalculation." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_pose_cache_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1); std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_pose_cache_test: cannot read %s\n",name); return; }
    model_t identity={}; identity.type=mod_studio; modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *cached=FindCached44(&identity); if (!cached) { Warning("mdl44_pose_cache_test: invalid model\n"); return; }
    const int old=r_mdl44_autoplay.GetInt(); bool ok=true; unsigned int checked=0;
    for (int mode=0;mode<2;++mode) for (int k=0;k<9;++k)
    {
        r_mdl44_autoplay.SetValue(mode); float params[24]={},controllers[4]={};
        Studio44Layer layer={0,0.2f,0.3f}; float time=1.0f,cycle=0.2f; int sequence=0;
        std::vector<Mdl44Animation::LocalPose> baseline,warm,cold,hit; bool baseWarm=false,baseCold=false,baseHit=false;
        cached->poseCache.clear();
        if (!Mdl44SampleBonePose(cached,time,sequence,cycle,params,24,&layer,1,controllers,4,baseline)) { ok=false; break; }
        switch (k)
        {
        case 0: cycle=0.6f; break;
        case 1: sequence=1; break;
        case 2: params[3]=0.7f; break;
        case 3: controllers[0]=0.6f; break;
        case 4: layer.sequence=1; break;
        case 5: layer.cycle=0.8f; break;
        case 6: layer.weight=0.7f; break;
        case 7: time=3.0f; break;
        case 8: r_mdl44_autoplay.SetValue(1-mode); break;
        }
        if (!Mdl44SampleBonePose(cached,time,sequence,cycle,params,24,&layer,1,controllers,4,warm,&baseWarm)) { ok=false; break; }
        cached->poseCache.clear();
        if (!Mdl44SampleBonePose(cached,time,sequence,cycle,params,24,&layer,1,controllers,4,cold,&baseCold) ||
            !Mdl44SampleBonePose(cached,time,sequence,cycle,params,24,&layer,1,controllers,4,hit,&baseHit) ||
            warm.size()!=cold.size() || hit.size()!=cold.size() || baseWarm!=baseCold || baseHit!=baseCold ||
            (!cold.empty() && (std::memcmp(warm.data(),cold.data(),cold.size()*sizeof(cold[0])) ||
                               std::memcmp(hit.data(),cold.data(),cold.size()*sizeof(cold[0]))))) ok=false;
        ++checked;
    }
    r_mdl44_autoplay.SetValue(old); modelloader->DetachStudioMetadata(&identity);
    if (ok) Msg("mdl44_pose_cache_test: %s OK (%u states)\n",name,checked);
    else Warning("mdl44_pose_cache_test: %s failed\n",name);
}

CON_COMMAND( mdl44_pose_benchmark, "Benchmark cached model pose evaluation with and without autoplay." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_pose_benchmark models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1); std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_pose_benchmark: cannot read %s\n",name); return; }
    model_t identity={}; identity.type=mod_studio; modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *cached=FindCached44(&identity);
    if (!cached) { Warning("mdl44_pose_benchmark: invalid model %s\n",name); return; }
    const int old=r_mdl44_autoplay.GetInt(); const int runs=300; double timings[4]={};
    std::vector<Mdl44Animation::LocalPose> pose; float params[24]; for(int i=0;i<24;++i) params[i]=0.5f;
    bool ok=true;
    for (int mode=0;mode<4;++mode)
    {
        r_mdl44_autoplay.SetValue(mode%2);
        for(int i=0;i<10;++i) ok=ok && Mdl44SampleBonePose(cached,1.0f,0,0.3f,params,24,NULL,0,NULL,0,pose);
        const double start=Plat_FloatTime();
        for(int i=0;i<runs;++i) ok=ok && Mdl44SampleBonePose(cached,mode>=2 ? 1.0f : 1.0f+i*0.016f,0,mode>=2 ? 0.3f : (i%100)*0.01f,params,24,NULL,0,NULL,0,pose);
        timings[mode]=(Plat_FloatTime()-start)*1000.0/runs;
    }
    const unsigned int count=static_cast<unsigned int>(cached->StudioHeader().AutoplaySequences().size());
    r_mdl44_autoplay.SetValue(old); modelloader->DetachStudioMetadata(&identity);
    if (ok) Msg("mdl44_pose_benchmark: %s %u autoplay, changing pose off %.3f/on %.3f ms, repeated off %.3f/on %.3f ms (%d runs)\n",name,count,timings[0],timings[1],timings[2],timings[3],runs);
    else Warning("mdl44_pose_benchmark: %s could not evaluate pose\n",name);
}

CON_COMMAND( studio_header_interface_test, "Check studio header queries and interface compatibility." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_header_interface_test models/path/model.mdl\n"); return; }
    const model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    StudioFormat::Header shared={},compat={},unchanged={}; unchanged.checksum=0x1234;
    const bool header=model && modelinfo->GetStudioHeader(model,shared) &&
        s_Mdl44ModelInfo.GetStudioHeader(model,compat) &&
        shared.checksum==compat.checksum && shared.flags==compat.flags && shared.numbones==compat.numbones;
    const bool invalid=!modelinfo->GetStudioHeader(NULL,unchanged) && unchanged.checksum==0x1234;
    const bool server=CreateInterface(VMODELINFO_SERVER_INTERFACE_VERSION,NULL)==modelinfo &&
        CreateInterface(VMODELINFO_SERVER_V002_VERSION,NULL)==modelinfo &&
        CreateInterface(VMODELINFO_SERVER_LEGACY_VERSION,NULL)==modelinfo;
#ifndef SWDS
    StudioFormat::Header clientHeader={};
    const bool client=CreateInterface(VMODELINFO_CLIENT_INTERFACE_VERSION,NULL)==modelinfoclient &&
        CreateInterface(VMODELINFO_CLIENT_V002_VERSION,NULL)==modelinfoclient &&
        CreateInterface(VMODELINFO_CLIENT_LEGACY_VERSION,NULL)==modelinfoclient &&
        model && modelinfoclient->GetStudioHeader(model,clientHeader) && clientHeader.checksum==shared.checksum;
#else
    const bool client=true;
#endif
    if (header && invalid && server && client) Msg("studio_header_interface_test: %s OK (client, server, legacy, invalid)\n",Cmd_Argv(1));
    else Warning("studio_header_interface_test: %s failed (header=%d invalid=%d server=%d client=%d)\n",Cmd_Argv(1),header,invalid,server,client);
}

CON_COMMAND( studio_model_query_interface_test, "Compare common and compatible studio model queries." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_model_query_interface_test models/path/model.mdl\n"); return; }
    const model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    StudioFormat::Header hdr={};
    bool ok=model && modelinfo->GetStudioHeader(model,hdr);
    const int sequences=ok ? modelinfo->SequenceCount(model) : 0;
    ok=ok && sequences==s_Mdl44ModelInfo.SequenceCount(model) && sequences>0;
    for (int i=0;ok && i<sequences;++i)
    {
        const char *name=modelinfo->SequenceName(model,i), *old=s_Mdl44ModelInfo.SequenceName(model,i);
        int flags=0,oldFlags=0; float duration=0,oldDuration=0;
        ok=name && old && !std::strcmp(name,old) &&
            modelinfo->FindSequence(model,name)==s_Mdl44ModelInfo.FindSequence(model,name) &&
            modelinfo->SequenceInfo(model,i,flags,duration)==s_Mdl44ModelInfo.SequenceInfo(model,i,oldFlags,oldDuration) &&
            flags==oldFlags && duration==oldDuration;
    }
    for (int i=0;ok && i<hdr.numbones;++i)
    {
        const char *name=NULL,*old=NULL; int parent=0,oldParent=0;
        ok=modelinfo->BoneName(model,i,name) && s_Mdl44ModelInfo.BoneName(model,i,old) && name && old &&
            !std::strcmp(name,old) && modelinfo->FindBone(model,name)==s_Mdl44ModelInfo.FindBone(model,name) &&
            modelinfo->BoneParent(model,i,parent) && s_Mdl44ModelInfo.BoneParent(model,i,oldParent) && parent==oldParent;
    }
    ok=ok && modelinfo->FindSequence(NULL,"idle")==s_Mdl44ModelInfo.FindSequence(NULL,"idle") &&
        modelinfo->FindBone(NULL,"root")==s_Mdl44ModelInfo.FindBone(NULL,"root") &&
        modelinfo->FindActivity(model,"ACT_IDLE")==s_Mdl44ModelInfo.FindActivity(model,"ACT_IDLE");
    if (ok) Msg("studio_model_query_interface_test: %s OK (%d sequences, %d bones)\n",Cmd_Argv(1),sequences,hdr.numbones);
    else Warning("studio_model_query_interface_test: %s failed\n",Cmd_Argv(1));
}

CON_COMMAND( studio_framebuffer_material_test, "Check framebuffer use in a studio model's resolved materials." )
{
    if (Cmd_Argc()!=3) { Msg("Usage: studio_framebuffer_material_test models/path/model.mdl <expected 0|1>\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData raw; StudioModelHeaderInfo info; StudioFormat::Header header;
    if (!model || !modelloader->GetStudioModelData(model,raw) ||
        !modelloader->GetStudioHeaderInfo(model,info) || !s_Mdl44ModelInfo.GetStudioHeader(model,header))
    { Warning("studio_framebuffer_material_test: cannot load %s\n",name); return; }
    const int count=Mod_GetMaterialCount(model); std::vector<IMaterial *> materials(count,NULL);
    if (count>0) Mod_GetModelMaterials(model,count,&materials[0]);
    bool resolved=false;
    for (int i=0;i<count;++i) if (materials[i] && materials[i]->NeedsFrameBufferTexture()) resolved=true;
    const bool expected=atoi(Cmd_Argv(2))!=0;
    const bool derived=(model->flags & MODELFLAG_STUDIO_USES_FB_TEXTURE)!=0;
    const bool shared=(info.flags & STUDIOHDR_FLAGS_USES_FB_TEXTURE)!=0;
    const bool client=(header.flags & STUDIOHDR_FLAGS_USES_FB_TEXTURE)!=0;
    const bool rawFlag=(raw.header->flags & STUDIOHDR_FLAGS_USES_FB_TEXTURE)!=0;
    if (count>0 && resolved==expected && derived==(resolved || rawFlag) && shared==derived && client==derived)
        Msg("studio_framebuffer_material_test: %s OK (materials=%d framebuffer=%d)\n",name,count,derived);
    else Warning("studio_framebuffer_material_test: %s failed (materials=%d resolved=%d raw=%d derived=%d shared=%d client=%d expected=%d)\n",
        name,count,resolved,rawFlag,derived,shared,client,expected);
}

CON_COMMAND( mdl44_metadata_cache_test, "Test loader-owned metadata invalidation and reload." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_metadata_cache_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_metadata_cache_test: cannot read %s\n",name); return; }
    model_t identity = {};
    // An unresolved identity must not load a separate model by name.
    const bool rejectsUnresolved=!modelloader->GetStudioGeometry(&identity,false);
    const std::shared_ptr<const Mdl44::StudioModel> standaloneModel=modelloader->LoadStandaloneStudioGeometry(name,false);
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    std::shared_ptr<const StudioModelBuffer> pinned=modelloader->StudioMetadata().GetBuffer(&identity);
    const std::shared_ptr<const Mdl44::StudioModel> geometry=modelloader->GetStudioGeometry(&identity,false);
    const bool created=pinned && geometry && modelloader->GetCachedStudioGeometry(&identity,pinned)==geometry;
    // Even when a caller asks for a legacy mesh, a native model must not
    // build the ERROR compatibility mesh or allocate its legacy header.
    identity.type=mod_studio;
    StudioModelHeaderInfo headerInfo;
    const bool nativeHeader=modelloader->GetStudioHeaderInfo(&identity,headerInfo) &&
        pinned && pinned->Header() && headerInfo.version==pinned->Header()->version && headerInfo.checksum==pinned->Header()->checksum &&
        headerInfo.flags==pinned->Header()->flags && headerInfo.bodyPartCount==pinned->Header()->numbodyparts && !identity.cache.data;
    const bool rejectsLegacy=!Mod_EnsureLegacyStudioMeshes(&identity) &&
        !identity.studio.studiomeshLoaded && !identity.cache.data;
    identity.type=mod_brush;
    const unsigned char invalid[]={0,0,0,0};
    modelloader->AttachStudioMetadata(&identity,name,invalid,sizeof(invalid));
    const bool invalidated=!modelloader->StudioMetadata().Find(&identity) &&
        !modelloader->GetCachedStudioGeometry(&identity,pinned) &&
        !modelloader->GetStudioGeometry(&identity,false);
    const bool retained=pinned && pinned->Header() && pinned->Header()->version==44;
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    const bool reloaded=modelloader->StudioMetadata().Find(&identity) &&
        modelloader->GetStudioGeometry(&identity,false);
    modelloader->DetachStudioMetadata(&identity);
    const bool detached=!modelloader->StudioMetadata().Find(&identity) &&
        !modelloader->GetCachedStudioGeometry(&identity,pinned);
    // Standalone geometry keeps its own header after the cache is detached.
    const StudioFormat::Header *standaloneHeader=standaloneModel ? standaloneModel->Header() : NULL;
    const bool standalone=standaloneHeader && pinned && pinned->Header() &&
        standaloneHeader->version==pinned->Header()->version &&
        standaloneHeader->checksum==pinned->Header()->checksum &&
        standaloneHeader->numbones==pinned->Header()->numbones;
    if (rejectsUnresolved && standalone && created && nativeHeader && rejectsLegacy && invalidated && retained && reloaded && detached)
        Msg("mdl44_metadata_cache_test: %s OK (identity, standalone, native-only, invalidated, pinned, reloaded, detached)\n",name);
    else Warning("mdl44_metadata_cache_test: %s failed (identity %d, standalone %d, create %d, header %d, legacy %d, invalidate %d, pin %d, reload %d, detach %d)\n",
        name,rejectsUnresolved,standalone,created,nativeHeader,rejectsLegacy,invalidated,retained,reloaded,detached);
}

CON_COMMAND( mdl44_transition_layers_test, "Validate combined transition and overlay layer limits." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_transition_layers_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    Studio44Layer layers[STUDIO_MODEL_MAX_LAYERS]={};
    float baseline[MAXSTUDIOBONES*12], combined[MAXSTUDIOBONES*12]; unsigned int nbase=0,ncombined=0;
    const bool pose=cached && s_Mdl44ModelInfo.BoneTransforms(model,1.0f,0,0.25f,NULL,0,NULL,0,NULL,0,baseline,MAXSTUDIOBONES,nbase) &&
        s_Mdl44ModelInfo.BoneTransforms(model,1.0f,0,0.25f,NULL,0,layers,STUDIO_MODEL_MAX_LAYERS,NULL,0,combined,MAXSTUDIOBONES,ncombined) &&
        nbase==ncombined && !std::memcmp(baseline,combined,nbase*12*sizeof(float));
    int ikBase=-1,ikLayers=-1;
    if (cached && cached->StudioHeader().HasIK())
    {
        ikBase=s_Mdl44ModelInfo.LayeredGroundIKTargets(model,0,0.25f,NULL,0,NULL,0,NULL,0);
        ikLayers=s_Mdl44ModelInfo.LayeredGroundIKTargets(model,0,0.25f,NULL,0,layers,STUDIO_MODEL_MAX_LAYERS,NULL,0);
    }
    const bool ik=!cached || !cached->StudioHeader().HasIK() || (ikBase>=0 && ikBase==ikLayers);
    // Exercise non-zero transition and overlay entries at opposite ends of
    // the combined buffer, rather than only testing the empty-layer case.
    layers[0].cycle=0.1f; layers[0].weight=0.3f;
    layers[STUDIO_MODEL_MAX_LAYERS-1].cycle=0.8f; layers[STUDIO_MODEL_MAX_LAYERS-1].weight=0.4f;
    unsigned int blendedCount=0;
    const bool blended=cached && s_Mdl44ModelInfo.BoneTransforms(model,1.0f,0,0.25f,NULL,0,layers,STUDIO_MODEL_MAX_LAYERS,NULL,0,combined,MAXSTUDIOBONES,blendedCount) &&
        blendedCount==nbase;
    const int blendedIK=cached && cached->StudioHeader().HasIK() ? s_Mdl44ModelInfo.LayeredGroundIKTargets(model,0,0.25f,NULL,0,layers,STUDIO_MODEL_MAX_LAYERS,NULL,0) : 0;
    // Retail citizen idle_subtle contains ground contacts. Put it at the
    // last overlay slot to verify targets are collected beyond layer eight.
    int contactIK=-1, directIK=-1; const int contactSeq=s_Mdl44ModelInfo.FindSequence(model,"idle_subtle");
    if (cached && cached->StudioHeader().HasIK() && contactSeq>=0)
    {
        directIK=s_Mdl44ModelInfo.LayeredGroundIKTargets(model,contactSeq,0.5f,NULL,0,NULL,0,NULL,0);
        layers[STUDIO_MODEL_MAX_LAYERS-1].sequence=contactSeq;
        layers[STUDIO_MODEL_MAX_LAYERS-1].cycle=0.5f;
        contactIK=s_Mdl44ModelInfo.LayeredGroundIKTargets(model,0,0.25f,NULL,0,layers,STUDIO_MODEL_MAX_LAYERS,NULL,0);
    }
    const bool contact=contactSeq<0 || (directIK>=0 && contactIK>=0 && (directIK==0 || contactIK>0));
    if (pose && ik && blended && blendedIK>=0 && contact)
        Msg("mdl44_transition_layers_test: %s OK (16 layers, %u bones, IK %d, contact %d)\n",name,nbase,blendedIK,contactIK);
    else Warning("mdl44_transition_layers_test: %s failed (pose %d, blend %d, IK %d/%d/%d, contact %d)\n",name,pose,blended,ikBase,ikLayers,blendedIK,contactIK);
}

CON_COMMAND( mdl44_transition_time_test, "Check native sequence fade and transition queries." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_transition_time_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    const Mdl44Sequence::Sequence *seq=s_Mdl44ModelInfo.GetSequence(model,0);
    const IMdl44ModelInfo *info=&s_Mdl44ModelInfo;
    float fadeIn=-1, fadeOut=-1, transition=-1, invalid=123, sourceIn=-1,sourceOut=-1;
    Mdl44CachedModel *cached=FindOrLoadCached44(model);
    const bool ok=seq && cached && cached->StudioHeader().SequenceFade(0,sourceIn,sourceOut) && info->SequenceFadeInTime(model,0,fadeIn) &&
        info->SequenceFadeOutTime(model,0,fadeOut) &&
        info->SequenceTransitionTime(model,0,0,transition) &&
        !info->SequenceTransitionTime(model,-1,0,invalid) && invalid==123 &&
        fadeIn==sourceIn && fadeOut==sourceOut &&
        transition==((seq->flags & 0x0002) ? 0.0f : min(fadeIn,fadeOut));
    if (ok) Msg("mdl44_transition_time_test: %s OK (in %.3f, out %.3f, transition %.3f)\n",name,fadeIn,fadeOut,transition);
    else Warning("mdl44_transition_time_test: %s failed\n",name);
}

// Check the public legacy accessors both before and after native cache eviction.
// This diagnostic invalidates model caches; use it before loading a map.
CON_COMMAND( studio_native_header_test, "Verify native models never expose a legacy placeholder header." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_native_header_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData initial;
    if (!model || !modelloader->GetStudioModelData(model,initial) || !model->studio.nativeStudio44 ||
        !Mdl44Sequence::EqualName(model->name,name))
    { Warning("studio_native_header_test: no native model %s\n",name); return; }
    const StudioModelData pinned=initial;
    const int checksum=initial.header->checksum;
    const Vector mins=model->mins, maxs=model->maxs;
    studiohdr_t oldHeader={}; CUtlMemory<unsigned char> oldVtx;
    const bool nativeOnly=!modelloader->GetExtraData(model) && !modelinfo->GetModelExtraData(model) &&
        !modelinfo->GetStudiomodel(model) && !model->cache.data &&
        !Mod_LoadStudioModelVtxFileIntoTempBuffer(model,&oldHeader,oldVtx);
    modelloader->DetachStudioMetadata(model);
    const bool evicted=!modelloader->GetStudioModelData(model,initial) && model->studio.nativeStudio44;
    const bool noBridge=!modelloader->GetExtraData(model) && !modelinfo->GetModelExtraData(model) &&
        !modelinfo->GetStudiomodel(model) && !model->cache.data && !modelloader->GetStudioModelData(model,initial) &&
        !Mod_LoadStudioModelVtxFileIntoTempBuffer(model,&oldHeader,oldVtx);
    StudioModelData restored;
    const bool byName=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT)==model &&
        modelloader->GetStudioModelData(model,restored) && restored.header && restored.header->checksum==checksum;
    modelloader->DetachStudioMetadata(model);
    const bool reloaded=modelloader->GetOrLoadStudioModelData(model,restored) && restored.header &&
        restored.header->checksum==checksum && restored.header->version==44;
    const bool retained=pinned.header && pinned.header->checksum==checksum && !model->cache.data &&
        Mdl44Sequence::EqualName(model->name,name) && model->mins==mins && model->maxs==maxs;
    const bool geometry=static_cast<bool>(modelloader->GetStudioGeometry(model,false));

    // An entry retained from an older engine must not leak through the old API.
    model_t stale={}; stale.type=mod_studio; stale.studio.nativeStudio44=true;
    const bool allocated=Cache_Alloc(&stale.cache,16,"native-header-test")!=NULL;
    const bool nativeStaleBlocked=allocated && !modelloader->GetExtraData(&stale) &&
        !modelinfo->GetModelExtraData(&stale) && !modelinfo->GetStudiomodel(&stale);
    stale.studio.nativeStudio44=false;
    stale.studio.studiomeshLoaded=true;
    const bool oldStaleBlocked=allocated && !modelloader->GetExtraData(&stale) &&
        !modelinfo->GetModelExtraData(&stale) && !modelinfo->GetStudiomodel(&stale) &&
        !Mod_EnsureLegacyStudioMeshes(&stale);
    if (allocated) Cache_Free(&stale.cache);
    model_t sprite={}; sprite.type=mod_sprite;
    sprite.sprite.sprite=reinterpret_cast<CEngineSprite *>(&stale);
    const bool unloadedSprite=!modelloader->GetExtraData(&sprite);
    sprite.needload=IModelLoader::FMODELLOADER_LOADED;
    const bool loadedSprite=modelloader->GetExtraData(&sprite)==sprite.sprite.sprite &&
        modelinfo->GetModelExtraData(&sprite)==sprite.sprite.sprite;
    const bool staleBlocked=nativeStaleBlocked && oldStaleBlocked;
    if (nativeOnly && evicted && noBridge && byName && reloaded && retained && geometry && staleBlocked && unloadedSprite && loadedSprite)
        Msg("studio_native_header_test: %s OK (no placeholder, evicted, pinned, reloaded, geometry, stale cache blocked, sprites)\n",name);
    else Warning("studio_native_header_test: %s failed (native %d, evicted %d, no bridge %d, by name %d, reload %d, pin %d, geometry %d, stale %d, sprites %d)\n",
        name,nativeOnly,evicted,noBridge,byName,reloaded,retained,geometry,staleBlocked,unloadedSprite && loadedSprite);
}

// Missing models must resolve to the retail ERROR model, not an old header.
CON_COMMAND( studio_missing_model_test, "Verify missing models use native ERROR data." )
{
    const char *missing="models/codex_missing_studio_header_test.mdl";
    model_t *model=modelloader->GetModelForName(missing,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData data;
    const bool native=model && modelloader->GetStudioModelData(model,data) && data.header &&
        data.header->version==44 && Mdl44Sequence::EqualName(model->name,"models/error.mdl");
    const bool noLegacy=native && !modelloader->GetExtraData(model) &&
        !modelinfo->GetModelExtraData(model) && !modelinfo->GetStudiomodel(model) && !model->cache.data;
    const bool geometry=native && static_cast<bool>(modelloader->GetStudioGeometry(model,false));
    if (native && noLegacy && geometry)
        Msg("studio_missing_model_test: OK (native ERROR header and geometry, no placeholder)\n");
    else Warning("studio_missing_model_test: failed (native %d, no legacy %d, geometry %d)\n",native,noLegacy,geometry);
}

CON_COMMAND( studio_legacy_rejection_test, "Verify MDL 37 loads directly and unsupported older models use ERROR." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_legacy_rejection_test models/path/legacy.mdl\n"); return; }
    std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(Cmd_Argv(1),bytes) || bytes.size()<8 || std::memcmp(bytes.data(),"IDST",4) ||
        StudioFormat::ReadI32(bytes.data(),4)<32 || StudioFormat::ReadI32(bytes.data(),4)>37)
    { Warning("studio_legacy_rejection_test: expected an existing MDL version 32-37\n"); return; }
    model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    if (StudioFormat::ReadI32(bytes.data(),4)==STUDIO_VERSION)
    {
        studiohdr_t *hdr=model ? modelinfo->GetStudiomodel(model) : NULL;
        const bool legacy=hdr && bytes.size()>=sizeof(studiohdr_t) && hdr->version==STUDIO_VERSION &&
            hdr->checksum==StudioFormat::ReadI32(bytes.data(),8) && Mdl44Sequence::EqualName(model->name,Cmd_Argv(1));
        if (legacy && Mod_EnsureLegacyStudioMeshes(model) && model->studio.studiomeshLoaded)
            Msg("studio_legacy_rejection_test: %s OK (MDL %d, checksum %d, hardware data)\n",model->name,hdr->version,hdr->checksum);
        else Warning("studio_legacy_rejection_test: %s failed (MDL 37)\n",Cmd_Argv(1));
        return;
    }
    StudioModelData data;
    const bool native=model && modelloader->GetStudioModelData(model,data) && data.header &&
        data.header->version==44 && Mdl44Sequence::EqualName(model->name,"models/error.mdl");
    const bool noLegacy=native && !modelloader->GetExtraData(model) &&
        !modelinfo->GetModelExtraData(model) && !modelinfo->GetStudiomodel(model) && !model->cache.data;
    const bool geometry=native && static_cast<bool>(modelloader->GetStudioGeometry(model,false));
    if (native && noLegacy && geometry) Msg("studio_legacy_rejection_test: OK (release ERROR, no legacy cache)\n");
    else Warning("studio_legacy_rejection_test: failed (native %d, no legacy %d, geometry %d)\n",native,noLegacy,geometry);
}

CON_COMMAND( studio_keyvalues_test, "Compare model KeyValues with the pinned release header." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_keyvalues_test models/path/model.mdl\n"); return; }
    model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData data;
    if (!model || !modelloader->GetStudioModelData(model,data))
    { Warning("studio_keyvalues_test: cannot load %s\n",Cmd_Argv(1)); return; }
    const char *expected=data.header->KeyValueText(data.length);
    const char *actual=modelinfo->GetModelKeyValueText(model);
    if (actual==expected && !modelinfo->GetModelKeyValueText(NULL))
        Msg("studio_keyvalues_test: %s OK (keyvalues %s)\n",Cmd_Argv(1),actual ? "present" : "absent");
    else Warning("studio_keyvalues_test: %s failed\n",Cmd_Argv(1));
}

CON_COMMAND( studio_collision_info_test, "Compare collision properties with release studio data." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: studio_collision_info_test models/path/model.mdl\n"); return; }
    model_t *model=modelloader->GetModelForName(Cmd_Argv(1),IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData data; StudioModelCollisionInfo info, unchanged;
    unchanged.contents=12345; unchanged.surfaceProperty="unchanged";
    const bool rejectsNull=!modelloader->GetStudioCollisionInfo(NULL,unchanged) &&
        unchanged.contents==12345 && unchanged.surfaceProperty=="unchanged";
    const char *surface=NULL;
    const bool loaded=model && modelloader->GetStudioModelData(model,data) &&
        modelloader->GetStudioCollisionInfo(model,info);
    const bool hasSurface=loaded && StudioFormat::SurfaceProperty(data.bytes,data.length,*data.header,surface);
    const bool ok=loaded && rejectsNull && info.contents==data.header->contents &&
        info.surfaceProperty==(hasSurface ? surface : "default");
    if (ok) Msg("studio_collision_info_test: %s OK (contents %d, surface %s)\n",Cmd_Argv(1),info.contents,info.surfaceProperty.c_str());
    else Warning("studio_collision_info_test: %s failed\n",Cmd_Argv(1));
}

// Run before loading a map: this intentionally unloads the model's physics.
CON_COMMAND( mdl44_collision_reload_test, "Verify native PHY reload after studio metadata eviction." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_collision_reload_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData initial;
    vcollide_t *collision=model ? Mod_VCollide(model) : NULL;
    if (!model || !collision || collision->solidCount<=0 ||
        !modelloader->GetStudioModelData(model,initial) || !model->studio.nativeStudio44 ||
        !Mdl44Sequence::EqualName(model->name,name))
    { Warning("mdl44_collision_reload_test: no native collision model %s\n",name); return; }
    const int solidCount=collision->solidCount, checksum=initial.header->checksum;
    Mod_UnloadStudioModel(model);
    modelloader->DetachStudioMetadata(model);
    const bool evicted=!model->studio.vcollisionLoaded && model->studio.nativeStudio44 &&
        !modelloader->GetStudioModelData(model,initial);
    collision=Mod_VCollide(model);
    StudioModelData restored;
    const bool native=modelloader->GetStudioModelData(model,restored) && restored.header &&
        restored.header->checksum==checksum && restored.header->version==44;
    const bool physics=collision && collision->solidCount==solidCount;
    const bool noBridge=!model->cache.data && Mdl44Sequence::EqualName(model->name,name);
    if (evicted && native && physics && noBridge)
        Msg("mdl44_collision_reload_test: %s OK (header restored, %d physics solids, no bridge)\n",name,solidCount);
    else Warning("mdl44_collision_reload_test: %s failed (evicted %d, native %d, physics %d, bridge %d)\n",
        name,evicted,native,physics,noBridge);
}

CON_COMMAND( mdl44_model_restore_test, "Test native studio model restoration after cache eviction." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_model_restore_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    model_t *model=modelloader->GetModelForName(name,IModelLoader::FMODELLOADER_CLIENT);
    StudioModelData initial;
    if (!model || !modelloader->GetStudioModelData(model,initial) ||
        !Mdl44Sequence::EqualName(model->name,name) || model->cache.data)
    { Warning("mdl44_model_restore_test: cannot test fresh native model %s\n",name); return; }
    const std::shared_ptr<const Mdl44::StudioModel> initialGeometry=modelloader->GetStudioGeometry(model,false);
    modelloader->Studio_ReleaseModels();
    modelloader->DetachStudioMetadata(model);
    const bool evicted=!modelloader->StudioMetadata().Find(model);
    modelloader->Studio_RestoreModels();
    StudioModelData restored;
    const bool reloaded=modelloader->GetStudioModelData(model,restored) && restored.header && restored.header->version==44;
    const bool pinned=initial.header && initial.header->version==44;
    const bool noLegacy=!model->cache.data && !model->studio.studiomeshLoaded;
    const bool geometry=static_cast<bool>(modelloader->GetStudioGeometry(model,false));
    if (initialGeometry && evicted && reloaded && pinned && noLegacy && geometry)
        Msg("mdl44_model_restore_test: %s OK (evicted, reloaded, pinned, native geometry)\n",name);
    else Warning("mdl44_model_restore_test: %s failed (initial %d, evicted %d, reload %d, pinned %d, legacy %d, geometry %d)\n",
        name,!!initialGeometry,evicted,reloaded,pinned,noLegacy,geometry);
}

CON_COMMAND( mdl44_rigid_cache_test, "Test rigid model cache ownership and reload." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_rigid_cache_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    std::vector<unsigned char> bytes;
    if (!StudioReadModelFile(name,bytes)) { Warning("mdl44_rigid_cache_test: cannot read %s\n",name); return; }
    model_t identity = {};
    Mdl44MapCache *standalone=Mdl44MapCacheCreateStandalone(name);
    float transform[12]={};
    StudioModelRenderInfo noIdentity={}; noIdentity.name=name; noIdentity.modelToWorld=transform;
    const bool standaloneLoaded=standalone && !GetRigidEntity44(NULL) && !Mdl44DrawStudioModel(noIdentity);
    Mdl44MapCacheDestroy(standalone);
    const bool rejectsUnresolved=!GetRigidEntity44(&identity);
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    Mdl44CachedModel *model=FindCached44(&identity);
    Mdl44RigidEntry *first=model ? GetRigidEntity44(&identity) : NULL;
    const bool created=first && first->cache && GetRigidEntity44(&identity)==first &&
        Mdl44MapCacheCreateGpu(first->cache);
    float expectedMins[3],expectedMaxs[3],illumination[3],actualMins[3],actualMaxs[3];
    const std::shared_ptr<const StudioModelBuffer> source=modelloader->StudioMetadata().GetBuffer(&identity);
    const bool bounds=first && first->cache && source && source->Header() &&
        Mdl44MapCacheBounds(first->cache,expectedMins,expectedMaxs,illumination) &&
        StudioFormat::Bounds(*source->Header(),true,actualMins,actualMaxs) &&
        !std::memcmp(expectedMins,actualMins,sizeof(expectedMins)) &&
        !std::memcmp(expectedMaxs,actualMaxs,sizeof(expectedMaxs));
    // A surviving static-prop cache must stop drawing the old GPU generation
    // after its loader entry is detached, then bind the new generation.
    Mdl44MapCache *retained=Mdl44MapCacheCreate(&identity);
    const bool wasDrawable=retained && Mdl44MapCacheCreateGpu(retained) && Mdl44MapCacheCanDraw(retained,0);
    const bool retainedBounds=retained && Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination);
    // Geometry can also be invalidated without replacing the header buffer.
    modelloader->InvalidateStudioGeometry(&identity);
    const bool geometryRebound=source==modelloader->StudioMetadata().GetBuffer(&identity) &&
        !Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination) &&
        !Mdl44MapCacheCanDraw(retained,0) && Mdl44MapCacheRefreshGpu(retained) &&
        Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination) &&
        Mdl44MapCacheCanDraw(retained,0);
    std::weak_ptr<Mdl44RigidEntry> oldEntry=model ? model->rigid : std::shared_ptr<Mdl44RigidEntry>();
    modelloader->DetachStudioMetadata(&identity);
    const bool detached=oldEntry.expired() && !GetRigidEntity44(&identity) &&
        wasDrawable && !Mdl44MapCacheCanDraw(retained,0) && retainedBounds &&
        !Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination);
    modelloader->AttachStudioMetadata(&identity,name,bytes.data(),bytes.size());
    const bool staleBoundsBlocked=!Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination);
    model=FindCached44(&identity);
    Mdl44RigidEntry *reloaded=model ? GetRigidEntity44(&identity) : NULL;
    const bool restored=reloaded && reloaded->cache && Mdl44MapCacheCreateGpu(reloaded->cache) &&
        Mdl44MapCacheRefreshGpu(retained) && Mdl44MapCacheCanDraw(retained,0) &&
        staleBoundsBlocked && Mdl44MapCacheBounds(retained,expectedMins,expectedMaxs,illumination);
    Mdl44MapCacheDestroy(retained);
    modelloader->DetachStudioMetadata(&identity);
    if (standaloneLoaded && rejectsUnresolved && created && bounds && geometryRebound && detached && restored)
        Msg("mdl44_rigid_cache_test: %s OK (standalone, identity, bounds, geometry rebound, detached, reloaded)\n",name);
    else Warning("mdl44_rigid_cache_test: %s failed (standalone %d, identity %d, create %d, bounds %d, geometry %d, detach %d, reload %d)\n",name,standaloneLoaded,rejectsUnresolved,created,bounds,geometryRebound,detached,restored);
}

CON_COMMAND( mdl44_skeleton_check, "Validate an MDL 44 skeleton." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_skeleton_check models/path/model.mdl\n" ); return; }
    std::vector<unsigned char> data;
    StudioFormat::BoneTable skeleton;
    if ( !StudioReadModelFile( Cmd_Argv( 1 ), data ) ||
         !StudioFormat::ReadBoneTable( data.data(), data.size(), skeleton ) )
    { Warning( "mdl44_skeleton_check: could not parse %s\n", Cmd_Argv( 1 ) ); return; }
    size_t roots = 0;
    for ( size_t i = 0; i < skeleton.size(); ++i )
        if ( skeleton[i].Parent() == -1 ) ++roots;
    Msg( "mdl44_skeleton_check: %s: %u bones, %u roots, checksum %08x\n", Cmd_Argv( 1 ),
         static_cast<unsigned>( skeleton.size() ), static_cast<unsigned>( roots ), StudioFormat::ReadU32(data.data(),8) );
}

CON_COMMAND( mdl44_binding_check, "Validate MDL 44 skeleton and VVD vertex influences." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_binding_check models/path/model.mdl\n" ); return; }
    const std::string name = Cmd_Argv(1);
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) )
    { Warning( "mdl44_binding_check: expected a .mdl file\n" ); return; }
    std::vector<unsigned char> mdl, vvd;
    StudioFormat::BoneTable skeleton; Vvd4Native::Vertices vertices;
    std::vector<Mdl44Binding::Vertex> bound;
    if ( !StudioReadModelFile(name, mdl) || !StudioFormat::ReadBoneTable(mdl.data(), mdl.size(), skeleton) ||
         !StudioReadModelFile(name.substr(0, name.size()-4) + ".vvd", vvd) ||
         !Vvd4Native::Load(vvd.data(), vvd.size(), StudioFormat::ReadU32(mdl.data(),8), 0, vertices) ||
         !Mdl44Binding::Bind(skeleton, vertices, bound) )
    { Warning( "mdl44_binding_check: invalid model, vertex data or bone influences: %s\n", name.c_str() ); return; }
    Msg( "mdl44_binding_check: %s: %u vertices linked to %u bones\n", name.c_str(),
         static_cast<unsigned>(bound.size()), static_cast<unsigned>(skeleton.size()) );
}

CON_COMMAND( mdl44_animation_check, "Inspect MDL 44 animation descriptors and blocks." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_animation_check models/path/model.mdl\n" ); return; }
    const std::string name = Cmd_Argv(1);
    if ( name.size() < 5 || _stricmp( name.c_str() + name.size() - 4, ".mdl" ) )
    { Warning( "mdl44_animation_check: expected a .mdl file\n" ); return; }
    std::vector<unsigned char> mdl, ani; Mdl44Animation::Animations animations;
    if ( !StudioReadModelFile(name, mdl) || !Mdl44Animation::Parse(mdl.data(), mdl.size(), animations) )
    { Warning( "mdl44_animation_check: invalid animation descriptors: %s\n", name.c_str() ); return; }
    StudioReadModelFile(name.substr(0, name.size()-4) + ".ani", ani);
    size_t resolved = 0, external = 0, sectioned = 0;
    for ( size_t i = 0; i < animations.clips.size(); ++i )
    {
        const Mdl44Animation::Descriptor &clip = animations.clips[i]; Mdl44Animation::Data data;
        if ( clip.block > 0 ) ++external;
        if ( clip.sectionFrames ) ++sectioned;
        if ( Mdl44Animation::Resolve(mdl.data(), mdl.size(), ani.empty() ? NULL : ani.data(), ani.size(), clip, data) ) ++resolved;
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
    std::vector<unsigned char> mdl,vvd,ani; StudioFormat::BoneTable skeleton; Vvd4Native::Vertices vertices;
    Mdl44Animation::Animations anims; std::vector<Mdl44Binding::Vertex> binding;
    if (!StudioReadModelFile(name,mdl) || !StudioFormat::ReadBoneTable(mdl.data(),mdl.size(),skeleton) ||
        !Mdl44Animation::Parse(mdl.data(),mdl.size(),anims) ||
        !StudioReadModelFile(name.substr(0,name.size()-4)+".vvd",vvd) ||
        !Vvd4Native::Load(vvd.data(),vvd.size(),StudioFormat::ReadU32(mdl.data(),8),0,vertices) ||
        !Mdl44Binding::Bind(skeleton,vertices,binding) || clipIndex<0 || static_cast<size_t>(clipIndex)>=anims.clips.size() || frame<0)
    { Warning("mdl44_pose_check: invalid model, vertex data or clip index: %s\n",name.c_str()); return; }
    StudioReadModelFile(name.substr(0,name.size()-4)+".ani",ani);
    const Mdl44Animation::Descriptor &clip=anims.clips[clipIndex]; Mdl44Animation::Data data;
    std::vector<Mdl44Animation::LocalPose> pose; std::vector<Mdl44Binding::Matrix> matrices;
    if (!Mdl44Animation::Resolve(mdl.data(),mdl.size(),ani.empty()?NULL:ani.data(),ani.size(),clip,data) ||
        !Mdl44Animation::SamplePose(data,clip,skeleton,frame,pose) || !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices))
    { Warning("mdl44_pose_check: cannot sample clip '%s' frame %d (delta, sectioned or invalid data)\n",clip.name,frame); return; }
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
        name.c_str(),clip.name,frame,clip.frames,static_cast<unsigned>(pose.size()),
        static_cast<unsigned>(binding.size()),maxDisplacement);
}

// GPU diagnostic: invoke during an active game frame. It draws once using the
// current camera; this is not entity integration or an animation player.
CON_COMMAND( mdl44_skin_draw_test, "Upload and draw one MDL 44 skinned pose for validation." )
{
    if ( Cmd_Argc() < 4 || Cmd_Argc() > 6 ) { Msg( "Usage: mdl44_skin_draw_test models/path/model.mdl <clip index> <frame> [jaw_drop [delay_frames]]\n" ); return; }
    const std::string name=Cmd_Argv(1); const int clipIndex=atoi(Cmd_Argv(2)), frame=atoi(Cmd_Argv(3));
    if (name.size()<5 || _stricmp(name.c_str()+name.size()-4,".mdl") || clipIndex<0 || frame<0)
    { Warning("mdl44_skin_draw_test: invalid arguments\n"); return; }
    std::vector<unsigned char> mdl,ani; StudioFormat::BoneTable skeleton; Mdl44Animation::Animations anims;
    const std::shared_ptr<const Mdl44::StudioModel> model=modelloader->LoadStandaloneStudioGeometry(name,false);
    if (!StudioReadModelFile(name,mdl) || !StudioFormat::ReadBoneTable(mdl.data(),mdl.size(),skeleton) ||
        !Mdl44Animation::Parse(mdl.data(),mdl.size(),anims) || static_cast<size_t>(clipIndex)>=anims.clips.size() || !model)
    { Warning("mdl44_skin_draw_test: invalid model or clip index: %s\n",name.c_str()); return; }
    StudioReadModelFile(name.substr(0,name.size()-4)+".ani",ani);
    const Mdl44Animation::Descriptor &clip=anims.clips[clipIndex]; Mdl44Animation::Data data;
    std::vector<Mdl44Animation::LocalPose> pose; std::vector<Mdl44Binding::Matrix> matrices;
    if (!Mdl44Animation::Resolve(mdl.data(),mdl.size(),ani.empty()?NULL:ani.data(),ani.size(),clip,data) ||
        !Mdl44Animation::SamplePose(data,clip,skeleton,frame,pose) || !Mdl44Binding::BuildSkinMatrices(skeleton,pose,matrices))
    { Warning("mdl44_skin_draw_test: cannot sample clip '%s' frame %d\n",clip.name,frame); return; }
    IStudioRender *renderer = g_pStudioRender;
    if (!renderer || !materialSystemInterface) { Warning("mdl44_skin_draw_test: StudioRender 44 unavailable\n"); return; }
    Mdl44Flex::Data face; std::vector<float> weights, delayed;
    const bool testFlex=Cmd_Argc()>=5;
    if (testFlex)
    {
        if (!Mdl44Flex::Parse(mdl.data(),mdl.size(),face)) { Warning("mdl44_skin_draw_test: invalid flex data\n"); return; }
        std::vector<float> controls(face.controllers.size(),0.0f);
        int jaw=-1; for(size_t i=0;i<face.controllers.size();++i) if(face.controllers[i].name=="jaw_drop") { jaw=static_cast<int>(i); break; }
        if (jaw<0) { Warning("mdl44_skin_draw_test: no jaw_drop controller\n"); return; }
        controls[jaw]=clamp(static_cast<float>(atof(Cmd_Argv(4))),0.0f,1.0f);
        if (!Mdl44Flex::Evaluate(face,controls.data(),controls.size(),weights)) { Warning("mdl44_skin_draw_test: flex rules failed\n"); return; }
        if (Cmd_Argc()==6)
        {
            const int frames=atoi(Cmd_Argv(5));
            if (frames<1 || frames>1000) { Warning("mdl44_skin_draw_test: invalid delay frame count\n"); return; }
            delayed.assign(weights.size(),0.0f);
            StudioFlexDelayState state={}; state.weights=delayed.data(); state.count=static_cast<unsigned int>(delayed.size());
            state.lastFrame=-1; state.frameTime=0.033f; state.enabled=true;
            for(int i=0;i<frames;++i) { state.frame=i; if(!StudioFlexDelay::Update(state,weights.data(),state.count)) return; }
        }
    }
    StudioModelGpuData gpu(renderer); size_t skipped=0;
    if (!UploadStaticModel44(*model,gpu,skipped,true,testFlex ? &face : NULL)) { Warning("mdl44_skin_draw_test: upload failed\n"); return; }
    const float transform[12]={1,0,0,0, 0,1,0,0, 0,0,1,0};
    if (!gpu.DrawSkinned(transform,0,&matrices[0].m[0][0],static_cast<unsigned>(matrices.size()),testFlex ? &face : NULL,testFlex ? &weights : NULL,delayed.empty() ? NULL : delayed.data()))
    { Warning("mdl44_skin_draw_test: GPU draw failed\n"); return; }
    Msg("mdl44_skin_draw_test: %s clip '%s' frame %d%s: draw completed, %u hardware groups and %u software groups uploaded; %u skipped\n",
        name.c_str(),clip.name,frame,!delayed.empty() ? " with delayed jaw flex" : testFlex ? " with jaw flex" : "",static_cast<unsigned>(gpu.Count()-gpu.SoftwareCount()),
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
    const std::shared_ptr<const Mdl44::StudioModel> model=modelloader->LoadStandaloneStudioGeometry(name,true);
    if ( !model )
    {
        Warning( "mdl44_check: unsupported or inconsistent static model %s\n", name.c_str() );
        return;
    }
    const StudioFormat::Header *header = model->Header();
    if ( !header ) return;
    size_t meshes = 0;
    for ( int b = 0; b < header->numbodyparts; ++b )
    {
        StudioFormat::bodypart_t part;
        if ( !model->BodyPart( b, part ) ) return;
        for ( int m = 0; m < part.modelCount; ++m )
        {
            StudioFormat::model_t submodel;
            if ( !model->SubModel( b, m, submodel ) ) return;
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
    const std::shared_ptr<const Mdl44::StudioModel> model=modelloader->LoadStandaloneStudioGeometry(name,true);
    if ( !model ) { Warning( "mdl44_upload: could not load static model %s\n", name.c_str() ); return; }
    IStudioRender *renderer = g_pStudioRender;
    if ( !renderer || !materialSystemInterface ) { Warning( "mdl44_upload: StudioRender 44 is unavailable\n" ); return; }

    StudioModelGpuData handles( renderer );
    size_t skipped = 0;
    const bool ok = UploadStaticModel44( *model, handles, skipped );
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

// Exercise the actual cached-buffer upload path, including a failure after
// an earlier LOD has already allocated GPU meshes.
CON_COMMAND( mdl44_gpu_reload_test, "Verify atomic StudioRender mesh replacement after corrupt model data." )
{
    if (Cmd_Argc()!=2) { Msg("Usage: mdl44_gpu_reload_test models/path/model.mdl\n"); return; }
    const char *name=Cmd_Argv(1);
    const std::shared_ptr<const Mdl44::StudioModel> model=modelloader->LoadStandaloneStudioGeometry(name,false);
    StudioGeometryDataView data;
    if (!model || model->LodCount()<2 || !g_pStudioRender || !model->GeometryData(false,data))
    { Warning("mdl44_gpu_reload_test: model needs at least two LODs: %s\n",name); return; }
    StudioModelGpuData gpu(g_pStudioRender); unsigned int skipped=0;
    if (!gpu.Load(data,true,skipped) || skipped || !gpu.Count())
    { Warning("mdl44_gpu_reload_test: initial upload failed: %s\n",name); return; }
    const size_t count=gpu.Count(); unsigned int lodBefore=0, lodAfter=0; float metricBefore=0, metricAfter=0;
    const bool lod=gpu.LodForPixelWidth(100.0f,lodBefore,metricBefore);
    std::vector<unsigned char> corrupt(data.vtx,data.vtx+data.vtxSize);
    StudioGeometryDataView bad=data; bad.vtx=corrupt.data();
    const size_t replacementStart=Vtx7Converter::Read32(bad.vtx,offsetof(Vtx7::FileHeader,materialReplacementListOffset));
    const bool replacementRange=Vtx7Converter::Span(replacementStart,2,8,bad.vtxSize);
    if (replacementRange)
    {
        Vtx7Converter::Write32(corrupt.data(),replacementStart+8,1);
        Vtx7Converter::Write32(corrupt.data(),replacementStart+12,0x7fffffffu);
    }
    const bool replacementRejected=replacementRange && !gpu.Load(bad,true,skipped);
    const bool replacementPreserved=gpu.Count()==count && gpu.HasSkin(0) && skipped==0 &&
        gpu.LodForPixelWidth(100.0f,lodAfter,metricAfter)==lod &&
        (!lod || (lodBefore==lodAfter && metricBefore==metricAfter));
    std::memcpy(corrupt.data(),data.vtx,data.vtxSize);
    size_t bodies,models,lods,meshes,groups; uint32_t nb,nm,nl,nmesh,ngroup;
    const bool groupRange=Vtx7Converter::Child(bad.vtx,bad.vtxSize,0,offsetof(Vtx7::FileHeader,numBodyParts),offsetof(Vtx7::FileHeader,bodyPartOffset),sizeof(Vtx7::BodyPart),bodies,nb) && nb &&
        Vtx7Converter::Child(bad.vtx,bad.vtxSize,bodies,offsetof(Vtx7::BodyPart,numModels),offsetof(Vtx7::BodyPart,modelOffset),sizeof(Vtx7::Model),models,nm) && nm &&
        Vtx7Converter::Child(bad.vtx,bad.vtxSize,models,offsetof(Vtx7::Model,numLODs),offsetof(Vtx7::Model,lodOffset),sizeof(Vtx7::ModelLod),lods,nl) && nl>1 &&
        Vtx7Converter::Child(bad.vtx,bad.vtxSize,lods+sizeof(Vtx7::ModelLod),offsetof(Vtx7::ModelLod,numMeshes),offsetof(Vtx7::ModelLod,meshOffset),sizeof(Vtx7::Mesh),meshes,nmesh) && nmesh &&
        Vtx7Converter::Child(bad.vtx,bad.vtxSize,meshes,offsetof(Vtx7::Mesh,numStripGroups),offsetof(Vtx7::Mesh,stripGroupOffset),sizeof(Vtx7::StripGroup),groups,ngroup) && ngroup;
    if (groupRange) Vtx7Converter::Write32(corrupt.data(),groups+offsetof(Vtx7::StripGroup,vertOffset),0x7fffffffu);
    const bool groupRejected=groupRange && !gpu.Load(bad,true,skipped);
    const bool groupPreserved=gpu.Count()==count && gpu.HasSkin(0) && skipped==0;
    std::memcpy(corrupt.data(),data.vtx,data.vtxSize);
    Vtx7Converter::Write32(corrupt.data(),offsetof(Vtx7::FileHeader,checksum),0);
    const bool checksumRejected=!gpu.Load(bad,true,skipped);
    const bool checksumPreserved=gpu.Count()==count && gpu.HasSkin(0) && skipped==0;
    const bool reloaded=gpu.Load(data,true,skipped) && gpu.Count()==count && gpu.HasSkin(0) && skipped==0;
    if (replacementRejected && replacementPreserved && groupRejected && groupPreserved && checksumRejected && checksumPreserved && reloaded)
        Msg("mdl44_gpu_reload_test: %s OK (%u groups; bad LOD, group and checksum preserved old data; retry succeeded)\n",name,static_cast<unsigned>(count));
    else Warning("mdl44_gpu_reload_test: %s failed (LOD %d/%d, group %d/%d, checksum %d/%d, retry %d)\n",
        name,replacementRejected,replacementPreserved,groupRejected,groupPreserved,checksumRejected,checksumPreserved,reloaded);
}

CON_COMMAND( mdl44_cache_test, "Test releasing and recreating a static MDL 44 GPU cache." )
{
    if ( Cmd_Argc() != 2 ) { Msg( "Usage: mdl44_cache_test models/path/model.mdl\n" ); return; }
    const char *name = Cmd_Argv( 1 );
    Mdl44MapCache *cache = Mdl44MapCacheCreateStandalone( name );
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
