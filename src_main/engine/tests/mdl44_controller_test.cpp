// Standalone validation of MDL 44 attachment and controller metadata.
#include "../../public/studio.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
int main(int argc, char **argv)
{
    const size_t start=16;
    std::vector<unsigned char> bytes(start+2*sizeof(StudioFormat::bonecontroller_t),0);
    StudioFormat::Header hdr={}; hdr.length=static_cast<int32_t>(bytes.size());
    hdr.numbonecontrollers=2; hdr.bonecontrollerindex=static_cast<int32_t>(start);
    StudioFormat::bonecontroller_t input={}; input.bone=3; input.type=0x40020; input.end=360.0f;
    std::memcpy(bytes.data()+start+sizeof(input),&input,sizeof(input));
    StudioFormat::bonecontroller_t out={};
    assert(StudioFormat::BoneController(bytes.data(),bytes.size(),hdr,1,out));
    assert(out.bone==3 && out.type==0x40020 && out.end==360.0f);
    assert((out.type & (0x08 | 0x10 | 0x20)) != 0);
    assert(!StudioFormat::BoneController(bytes.data(),bytes.size(),hdr,-1,out));
    assert(!StudioFormat::BoneController(bytes.data(),bytes.size(),hdr,2,out));
    assert(!StudioFormat::BoneController(bytes.data(),bytes.size()-1,hdr,1,out));
    StudioFormat::Header bad=hdr; bad.bonecontrollerindex=hdr.length-10;
    assert(!StudioFormat::BoneController(bytes.data(),bytes.size(),bad,1,out));
    bad=hdr; bad.numbonecontrollers=-1;
    assert(!StudioFormat::BoneController(bytes.data(),bytes.size(),bad,0,out));
    assert(out.bone==3 && out.type==0x40020);
    hdr.numlocalattachments=1; hdr.localattachmentindex=16;
    assert(StudioFormat::AttachmentTableValid(hdr));
    hdr.numlocalattachments=2; assert(!StudioFormat::AttachmentTableValid(hdr));
    hdr.numlocalattachments=-1; assert(!StudioFormat::AttachmentTableValid(hdr));
    hdr.numlocalattachments=0; hdr.localattachmentindex=0;
    assert(StudioFormat::AttachmentTableValid(hdr));
    hdr.localattachmentindex=-1; assert(!StudioFormat::AttachmentTableValid(hdr));
    if (argc==2)
    {
        std::ifstream in(argv[1],std::ios::binary);
        std::vector<unsigned char> model((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        StudioFormat::Header scanner={};
        assert(StudioFormat::ReadHeader(model.data(),model.size(),sizeof(scanner),scanner));
        assert(scanner.numlocalattachments==2 && StudioFormat::AttachmentTableValid(scanner));
        assert(scanner.numbonecontrollers==1 && StudioFormat::BoneController(model.data(),model.size(),scanner,0,out));
        assert(out.bone==0 && out.type==0x40020 && out.start==0.0f && out.end==360.0f);
        std::puts("retail scanner: 2 attachments, 1 rotational controller");
    }
}
