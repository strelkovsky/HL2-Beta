// mdl44_virtual_attachments_test <Police.mdl> <Police_animations.mdl>
#include "../mdl44_virtual.h"
#include "../studio_header.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    StudioVirtual::Model model; std::vector<std::vector<unsigned char> > modelBytes(argc);
    for (int i=1;i<argc;++i)
    {
        std::ifstream file(argv[i],std::ios::binary);
        modelBytes[i]=std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        const std::vector<unsigned char> &data=modelBytes[i];
        Mdl44Skeleton::Skeleton skeleton; Mdl44Animation::Animations animations;
        Mdl44Sequence::Data sequences; std::vector<StudioVirtual::Attachment> attachments;
        assert(!data.empty());
        std::shared_ptr<StudioModelBuffer> pinned(new StudioModelBuffer); assert(pinned->Assign(data.data(),data.size()));
        std::weak_ptr<StudioModelBuffer> lifetime=pinned;
        assert(Mdl44Skeleton::Parse(pinned->Data(),pinned->Size(),skeleton));
        assert(Mdl44Animation::Parse(pinned->Data(),pinned->Size(),animations,pinned));
        assert(Mdl44Sequence::Parse(pinned->Data(),pinned->Size(),sequences,pinned));
        assert(Mdl44Virtual::ReadAttachments(pinned->Data(),pinned->Size(),attachments));
        std::vector<Mdl44Blend::PoseParameter> poses;
        assert(Mdl44Blend::ParseParameters(pinned->Data(),pinned->Size(),poses));
        std::vector<Mdl44IK::Chain> chains; assert(Mdl44IK::Parse(pinned->Data(),pinned->Size(),chains));
        if (!sequences.sequences.empty() && !sequences.sequences[0].animations.empty())
        {
            Mdl44Sequence::Data wrong=sequences;
            wrong.sequences[0].animations.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (!sequences.sequences.empty() && !sequences.sequences[0].boneWeights.empty())
        {
            Mdl44Sequence::Data wrong=sequences;
            wrong.sequences[0].boneWeights.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        for (size_t s=0;s<sequences.sequences.size();++s) if (!sequences.sequences[s].layers.empty())
        {
            Mdl44Sequence::Data wrong=sequences; wrong.sequences[s].layers.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups); break;
        }
        for (size_t s=0;s<sequences.sequences.size();++s) if (!sequences.sequences[s].ikLocks.empty())
        {
            Mdl44Sequence::Data wrong=sequences; wrong.sequences[s].ikLocks.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups); break;
        }
        for (size_t s=0;s<sequences.sequences.size();++s) if (sequences.sequences[s].events.rawCount)
        {
            Mdl44Sequence::Data wrong=sequences; wrong.sequences[s].events.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups); break;
        }
        if (!sequences.includes.empty())
        {
            Mdl44Sequence::Data wrong=sequences; wrong.includes.data=pinned->Data()+1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (sequences.transitions.size>1)
        {
            Mdl44Sequence::Data wrong=sequences;
            wrong.transitions.data=pinned->Data()+pinned->Size()-1;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (!sequences.nodes.empty())
        {
            Mdl44Sequence::Data wrong=sequences; wrong.nodes[0]="outside";
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,wrong,&poses,&attachments,&chains,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (!chains.empty())
        {
            std::vector<Mdl44IK::Chain> wrong=chains; wrong[0].name="outside";
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,sequences,&poses,&attachments,&wrong,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (!poses.empty())
        {
            std::vector<Mdl44Blend::PoseParameter> wrong=poses; wrong[0].name="outside";
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,sequences,&wrong,&attachments,NULL,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        if (!attachments.empty())
        {
            std::vector<StudioVirtual::Attachment> wrong=attachments;
            wrong[0].name="outside"; wrong[0].valid=true;
            const size_t groups=model.Groups().size();
            assert(!model.Append(argv[i],skeleton,animations,sequences,NULL,&wrong,NULL,NULL,pinned));
            assert(model.Groups().size()==groups);
        }
        assert(model.Append(argv[i],skeleton,animations,sequences,&poses,&attachments,&chains,NULL,pinned));
        pinned.reset(); animations=Mdl44Animation::Animations(); sequences=Mdl44Sequence::Data();
        assert(!lifetime.expired());
    }
    // The retail policeman obtains the baton's attachment from its included
    // animation model; its bone and transform must come from the right groups.
    bool found=false;
    for (size_t i=0;i<model.Attachments().size();++i)
    {
        const StudioVirtual::Attachment *attachment=NULL; int bone=-1;
        assert(model.GetAttachment(i,attachment,bone));
        if (std::strcmp(attachment->name,"baton")!=0) continue;
        const StudioVirtual::Entry &entry=model.Attachments()[i];
        assert(entry.group==1);
        const StudioVirtual::Group &included=model.Groups()[entry.group];
        assert(bone>=0 && static_cast<size_t>(bone)<model.Groups()[0].skeleton.bones.size());
        assert(Mdl44Sequence::EqualName(model.Groups()[0].skeleton.bones[bone].name,
                                        included.skeleton.bones[attachment->bone].name));
        std::printf("baton: attachment %zu, included bone %d -> root bone %d (%s)\n",
                    i,attachment->bone,bone,model.Groups()[0].skeleton.bones[bone].name);
        found=true;
    }
    assert(found);
    for (size_t g=0;g<model.Groups().size();++g)
    {
        const StudioVirtual::Group &group=model.Groups()[g];
        assert(group.masterAttachment.size()==group.attachments.size());
        for (size_t i=0;i<group.attachments.size();++i)
        {
            const int mapped=group.masterAttachment[i];
            if (mapped<0) continue;
            const StudioVirtual::Attachment *attachment=NULL; int bone=-1;
            assert(model.GetAttachment(mapped,attachment,bone));
            assert(Mdl44Sequence::EqualName(attachment->name,group.attachments[i].name));
        }
    }
    // Duplicates reuse earlier groups; an unmapped bone has no global index.
    Mdl44Skeleton::Skeleton skeleton; skeleton.bones.resize(1); Studio44::bone_t record={}; record.parent=-1; skeleton.bones[0].name="root"; skeleton.bones[0].record=reinterpret_cast<const unsigned char *>(&record);
    Mdl44Animation::Animations animations; Mdl44Sequence::Data sequences;
    StudioVirtual::Attachment a={}; a.name="barrel"; a.bone=0; a.valid=true;
    std::vector<StudioVirtual::Attachment> root(1,a), child(1,a);
    a.name="flash"; child.push_back(a); a.name="missing"; a.bone=7; child.push_back(a);
    std::shared_ptr<StudioVirtualModelData> synthetic(new StudioVirtualModelData);
    assert(synthetic->model.Append("root",skeleton,animations,sequences,NULL,&root));
    assert(synthetic->model.Append("child",skeleton,animations,sequences,NULL,&child));
    std::weak_ptr<StudioVirtualModelData> lifetime=synthetic;
    CStudioHdr hdr(synthetic);
    synthetic.reset();
    assert(!lifetime.expired());
    assert(hdr.GetNumAttachments()==2 && hdr.RemapGroupAttachment(0,0)==0);
    assert(hdr.RemapGroupAttachment(1,0)==0 && hdr.RemapGroupAttachment(1,1)==1);
    assert(hdr.RemapGroupAttachment(1,2)==-1 && hdr.RemapGroupAttachment(2,0)==-1);
    const StudioVirtual::Attachment *mapped=NULL; int bone=-1;
    assert(hdr.pAttachment(1,mapped,bone) && !std::strcmp(mapped->name,"flash") && bone==0);
    assert(!hdr.pAttachment(-1,mapped,bone) && !hdr.pAttachment(2,mapped,bone));
    return 0;
}
