// mdl44_server_events_test <retail model containing named server events>
#include "../../game_shared/studio44_server_events.h"
#include "../mdl44_sequence.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    using namespace Studio44ServerEvents;
    assert(Matches(0.2f,0.2f,0.6f,false));
    assert(!Matches(0.6f,0.2f,0.6f,false));
    assert(Matches(0.95f,0.8f,0.2f,true));
    assert(Matches(0.0f,0.8f,0.2f,true));
    assert(!Matches(0.5f,0.8f,0.2f,true));
    assert(!Matches(0.9f,0.8f,0.2f,false));
    assert(!Matches(std::numeric_limits<float>::quiet_NaN(),0,1,false));
    assert(Classify(0,1001,"")==Legacy);
    assert(Classify(0,5004,"")==Ignore);
    assert(Classify(1024,0,"AE_METROPOLICE_BATON_ON")==Named);
    assert(Classify(1024,0,"AE_CL_playSOUND")==Ignore);
    assert(Classify(1024,0,"AE_NPC_MUZZLEFLASH")==Ignore);
    assert(Classify(1024,0,"AE_CLIENT_EFFECT_ATTACH")==Ignore);
    assert(Classify(1024|16,0,"AE_SV_TEST")==Ignore);
    assert(Classify(1024|16|1,0,"AE_WPN_PRIMARYATTACK")==Named);
    assert(Classify(1024|2,0,"AE_SV_TEST")==Named);
    assert(Classify(1024,0,NULL)==Ignore);

    std::ifstream input(argv[1],std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
    Mdl44Sequence::Data model; assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),model));
    int named=0;
    for (size_t s=0; s<model.sequences.size(); ++s)
        for (size_t i=0; i<model.sequences[s].events.size(); ++i)
        {
            Mdl44Sequence::EventData e; assert(Mdl44Sequence::ReadEvent(bytes.data(),bytes.size(),model.sequences[s].events[i].offset,e));
            if (Classify(e.type,e.event,e.name)==Named) ++named;
        }
    assert(named>0);
    std::printf("%d named server events recognised; interval and type tests passed\n",named);
}
