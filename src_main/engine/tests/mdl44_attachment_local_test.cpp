// Standalone validation of retail MDL 44 attachment-local matrices.
#include "../../public/studio44.h"
#include <cassert>
#include <limits>
#include <vector>
int main()
{
    const size_t start=16, stride=92;
    std::vector<unsigned char> bytes(start+2*stride,0);
    Studio44::studiohdr_t hdr={}; hdr.length=static_cast<int32_t>(bytes.size());
    hdr.numlocalattachments=2; hdr.localattachmentindex=static_cast<int32_t>(start);
    float matrix[12]={1,0,0,11, 0,1,0,22, 0,0,1,33};
    std::memcpy(bytes.data()+start+stride+12,matrix,sizeof(matrix));
    float out[12]={};
    assert(Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,out));
    assert(std::memcmp(out,matrix,sizeof(out))==0);
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,-1,out));
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,2,out));
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size()-1,hdr,1,out));
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,NULL));
    Studio44::studiohdr_t bad=hdr; bad.localattachmentindex=hdr.length-10;
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),bad,1,out));
    bad=hdr; bad.numlocalattachments=-1;
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),bad,0,out));
    float nan=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(bytes.data()+start+stride+12,&nan,sizeof(nan));
    assert(!Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,out));
    assert(std::memcmp(out,matrix,sizeof(out))==0);
}
