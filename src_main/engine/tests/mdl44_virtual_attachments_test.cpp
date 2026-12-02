// mdl44_virtual_attachments_test <Police.mdl> <Police_animations.mdl>
#include "../mdl44_virtual.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    Mdl44Virtual::Model model;
    for (int i=1;i<argc;++i)
    {
        std::ifstream file(argv[i],std::ios::binary);
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        Mdl44Skeleton::Skeleton skeleton; Mdl44Animation::Animations animations;
        Mdl44Sequence::Data sequences; std::vector<Mdl44Virtual::Attachment> attachments;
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
        const Mdl44Virtual::Attachment *attachment=NULL; int bone=-1;
        assert(model.GetAttachment(i,attachment,bone));
        if (attachment->name!="baton") continue;
        const Mdl44Virtual::Entry &entry=model.Attachments()[i];
        assert(entry.group==1);
        const Mdl44Virtual::Group &included=model.Groups()[entry.group];
        assert(bone>=0 && static_cast<size_t>(bone)<model.Groups()[0].skeleton.bones.size());
        assert(Mdl44Sequence::EqualName(model.Groups()[0].skeleton.bones[bone].name,
                                        included.skeleton.bones[attachment->bone].name));
        std::printf("baton: attachment %zu, included bone %d -> root bone %d (%s)\n",
                    i,attachment->bone,bone,model.Groups()[0].skeleton.bones[bone].name.c_str());
        found=true;
    }
    assert(found);
    return 0;
}
