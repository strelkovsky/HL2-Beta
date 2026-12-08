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
        assert(Mdl44Skeleton::Parse(data.data(),data.size(),skeleton));
        assert(Mdl44Animation::Parse(data.data(),data.size(),animations));
        assert(Mdl44Sequence::Parse(data.data(),data.size(),sequences));
        assert(Mdl44Virtual::ReadAttachments(data.data(),data.size(),attachments));
        assert(model.Append(argv[i],skeleton,animations,sequences,NULL,&attachments));
    }
    // The retail policeman obtains the baton's attachment from its included
    // animation model; its bone and transform must come from the right groups.
    bool found=false;
    for (size_t i=0;i<model.Attachments().size();++i)
    {
        const StudioVirtual::Attachment *attachment=NULL; int bone=-1;
        assert(model.GetAttachment(i,attachment,bone));
        if (attachment->name!="baton") continue;
        const StudioVirtual::Entry &entry=model.Attachments()[i];
        assert(entry.group==1);
        const StudioVirtual::Group &included=model.Groups()[entry.group];
        assert(bone>=0 && static_cast<size_t>(bone)<model.Groups()[0].skeleton.bones.size());
        assert(Mdl44Sequence::EqualName(model.Groups()[0].skeleton.bones[bone].name,
                                        included.skeleton.bones[attachment->bone].name));
        std::printf("baton: attachment %zu, included bone %d -> root bone %d (%s)\n",
                    i,attachment->bone,bone,model.Groups()[0].skeleton.bones[bone].name.c_str());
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
    Mdl44Skeleton::Skeleton skeleton; skeleton.bones.resize(1); skeleton.bones[0].name="root"; skeleton.bones[0].parent=-1;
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
    assert(hdr.pAttachment(1,mapped,bone) && mapped->name=="flash" && bone==0);
    assert(!hdr.pAttachment(-1,mapped,bone) && !hdr.pAttachment(2,mapped,bone));
    return 0;
}
