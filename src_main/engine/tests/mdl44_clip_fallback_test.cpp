// Pass models/props_animated_breakable/Smokestack.mdl from the Orange Box.
#include "../mdl44_sequence.h"
#include <cassert>
#include <fstream>
#include <iterator>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    StudioFormat::Header header = {};
    assert(StudioFormat::ReadHeader(bytes.data(), bytes.size(), sizeof(header), header));
    assert(header.numlocalanim == 1 && header.numlocalseq == 2);
    Mdl44Sequence::Data data;
    assert(Mdl44Sequence::Parse(bytes.data(), bytes.size(), data));
    const Mdl44Sequence::Sequence *fall = Mdl44Sequence::Find(data, "fall");
    assert(fall && fall->animations.size() == 1);
    const size_t index = fall->animations.data - bytes.data();
    assert(Mdl44Animation::ReadI16(bytes.data(), index) == 1);
    assert(fall->animations[0] == 0);
    const int16_t negative = -1;
    std::memcpy(bytes.data() + index, &negative, sizeof(negative));
    assert(Mdl44Sequence::Parse(bytes.data(), bytes.size(), data));
    assert(Mdl44Sequence::Find(data, "fall")->animations[0] == 0);

    // Fallback requires a real clip and a readable blend table.
    const int32_t zero = 0, invalid = INT32_MAX;
    std::memcpy(bytes.data() + 180, &zero, sizeof(zero));
    assert(!Mdl44Sequence::Parse(bytes.data(), bytes.size(), data));
    std::memcpy(bytes.data() + 180, &header.numlocalanim, sizeof(header.numlocalanim));
    std::memcpy(bytes.data() + header.localseqindex + 60, &invalid, sizeof(invalid));
    assert(!Mdl44Sequence::Parse(bytes.data(), bytes.size(), data));
    return 0;
}
