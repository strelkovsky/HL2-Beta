// Validate v44 controller lookup and SE2007 value conversion.
#include "../../game_shared/studio44_controller.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>
struct MockInfo
{
    StudioFormat::Header header;
    std::vector<StudioFormat::bonecontroller_t> controllers;
    bool GetStudioHeader(const model_t *, StudioFormat::Header &out) const { out=header; return true; }
    bool BoneController(const model_t *, int index, StudioFormat::bonecontroller_t &out) const
    { if(index<0 || static_cast<size_t>(index)>=controllers.size()) return false; out=controllers[index]; return true; }
};
static bool Near(float a,float b) { return std::fabs(a-b)<0.0001f; }
int main(int argc,char **argv)
{
    MockInfo info={}; info.header.length=128; info.header.bonecontrollerindex=16; info.header.numbonecontrollers=2;
    StudioFormat::bonecontroller_t a={},b={}; a.inputfield=1; a.type=0x20; a.start=0; a.end=360;
    b.inputfield=0; b.type=2; b.start=-1024; b.end=128;
    info.controllers.push_back(a); info.controllers.push_back(b);
    const model_t *model=reinterpret_cast<const model_t *>(1);
    StudioFormat::bonecontroller_t found={};
    assert(Studio44Controller::Find(&info,model,0,found)==Studio44Controller::Found && found.inputfield==0 && found.type==2);
    assert(Studio44Controller::Find(&info,model,1,found)==Studio44Controller::Found && found.inputfield==1);
    assert(Studio44Controller::Find(&info,model,3,found)==Studio44Controller::NotFound);
    assert(Studio44Controller::Find(&info,model,-1,found)==Studio44Controller::Invalid);
    info.header.bonecontrollerindex=100;
    assert(Studio44Controller::Find(&info,model,0,found)==Studio44Controller::Invalid);
    float encoded=-1,value=-1,decoded=-1;
    assert(Studio44Controller::Encode(a,450,encoded,value) && Near(encoded,0.25f) && Near(value,90));
    assert(Studio44Controller::Decode(a,encoded,decoded) && Near(decoded,90));
    assert(Studio44Controller::Encode(a,-360,encoded,value) && Near(encoded,1) && Near(value,360));
    assert(Studio44Controller::Encode(a,360,encoded,value) && Near(encoded,1) && Near(value,360));
    assert(Studio44Controller::Encode(b,0,encoded,value) && Near(encoded,1024.0f/1152.0f) && Near(value,0));
    assert(Studio44Controller::Decode(b,encoded,decoded) && Near(decoded,0));
    assert(Studio44Controller::Encode(b,1000,encoded,value) && Near(encoded,1) && Near(value,128));
    StudioFormat::bonecontroller_t shortAngle=a; shortAngle.start=-45; shortAngle.end=45;
    assert(Studio44Controller::Encode(shortAngle,350,encoded,value) && Near(value,-10));
    StudioFormat::bonecontroller_t reversed=a; reversed.start=90; reversed.end=-90;
    assert(Studio44Controller::Encode(reversed,45,encoded,value) && Near(encoded,0.75f) && Near(value,45));
    assert(Studio44Controller::Decode(reversed,encoded,decoded) && Near(decoded,-45));
    StudioFormat::bonecontroller_t invalid=a; invalid.end=invalid.start; encoded=7; value=8;
    assert(!Studio44Controller::Encode(invalid,5,encoded,value) && encoded==7 && value==8);
    assert(!Studio44Controller::Encode(a,std::numeric_limits<float>::quiet_NaN(),encoded,value) && encoded==7 && value==8);
    assert(!Studio44Controller::Decode(a,std::numeric_limits<float>::infinity(),decoded));
    if(argc==2)
    {
        std::ifstream in(argv[1],std::ios::binary);
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        StudioFormat::Header header={}; StudioFormat::bonecontroller_t scanner={};
        assert(StudioFormat::ReadHeader(data.data(),data.size(),sizeof(header),header));
        assert(StudioFormat::BoneController(data.data(),data.size(),header,0,scanner));
        assert(scanner.inputfield==0 && Studio44Controller::Encode(scanner,450,encoded,value) && Near(value,90));
        std::puts("retail scanner controller: 450 -> 90 degrees, encoded 0.25");
    }
}
