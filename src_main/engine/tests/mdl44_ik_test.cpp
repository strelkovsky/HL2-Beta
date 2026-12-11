// Standalone: mdl44_ik_test <retail male_01.mdl> <retail oildrum001.mdl>
#include "../mdl44_ik.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>

static std::vector<unsigned char> Read(const char *path)
{
    std::ifstream file(path, std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}
static void Put32(std::vector<unsigned char> &bytes, size_t offset, int32_t value)
{ std::memcpy(bytes.data() + offset, &value, sizeof(value)); }

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    const std::vector<unsigned char> model = Read(argv[1]);
    const std::vector<unsigned char> prop = Read(argv[2]);
    std::vector<Mdl44IK::Chain> chains;
    assert(Mdl44IK::Parse(model.data(), model.size(), chains));
    assert(chains.size() == 4);
    assert(!std::strcmp(chains[0].name,"rhand") && !std::strcmp(chains[1].name,"lhand"));
    assert(!std::strcmp(chains[2].name,"rfoot") && !std::strcmp(chains[3].name,"lfoot"));
    assert(chains[2].links.size() == 3);
    assert(chains[2].links[0].bone == 18 && chains[2].links[2].bone == 20);

    StudioFormat::Header hdr;
    assert(StudioFormat::ReadHeader(model.data(), model.size(), sizeof(hdr), hdr));
    const size_t base = static_cast<size_t>(hdr.ikchainindex);
    const size_t links = base + StudioFormat::ReadI32(model.data(), base + 12);
    std::vector<unsigned char> bad = model;
    Put32(bad, offsetof(StudioFormat::Header, numikchains), -1);
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    bad = model; Put32(bad, offsetof(StudioFormat::Header, ikchainindex), 0x7fffffff);
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    bad = model; Put32(bad, base, 0x7fffffff);
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    bad = model; Put32(bad, base + 8, 0x7fffffff);
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    bad = model; Put32(bad, links, hdr.numbones);
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    bad = model; const float nan = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(bad.data() + links + 4, &nan, sizeof(nan));
    assert(!Mdl44IK::Parse(bad.data(), bad.size(), chains));
    assert(chains.size() == 4 && !std::strcmp(chains[2].name,"rfoot")); // failure is transactional
    assert(Mdl44IK::Parse(prop.data(), prop.size(), chains) && chains.empty());
    std::puts("MDL 44 IK chains: retail data and malformed inputs passed");
}
