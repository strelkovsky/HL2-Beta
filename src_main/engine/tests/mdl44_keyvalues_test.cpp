// mdl44_keyvalues_test <retail model with prop_data>
#include "../studio_model_buffer.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    StudioModelBuffer model;
    assert(model.Assign(bytes.data(), bytes.size()));
    const Studio44::studiohdr_t *header = model.Header();
    const char *text = header->KeyValueText(model.Size());
    assert(text && std::strstr(text, "prop_data"));
    assert(reinterpret_cast<const unsigned char *>(text) == model.Data() + header->keyvalueindex);
    assert(!header->KeyValueText(model.Size()-1));

    // Work on a private copy of the validated model to test malformed offsets.
    Studio44::studiohdr_t *mutableHeader = const_cast<Studio44::studiohdr_t *>(header);
    const int32_t offset = mutableHeader->keyvalueindex, length = mutableHeader->keyvaluesize;
    mutableHeader->keyvalueindex = -1; assert(!header->KeyValueText(model.Size()));
    mutableHeader->keyvalueindex = mutableHeader->length; assert(!header->KeyValueText(model.Size()));
    mutableHeader->keyvalueindex = offset;
    mutableHeader->keyvaluesize = 0; assert(!header->KeyValueText(model.Size()));
    mutableHeader->keyvaluesize = 1; assert(!header->KeyValueText(model.Size()));
    mutableHeader->keyvaluesize = mutableHeader->length; assert(!header->KeyValueText(model.Size()));
    mutableHeader->keyvaluesize = length;
    assert(header->KeyValueText(model.Size()) == text);
    std::printf("retail prop_data resolved in native model buffer; invalid blocks rejected\n");
}
