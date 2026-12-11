#include "../../public/studio.h"
#include <cassert>
#include <cstring>
#include <vector>

int main()
{
    std::vector<unsigned char> data(1024, 0);
    StudioFormat::Header header = {};
    header.length = static_cast<int>(data.size());
    header.numlocalseq = 1;
    header.localseqindex = 500;
    int offset = 212;
    std::memcpy(data.data() + header.localseqindex + 4, &offset, sizeof(offset));
    const char *label = NULL;
    assert(StudioFormat::LocalSequenceString(data.data(), data.size(), header, 0, false, label));
    assert(label && !*label);
    offset = 9999;
    std::memcpy(data.data() + header.localseqindex + 4, &offset, sizeof(offset));
    assert(!StudioFormat::LocalSequenceString(data.data(), data.size(), header, 0, false, label));
    return 0;
}
