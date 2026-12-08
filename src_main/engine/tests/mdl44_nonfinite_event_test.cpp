// Retail APC contains non-finite event cycles; retain its valid sequences.
#include "../mdl44_sequence.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
#include <limits>
int main(int argc,char **argv)
{
    if (argc!=2) return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),{});
    Mdl44Sequence::Data data; assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),data));
    // Mixed finite and non-finite cycles retain only valid event indices.
    std::vector<unsigned char> table(4*80,0); const float cycles[4]={.1f,std::numeric_limits<float>::quiet_NaN(),.8f,std::numeric_limits<float>::infinity()};
    for (size_t i=0;i<4;++i) std::memcpy(table.data()+i*80,&cycles[i],sizeof(float));
    Mdl44Sequence::EventTable events; events.data=table.data(); events.offset=100; events.rawCount=4; events.validCount=2;
    assert(events.size()==2 && events[0].offset==100 && events[1].offset==260);
    const float second=.8f; std::memcpy(table.data()+80,&second,sizeof(second));
    events.rawCount=events.validCount=2; assert(events[1].offset==180);
    const Mdl44Sequence::Sequence *attack=Mdl44Sequence::Find(data,"attack1");
    assert(attack && attack->events.empty());
    for (size_t i=0;i<data.sequences.size();++i)
        for (size_t j=0;j<data.sequences[i].events.size();++j)
        { Mdl44Sequence::EventData event; assert(Mdl44Sequence::ReadEvent(bytes.data(),bytes.size(),data.sequences[i].events[j].offset,event) && std::isfinite(event.cycle)); }
}
