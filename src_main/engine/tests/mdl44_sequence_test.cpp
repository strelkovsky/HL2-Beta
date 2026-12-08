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
    assert(Mdl44Sequence::Find(master,"IDLE_SUBTLE") == &master.sequences[0]);
    assert(std::fabs(master.sequences[0].fadeInTime-0.2f)<0.0001f);
    assert(std::fabs(master.sequences[0].fadeOutTime-0.2f)<0.0001f);
    Mdl44Sequence::Sequence from=master.sequences[0], to=master.sequences[0];
    float fade=-1;
    from.fadeOutTime=0.4f; to.fadeInTime=0.1f;
    assert(Mdl44Sequence::TransitionTime(from,to,fade) && std::fabs(fade-0.1f)<0.0001f);
    from.fadeOutTime=0.05f;
    assert(Mdl44Sequence::TransitionTime(from,to,fade) && std::fabs(fade-0.05f)<0.0001f);
    to.flags |= 0x0002;
    assert(Mdl44Sequence::TransitionTime(from,to,fade) && fade==0.0f);
    to.flags &= ~0x0002; to.fadeInTime=-1.0f; fade=3.0f;
    assert(!Mdl44Sequence::TransitionTime(from,to,fade) && fade==3.0f);
    to.fadeInTime=0.1f; from.fadeOutTime=std::numeric_limits<float>::quiet_NaN();
    assert(!Mdl44Sequence::TransitionTime(from,to,fade) && fade==3.0f);
    to.flags |= 0x0002;
    assert(Mdl44Sequence::TransitionTime(from,to,fade) && fade==0.0f);
    assert(!Mdl44Sequence::Find(master,"no_such_sequence"));
    bool foundInclude=false,foundGesture=false;
    for(size_t i=0;i<master.includes.size();++i) if(Mdl44Sequence::EqualName(master.includes[i].name,"models/gman_gestures.mdl")) foundInclude=true;
    for(size_t i=0;i<include.sequences.size();++i) if(Mdl44Sequence::EqualName(include.sequences[i].label,"HG_headback")) foundGesture=true;
    assert(foundInclude && foundGesture);
    const Mdl44Sequence::Sequence *lean=Mdl44Sequence::Find(include,"P_leanback");
    assert(lean && lean->layers.size()==2 && lean->boneWeights.size()==56);
    assert(std::fabs(lean->fadeOutTime-0.2f)<0.0001f);
    assert(Mdl44Sequence::EqualName(include.sequences[lean->layers[0].sequence].label,"P_leanbackapexDelta"));
    assert(Mdl44Sequence::EqualName(include.sequences[lean->layers[1].sequence].label,"P_leanbackloopDelta"));
    assert(lean->layers[1].flags==64);
    Mdl44Skeleton::Skeleton masterSkeleton,localSkeleton;
    assert(Mdl44Skeleton::Parse(a.data(),a.size(),masterSkeleton) && Mdl44Skeleton::Parse(b.data(),b.size(),localSkeleton));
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
        Studio44::studiohdr_t policeHeader={};
        assert(Studio44::ReadHeader(police.data(),police.size(),344,policeHeader));
        bool corrupted=false;
        for (int i=0;i<policeHeader.numlocalseq;++i)
        {
            size_t seq=static_cast<size_t>(policeHeader.localseqindex)+static_cast<size_t>(i)*212;
            std::string name;
            assert(Mdl44Sequence::RelativeString(police.data(),police.size(),seq,Mdl44Skeleton::ReadI32(police.data(),seq+4),name));
            if (!Mdl44Sequence::EqualName(name,"activatebaton")) continue;
            size_t event=seq+static_cast<size_t>(Mdl44Skeleton::ReadI32(police.data(),seq+28));
            int32_t badName=INT32_MAX;
            std::memcpy(police.data()+event+76,&badName,sizeof(badName)); corrupted=true; break;
        }
        assert(corrupted && !Mdl44Sequence::Parse(police.data(),police.size(),data));
        assert(Mdl44Sequence::Find(data,"activatebaton")); // failed parse leaves output intact
    }
    std::printf("master: %u sequences, %u includes; gestures: %u sequences; %u/%u bones mapped\n",
        unsigned(master.sequences.size()),unsigned(master.includes.size()),unsigned(include.sequences.size()),unsigned(matched),unsigned(map.size()));
}
