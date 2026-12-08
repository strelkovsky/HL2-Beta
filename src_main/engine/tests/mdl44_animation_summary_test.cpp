// Validate virtual-animation summaries used by client shadow classification.
#include "../studio_header.h"
#include <cassert>
static CStudioHdr Header(const StudioVirtual::Model &model)
{
    std::shared_ptr<StudioVirtualModelData> data(new StudioVirtualModelData);
    data->model=model;
    return CStudioHdr(data);
}
int main()
{
    StudioVirtual::Model empty;
    int count=123; bool singleFrame=true;
    assert(!Header(empty).AnimationSummary(count,singleFrame));
    assert(count==123 && singleFrame);
    Mdl44Skeleton::Skeleton skeleton={};
    Studio44::bone_t record={}; record.parent=-1; Mdl44Skeleton::Bone bone={}; bone.name="root"; bone.record=reinterpret_cast<const unsigned char *>(&record);
    skeleton.bones.push_back(bone);
    Mdl44Sequence::Data sequences;
    Mdl44Animation::Animations none;
    assert(empty.Append("root",skeleton,none,sequences));
    assert(Header(empty).AnimationSummary(count,singleFrame) && count==0 && !singleFrame);
    Mdl44Animation::Animations staticAnim;
    Mdl44Animation::Descriptor clip={}; clip.name="idle"; clip.frames=1;
    staticAnim.clips.push_back(clip);
    StudioVirtual::Model one;
    assert(one.Append("root",skeleton,staticAnim,sequences));
    assert(Header(one).AnimationSummary(count,singleFrame) && count==1 && singleFrame);
    Mdl44Animation::Animations movingAnim;
    clip.name="walk"; clip.frames=12; movingAnim.clips.push_back(clip);
    StudioVirtual::Model moving;
    assert(moving.Append("root",skeleton,movingAnim,sequences));
    assert(Header(moving).AnimationSummary(count,singleFrame) && count==1 && !singleFrame);
    assert(one.Append("included",skeleton,movingAnim,sequences));
    assert(Header(one).AnimationSummary(count,singleFrame) && count==2 && !singleFrame);
    StudioVirtual::Model included;
    assert(included.Append("root",skeleton,none,sequences));
    assert(included.Append("included",skeleton,staticAnim,sequences));
    assert(!Header(included).pAnimdesc(-1) && Header(included).pAnimdesc(0) && !Header(included).pAnimdesc(1));
    assert(!std::strcmp(Header(included).pAnimdesc(0)->name,"idle"));
    assert(Header(included).AnimationSummary(count,singleFrame) && count==1 && singleFrame);
    Mdl44Animation::Animations invalid;
    clip.name="bad"; clip.frames=0; invalid.clips.push_back(clip);
    StudioVirtual::Model malformed;
    assert(malformed.Append("root",skeleton,invalid,sequences));
    count=9; singleFrame=true;
    assert(!Header(malformed).AnimationSummary(count,singleFrame) && count==9 && singleFrame);
}
