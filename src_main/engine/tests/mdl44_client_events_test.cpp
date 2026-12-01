// mdl44_client_events_test <retail male_shared.mdl>
#include "../../game_shared/studio44_client_events.h"
#include "../mdl44_sequence.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>
int main(int argc,char **argv)
{
    if(argc!=2) return 2;
    Studio44ClientEvents::Window w;
    assert(Studio44ClientEvents::Prepare(0.7f,0.8f,true,w));
    assert(w.previous<0 && w.current==0 && Studio44ClientEvents::Matches(w,0,0));
    assert(!Studio44ClientEvents::Matches(w,0.1f,0));
    assert(Studio44ClientEvents::Prepare(0.2f,0.6f,false,w));
    assert(!Studio44ClientEvents::Matches(w,0.2f,0));
    assert(Studio44ClientEvents::Matches(w,0.6f,0));
    assert(!Studio44ClientEvents::Matches(w,0.61f,0));
    assert(!Studio44ClientEvents::Prepare(0.4f,0.4f,false,w));
    assert(!Studio44ClientEvents::Prepare(0.4f,0.3f,false,w));
    assert(!Studio44ClientEvents::Prepare(std::numeric_limits<float>::quiet_NaN(),0,false,w));
    assert(Studio44ClientEvents::Prepare(0.8f,0.2f,false,w) && w.wrapped);
    assert(Studio44ClientEvents::Matches(w,0.9f,0) && !Studio44ClientEvents::Matches(w,0.1f,0));
    assert(Studio44ClientEvents::Matches(w,0.0f,1) && Studio44ClientEvents::Matches(w,0.1f,1));
    assert(!Studio44ClientEvents::Matches(w,0.8f,0) && !Studio44ClientEvents::Matches(w,0.9f,1));
    assert(Studio44ClientEvents::IsLegacyClientEvent(0,6004));
    assert(!Studio44ClientEvents::IsLegacyClientEvent(0,3001));
    assert(!Studio44ClientEvents::IsLegacyClientEvent(1<<10,6004));
    std::ifstream f(argv[1],std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    Mdl44Sequence::Data sequences; assert(Mdl44Sequence::Parse(data.data(),data.size(),sequences));
    int left=0,right=0;
    for(size_t i=0;i<sequences.sequences.size();++i)
        for(size_t j=0;j<sequences.sequences[i].events.size();++j)
        {
            const Mdl44Sequence::Event &e=sequences.sequences[i].events[j];
            if(!Studio44ClientEvents::IsLegacyClientEvent(e.type,e.event)) continue;
            if(e.event==6004 || e.event==6005) { assert(e.options=="NPC_Citizen"); if(e.event==6004) ++left; else ++right; }
        }
    assert(left>0 && right>0);
    std::printf("retail citizen: %d left and %d right client footstep events; timing windows passed\n",left,right);
}
