// Standalone validation of retail MDL 44 attachment-local matrices.
#include "../../public/studio.h"
#include <cassert>
#include <limits>
#include <vector>
int main()
{
    const size_t start=16, stride=92;
    std::vector<unsigned char> bytes(start+2*stride+32,0);
    StudioFormat::Header hdr={}; hdr.length=static_cast<int32_t>(bytes.size());
    hdr.numlocalattachments=2; hdr.localattachmentindex=static_cast<int32_t>(start);
    const size_t names=start+2*stride;
    const int32_t firstOffset=static_cast<int32_t>(names-start), secondOffset=static_cast<int32_t>(names+8-(start+stride));
    std::memcpy(bytes.data()+start,&firstOffset,sizeof(firstOffset));
    std::memcpy(bytes.data()+start+stride,&secondOffset,sizeof(secondOffset));
    std::memcpy(bytes.data()+names,"muzzle1",8); std::memcpy(bytes.data()+names+8,"muzzle2",8);
    const char *name=NULL;
    assert(StudioFormat::AttachmentName(bytes.data(),bytes.size(),hdr,0,name) && !std::strcmp(name,"muzzle1"));
    int matches[2]={-1,-1};
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,"muzzle",matches,2)==2 && matches[0]==0 && matches[1]==1);
    matches[1]=-1;
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,"muzzle",matches,1)==2 && matches[1]==-1);
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,"Muzzle",NULL,0)==0);
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,"muzzle",NULL,0)==2);
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,NULL,NULL,0)==0);
    const int32_t badOffset=INT32_MAX; std::memcpy(bytes.data()+start,&badOffset,sizeof(badOffset));
    assert(!StudioFormat::AttachmentName(bytes.data(),bytes.size(),hdr,0,name));
    assert(StudioFormat::MatchingAttachments(bytes.data(),bytes.size(),hdr,"muzzle",matches,2)==1 && matches[0]==1);
    std::memcpy(bytes.data()+start,&firstOffset,sizeof(firstOffset));
    float matrix[12]={1,0,0,11, 0,1,0,22, 0,0,1,33};
    std::memcpy(bytes.data()+start+stride+12,matrix,sizeof(matrix));
    float out[12]={};
    assert(StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,out));
    assert(std::memcmp(out,matrix,sizeof(out))==0);
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,-1,out));
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,2,out));
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size()-1,hdr,1,out));
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,NULL));
    StudioFormat::Header bad=hdr; bad.localattachmentindex=hdr.length-10;
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),bad,1,out));
    bad=hdr; bad.numlocalattachments=-1;
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),bad,0,out));
    float nan=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(bytes.data()+start+stride+12,&nan,sizeof(nan));
    assert(!StudioFormat::AttachmentLocalTransform(bytes.data(),bytes.size(),hdr,1,out));
    assert(std::memcmp(out,matrix,sizeof(out))==0);
}
