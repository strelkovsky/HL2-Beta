// Standalone bounds and layout tests for MDL 44 submodel vertex counts.
#include "../../public/studio.h"
#include <cassert>
#include <vector>

int main()
{
    const size_t bodyAt=16, modelAt=32, modelSize=148;
    std::vector<unsigned char> data(modelAt+2*modelSize,0);
    StudioFormat::Header header={};
    header.length=static_cast<int32_t>(data.size());
    header.numbodyparts=1; header.bodypartindex=static_cast<int32_t>(bodyAt);
    StudioFormat::bodypart_t part={0,2,1,static_cast<int32_t>(modelAt-bodyAt)};
    std::memcpy(data.data()+bodyAt,&part,sizeof(part));
    int32_t first=12, second=34;
    std::memcpy(data.data()+modelAt+80,&first,sizeof(first));
    std::memcpy(data.data()+modelAt+modelSize+80,&second,sizeof(second));
    int64_t count=-1;
    assert(StudioFormat::VertexCount(data.data(),data.size(),header,count) && count==46);
    assert(!StudioFormat::VertexCount(data.data(),data.size()-1,header,count) && count==46);
    StudioFormat::Header invalid=header;
    invalid.bodypartindex=invalid.length-8;
    assert(!StudioFormat::VertexCount(data.data(),data.size(),invalid,count) && count==46);
    invalid=header; invalid.numbodyparts=-1;
    assert(!StudioFormat::VertexCount(data.data(),data.size(),invalid,count) && count==46);
    part.modelOffset=INT32_MAX; std::memcpy(data.data()+bodyAt,&part,sizeof(part));
    assert(!StudioFormat::VertexCount(data.data(),data.size(),header,count) && count==46);
    part.modelOffset=static_cast<int32_t>(modelAt-bodyAt); part.modelCount=3;
    std::memcpy(data.data()+bodyAt,&part,sizeof(part));
    assert(!StudioFormat::VertexCount(data.data(),data.size(),header,count) && count==46);
    part.modelCount=2; std::memcpy(data.data()+bodyAt,&part,sizeof(part));
    second=-1; std::memcpy(data.data()+modelAt+modelSize+80,&second,sizeof(second));
    assert(!StudioFormat::VertexCount(data.data(),data.size(),header,count) && count==46);
    header.numbodyparts=0;
    assert(StudioFormat::VertexCount(data.data(),data.size(),header,count) && count==0);
}
