// Retail APC contains non-finite event cycles; retain its valid sequences.
#include "../mdl44_sequence.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc,char **argv)
{
    if (argc!=2) return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),{});
    Mdl44Sequence::Data data; assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),data));
    const Mdl44Sequence::Sequence *attack=Mdl44Sequence::Find(data,"attack1");
    assert(attack && attack->events.empty());
    for (size_t i=0;i<data.sequences.size();++i)
        for (size_t j=0;j<data.sequences[i].events.size();++j)
        { Mdl44Sequence::EventData event; assert(Mdl44Sequence::ReadEvent(bytes.data(),bytes.size(),data.sequences[i].events[j].offset,event) && std::isfinite(event.cycle)); }
}
