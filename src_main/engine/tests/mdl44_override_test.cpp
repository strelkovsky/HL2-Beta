// mdl44_override_test <monk_animations.mdl>
#include "../mdl44_sequence.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    Mdl44Sequence::Data parsed;
    assert(Mdl44Sequence::Parse(bytes.data(), bytes.size(), parsed));
    const Mdl44Sequence::Sequence *seq=Mdl44Sequence::Find(parsed,"layer_Aim_all");
    assert(seq && (seq->flags & 0x0800) && seq->animations.empty());
    StudioFormat::Header hdr={};
    assert(StudioFormat::ReadHeader(bytes.data(),bytes.size(),sizeof(hdr),hdr));
    const size_t index=static_cast<size_t>(seq-&parsed.sequences[0]);
    const size_t flags=static_cast<size_t>(hdr.localseqindex)+index*212+12;
    const int32_t withoutOverride=seq->flags & ~0x0800;
    std::memcpy(bytes.data()+flags,&withoutOverride,sizeof(withoutOverride));
    Mdl44Sequence::Data invalid;
    assert(!Mdl44Sequence::Parse(bytes.data(),bytes.size(),invalid));
    std::puts("Empty forward declaration accepted; invalid empty sequence rejected");
    return 0;
}
