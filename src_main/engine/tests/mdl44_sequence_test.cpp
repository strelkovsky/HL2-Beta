// mdl44_sequence_test <master.mdl> <included.mdl> [police_animations.mdl]
#include "../mdl44_sequence.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
static std::vector<unsigned char> Read(const char *path)
{ std::ifstream f(path,std::ios::binary); return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>()); }
int main(int argc,char **argv)
{
    if(argc!=3 && argc!=4) return 2;
    std::vector<unsigned char> a=Read(argv[1]),b=Read(argv[2]);
    Mdl44Sequence::Data master,include;
    if(!Mdl44Sequence::Parse(a.data(),a.size(),master)) { std::puts("master sequence parse failed"); return 1; }
    if(!Mdl44Sequence::Parse(b.data(),b.size(),include)) { std::puts("included sequence parse failed"); return 1; }
    assert(master.sequences.size()==7 && master.includes.size()==3);
    // Parsed labels from an owned MDL remain valid until the last Data copy is released.
    std::shared_ptr<StudioModelBuffer> pinned(new StudioModelBuffer); assert(pinned->Assign(a.data(),a.size()));
    std::weak_ptr<StudioModelBuffer> lifetime=pinned;
    Mdl44Sequence::Data owned; assert(Mdl44Sequence::Parse(pinned->Data(),pinned->Size(),owned,pinned));
    assert(!Mdl44Sequence::Parse(a.data(),a.size(),owned,pinned) && owned.sequences.size()==7);
    Mdl44Sequence::Data copy=owned; pinned.reset(); owned=Mdl44Sequence::Data();
    assert(!lifetime.expired() && Mdl44Sequence::Find(copy,"idle_subtle"));
    Mdl44Sequence::Include retainedInclude={NULL,NULL};
    assert(copy.includes.Read(0,retainedInclude) && retainedInclude.name && *retainedInclude.name);
    const char *savedIncludeName=retainedInclude.name;
    assert(!copy.includes.Read(copy.includes.size(),retainedInclude) && retainedInclude.name==savedIncludeName);
    const StudioFormat::Header *ownedHeader=copy.owner->Header();
    assert(ownedHeader && ownedHeader->numlocalnodes>0 && copy.transitions.data==copy.owner->Data()+ownedHeader->localnodeindex);
    assert(copy.transitions.size==static_cast<size_t>(ownedHeader->numlocalnodes)*ownedHeader->numlocalnodes);
    const uintptr_t base=reinterpret_cast<uintptr_t>(copy.owner->Data());
    const uintptr_t label=reinterpret_cast<uintptr_t>(copy.sequences[0].label);
    assert(label>=base && label-base<copy.owner->Size());
    copy=Mdl44Sequence::Data(); assert(lifetime.expired());

    assert(Mdl44Sequence::Find(master,"IDLE_SUBTLE") == &master.sequences[0]);
    StudioFormat::Header masterHeader={};
    assert(StudioFormat::ReadHeader(a.data(),a.size(),sizeof(masterHeader),masterHeader));
    float initialIn,initialOut;
    assert(StudioFormat::LocalSequenceFade(a.data(),a.size(),masterHeader,0,initialIn,initialOut));
    assert(std::fabs(initialIn-0.2f)<0.0001f && std::fabs(initialOut-0.2f)<0.0001f);
    float fade=-1;
    assert(Mdl44Sequence::TransitionTime(0.4f,0.1f,0,fade) && std::fabs(fade-0.1f)<0.0001f);
    assert(Mdl44Sequence::TransitionTime(0.05f,0.1f,0,fade) && std::fabs(fade-0.05f)<0.0001f);
    assert(Mdl44Sequence::TransitionTime(0.05f,0.1f,0x0002,fade) && fade==0.0f);
    fade=3.0f;
    assert(!Mdl44Sequence::TransitionTime(0.05f,-1.0f,0,fade) && fade==3.0f);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    assert(!Mdl44Sequence::TransitionTime(nan,0.1f,0,fade) && fade==3.0f);
    assert(Mdl44Sequence::TransitionTime(nan,0.1f,0x0002,fade) && fade==0.0f);
    assert(!Mdl44Sequence::Find(master,"no_such_sequence"));
    std::vector<unsigned char> corruptInclude=a; StudioFormat::Header includeHeader={};
    assert(StudioFormat::ReadHeader(a.data(),a.size(),sizeof(includeHeader),includeHeader));
    const int32_t invalidInclude=INT32_MAX;
    std::memcpy(corruptInclude.data()+includeHeader.includemodelindex+4,&invalidInclude,sizeof(invalidInclude));
    Mdl44Sequence::Data untouched=master;
    assert(!Mdl44Sequence::Parse(corruptInclude.data(),corruptInclude.size(),untouched) && untouched.includes.size()==master.includes.size());
    bool foundInclude=false,foundGesture=false;
    for(size_t i=0;i<master.includes.size();++i) if(Mdl44Sequence::EqualName(master.includes[i].name,"models/gman_gestures.mdl")) foundInclude=true;
    for(size_t i=0;i<include.sequences.size();++i) if(Mdl44Sequence::EqualName(include.sequences[i].label,"HG_headback")) foundGesture=true;
    assert(foundInclude && foundGesture);
    const Mdl44Sequence::Sequence *lean=Mdl44Sequence::Find(include,"P_leanback");
    assert(lean && lean->layers.size()==2 && lean->boneWeights.size()==56);
    StudioFormat::Header includedHeader={}; float leanIn,leanOut;
    assert(StudioFormat::ReadHeader(b.data(),b.size(),sizeof(includedHeader),includedHeader));
    assert(StudioFormat::LocalSequenceFade(b.data(),b.size(),includedHeader,static_cast<int>(lean-&include.sequences[0]),leanIn,leanOut));
    assert(std::fabs(leanOut-0.2f)<0.0001f);
    assert(Mdl44Sequence::EqualName(include.sequences[lean->layers[0].sequence].label,"P_leanbackapexDelta"));
    assert(Mdl44Sequence::EqualName(include.sequences[lean->layers[1].sequence].label,"P_leanbackloopDelta"));
    assert(lean->layers[1].flags==64);
    // Invalid timing is skipped at use time; invalid local sequence is rejected.
    std::vector<unsigned char> badLayer=b; const size_t leanAt=static_cast<size_t>(includedHeader.localseqindex)+static_cast<size_t>(lean-&include.sequences[0])*212;
    const size_t layerAt=leanAt+static_cast<size_t>(StudioFormat::ReadI32(b.data(),leanAt+152));
    const float nonfinite=std::numeric_limits<float>::quiet_NaN(); std::memcpy(badLayer.data()+layerAt+8,&nonfinite,sizeof(nonfinite));
    Mdl44Sequence::Data invalidTiming; assert(Mdl44Sequence::Parse(badLayer.data(),badLayer.size(),invalidTiming));
    assert(!invalidTiming.sequences[lean-&include.sequences[0]].layers[0].validTiming);
    const int16_t badSequence=-1; std::memcpy(badLayer.data()+layerAt,&badSequence,sizeof(badSequence));
    assert(!Mdl44Sequence::Parse(badLayer.data(),badLayer.size(),invalidTiming));
    StudioFormat::BoneTable masterSkeleton,localSkeleton;
    assert(StudioFormat::ReadBoneTable(a.data(),a.size(),masterSkeleton) && StudioFormat::ReadBoneTable(b.data(),b.size(),localSkeleton));
    std::vector<int> map; assert(Mdl44Sequence::MapBones(masterSkeleton,localSkeleton,map));
    size_t matched=0; for(size_t i=0;i<map.size();++i) if(map[i]>=0) ++matched;
    assert(matched>0);
    std::vector<unsigned char> corrupt=a; uint32_t bad=0x7fffffff; std::memcpy(corrupt.data()+192,&bad,4);
    assert(!Mdl44Sequence::Parse(corrupt.data(),corrupt.size(),master));
    assert(master.sequences.size()==7);
    if (argc==4)
    {
        std::vector<unsigned char> police=Read(argv[3]); Mdl44Sequence::Data data;
        assert(Mdl44Sequence::Parse(police.data(),police.size(),data));
        const Mdl44Sequence::Sequence *on=Mdl44Sequence::Find(data,"activatebaton");
        const Mdl44Sequence::Sequence *off=Mdl44Sequence::Find(data,"deactivatebaton");
        const Mdl44Sequence::Sequence *swing=Mdl44Sequence::Find(data,"swing");
        assert(on && off && swing && on->events.size()==1 && off->events.size()==1 && swing->events.size()==1);
        Mdl44Sequence::EventData onEvent,offEvent,swingEvent;
        assert(Mdl44Sequence::ReadEvent(police.data(),police.size(),on->events[0].offset,onEvent));
        assert(Mdl44Sequence::ReadEvent(police.data(),police.size(),off->events[0].offset,offEvent));
        assert(Mdl44Sequence::ReadEvent(police.data(),police.size(),swing->events[0].offset,swingEvent));
        assert(!std::strcmp(onEvent.name,"AE_METROPOLICE_BATON_ON") && (onEvent.type & (1 << 10)));
        assert(!std::strcmp(offEvent.name,"AE_METROPOLICE_BATON_OFF"));
        Mdl44Sequence::EventData unchanged=onEvent;
        assert(!Mdl44Sequence::ReadEvent(police.data(),on->events[0].offset+79,on->events[0].offset,unchanged));
        assert(unchanged.name==onEvent.name && unchanged.event==onEvent.event);
        assert(swingEvent.event==3001 && !*swingEvent.name);
        StudioFormat::Header policeHeader={};
        assert(StudioFormat::ReadHeader(police.data(),police.size(),344,policeHeader));
        bool corrupted=false;
        for (int i=0;i<policeHeader.numlocalseq;++i)
        {
            size_t seq=static_cast<size_t>(policeHeader.localseqindex)+static_cast<size_t>(i)*212;
            std::string name;
            assert(Mdl44Sequence::RelativeString(police.data(),police.size(),seq,StudioFormat::ReadI32(police.data(),seq+4),name));
            if (!Mdl44Sequence::EqualName(name,"activatebaton")) continue;
            size_t event=seq+static_cast<size_t>(StudioFormat::ReadI32(police.data(),seq+28));
            int32_t badName=INT32_MAX;
            std::memcpy(police.data()+event+76,&badName,sizeof(badName)); corrupted=true; break;
        }
        assert(corrupted && !Mdl44Sequence::Parse(police.data(),police.size(),data));
        assert(Mdl44Sequence::Find(data,"activatebaton")); // failed parse leaves output intact
    }
    std::printf("master: %u sequences, %u includes; gestures: %u sequences; %u/%u bones mapped\n",
        unsigned(master.sequences.size()),unsigned(master.includes.size()),unsigned(include.sequences.size()),unsigned(matched),unsigned(map.size()));
}
