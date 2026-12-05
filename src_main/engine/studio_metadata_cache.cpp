// Model metadata and virtual groups owned by the engine model loader.
#include "quakedef.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "modelloader.h"
#include "studio_metadata_internal.h"
#include <climits>

// memdbgon must be the last include file.
#include "tier0/memdbgon.h"

bool StudioReadModelFile( const std::string &name, std::vector<unsigned char> &out )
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
bool StudioLoadVirtualGroup(IModelLoader &loader, const std::string &name, Mdl44Virtual::Model &model, std::vector<std::string> &stack,
                               const unsigned char *rootBytes, size_t rootSize,
                               std::vector<Mdl44GroupSource> *sources)
{
    if (stack.size() >= 32) { Warning("MDL 44 virtual model: include depth exceeded at %s\n",name.c_str()); return false; }
    for(size_t i=0;i<stack.size();++i)
        if(Mdl44Sequence::EqualName(stack[i],name)) { Warning("MDL 44 virtual model: include cycle at %s\n",name.c_str()); return false; }
    std::vector<unsigned char> bytes; Mdl44Skeleton::Skeleton skeleton;
    Mdl44Animation::Animations anims; Mdl44Sequence::Data sequences;
    std::vector<Mdl44Blend::PoseParameter> poseParameters;
    std::vector<Mdl44Virtual::Attachment> attachments;
    std::vector<Mdl44IK::Chain> ikChains;
    std::vector<Mdl44Sequence::IKLock> autoplayLocks;
    if(!rootBytes && !StudioReadModelFile(name,bytes))
    {
        // SE2007 retains the root and other groups when an include is absent.
        // A missing root is still a load failure. Do not mask malformed data.
        Warning("MDL 44 virtual model: cannot load %s%s\n",name.c_str(),stack.empty() ? "" : " (skipping include)");
        return !stack.empty();
    }
    const unsigned char *data = rootBytes ? rootBytes : bytes.data();
    const size_t size = rootBytes ? rootSize : bytes.size();
    const bool ikValid=Mdl44IK::Parse(data,size,ikChains);
    if(!Mdl44Skeleton::Parse(data,size,skeleton) ||
       !Mdl44Animation::Parse(data,size,anims) || !Mdl44Sequence::Parse(data,size,sequences) ||
       !Mdl44Blend::ParseParameters(data,size,poseParameters) || !Mdl44Virtual::ReadAttachments(data,size,attachments) ||
       !Mdl44Virtual::ReadAutoplayLocks(data,size,autoplayLocks) ||
       !model.Append(name.c_str(),skeleton,anims,sequences,&poseParameters,&attachments,ikValid?&ikChains:NULL,&autoplayLocks))
    { Warning("MDL 44 virtual model: cannot load %s\n",name.c_str()); return false; }
    if (sources)
    {
        // Keep exactly the bytes used to construct the group. Identical
        // included MDLs can share storage across parent models.
        Mdl44GroupSource source;
        if (!rootBytes)
        {
            source.buffer=loader.AcquireStudioModelBuffer(name,bytes.data(),bytes.size());
            if (!source.buffer) source.mdl.swap(bytes);
        }
        sources->push_back(std::move(source));
    }
    stack.push_back(name);
    for(size_t i=0;i<sequences.includes.size();++i)
        if(!StudioLoadVirtualGroup(loader,sequences.includes[i].name,model,stack,NULL,0,sources)) { stack.pop_back(); return false; }
    stack.pop_back();
    return true;
}

Mdl44GroupSource *Mdl44CachedModel::GetGroupSource(IModelLoader &loader, size_t index)
{
    if(index>=sources.size() || index>=virtualModel.Groups().size()) return NULL;
    Mdl44GroupSource &source=sources[index];
    if(!source.attempted)
    {
        source.attempted=true;
        const Mdl44Virtual::Group &group=virtualModel.Groups()[index];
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
                    source.animationBuffer=loader.LoadStudioAnimationBuffer(aniName);
                }
            }
        }
    }
    return source.valid ? &source : NULL;
}

const char *Mdl44CachedModel::SequenceString(int sequence, bool activity) const
{
    if (sequence<0 || static_cast<size_t>(sequence)>=virtualModel.Sequences().size()) return NULL;
    const Mdl44Virtual::Entry &where=virtualModel.Sequences()[sequence];
    if (where.group>=sources.size()) return NULL;
    const Mdl44GroupSource &source=sources[where.group];
    Studio44::studiohdr_t header; const char *text=NULL;
    if (!source.Data() || !Studio44::ReadHeader(source.Data(),source.Size(),sizeof(header),header) ||
        where.index>static_cast<size_t>(INT_MAX) ||
        !Studio44::LocalSequenceString(source.Data(),source.Size(),header,static_cast<int>(where.index),activity,text)) return NULL;
    return text;
}

bool Mdl44CachedModel::AttachmentLocalTransform(int index, float *matrix) const
{
    const Mdl44Virtual::Attachment *attachment; int bone;
    if (!matrix || index<0 || !virtualModel.GetAttachment(static_cast<size_t>(index),attachment,bone)) return false;
    const Mdl44Virtual::Entry &where=virtualModel.Attachments()[index];
    if (where.group>=sources.size() || where.index>static_cast<size_t>(INT_MAX)) return false;
    const Mdl44GroupSource &source=sources[where.group];
    Studio44::studiohdr_t header;
    return source.Data() && Studio44::ReadHeader(source.Data(),source.Size(),sizeof(header),header) &&
        Studio44::AttachmentLocalTransform(source.Data(),source.Size(),header,static_cast<int>(where.index),matrix);
}

StudioMetadataCache::StudioMetadataCache() {}
StudioMetadataCache::~StudioMetadataCache() {}
Mdl44CachedModel *StudioMetadataCache::Find(const model_t *identity) const
{
    Entries::const_iterator found=m_entries.find(identity);
    return found==m_entries.end() ? NULL : found->second.get();
}
void StudioMetadataCache::Erase(const model_t *identity) { m_entries.erase(identity); }
void StudioMetadataCache::Clear() { m_entries.clear(); }
std::shared_ptr<const StudioModelBuffer> StudioMetadataCache::GetBuffer(const model_t *model) const
{
    Mdl44CachedModel *cached=Find(model);
    return cached ? cached->nativeModel : std::shared_ptr<const StudioModelBuffer>();
}
const char *StudioMetadataCache::GetName(const model_t *model) const
{
    Mdl44CachedModel *cached=Find(model);
    return cached ? cached->originalName.c_str() : NULL;
}
bool StudioMetadataCache::Create(model_t *model, const char *name, const unsigned char *bytes, size_t size, IModelLoader &loader)
{
    if (!model || !name || !*name || !bytes || !size) return false;
    std::unique_ptr<Mdl44CachedModel> cached(new Mdl44CachedModel);
    cached->identity=model; cached->originalName=name; cached->flexValid=false; cached->ikValid=false;
    cached->animatedAttempted=false; cached->animatedValid=false; cached->animatedLogged=false; cached->animatedPoseWarning=false;
    Studio44::studiohdr_t header;
    if (!Studio44::ReadHeader(bytes,size,sizeof(header),header)) return false;
    // Root and included models share immutable storage when name and content match.
    // Ignore trailing file padding, just as StudioModelBuffer::Assign does.
    cached->nativeModel=loader.AcquireStudioModelBuffer(name,bytes,static_cast<size_t>(header.length));
    std::vector<std::string> stack;
    if(!cached->nativeModel ||
       !StudioLoadVirtualGroup(loader,name,cached->virtualModel,stack,cached->nativeModel->Data(),cached->nativeModel->Size(),&cached->sources)) return false;
    // Use virtual indices after included sequences and overrides are resolved.
    for (size_t i=0;i<cached->virtualModel.Sequences().size();++i)
    {
        const Mdl44Sequence::Sequence *seq=cached->virtualModel.GetSequence(i);
        if (seq && (seq->flags & 0x0008))
        {
            const Mdl44Virtual::Entry &where=cached->virtualModel.Sequences()[i];
            const Mdl44Virtual::Group &group=cached->virtualModel.Groups()[where.group];
            bool dynamic=false;
            for (size_t j=0;j<seq->animations.size();++j)
            {
                const unsigned int clip=seq->animations[j];
                if (clip>=group.animations.clips.size() ||
                    (group.animations.clips[clip].frames>1 && group.animations.clips[clip].fps>0)) { dynamic=true; break; }
            }
            cached->autoplaySequences.push_back(static_cast<int>(i));
            cached->autoplayDynamic.push_back(dynamic ? 1 : 0);
        }
    }
    cached->flexValid=Mdl44Flex::Parse(cached->nativeModel->Data(),cached->nativeModel->Size(),cached->flex);
    cached->ikValid=Mdl44IK::Parse(cached->nativeModel->Data(),cached->nativeModel->Size(),cached->ikChains);
    Assert(cached->sources.size() == cached->virtualModel.Groups().size());
    if (!cached->sources.empty()) cached->sources[0].buffer=cached->nativeModel;
    Msg("MDL 44 model cache: %s: %u groups, %u sequences\n",cached->originalName.c_str(),
        static_cast<unsigned>(cached->virtualModel.Groups().size()),
        static_cast<unsigned>(cached->virtualModel.Sequences().size()));
    m_entries[model]=std::move(cached);
    return true;
}
