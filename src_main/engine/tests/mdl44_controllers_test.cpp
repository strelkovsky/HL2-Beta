#include "../mdl44_controllers.h"
#include <cassert>
#include <cstring>
#include <cmath>
#include <limits>

static bool Near(float a, float b) { return std::fabs(a-b)<0.0001f; }
int main()
{
    StudioFormat::Header hdr={}; hdr.length=sizeof(hdr)+3*sizeof(StudioFormat::bonecontroller_t);
    hdr.bonecontrollerindex=sizeof(hdr); hdr.numbonecontrollers=3;
    std::vector<unsigned char> data(hdr.length);
    StudioFormat::bonecontroller_t c[3]={};
    c[0].bone=0; c[0].type=1; c[0].start=-10; c[0].end=10; c[0].inputfield=0;
    c[1].bone=0; c[1].type=16; c[1].start=0; c[1].end=90; c[1].inputfield=1;
    c[2].bone=0; c[2].type=32; c[2].start=0; c[2].end=90; c[2].inputfield=2;
    std::memcpy(&data[hdr.bonecontrollerindex],c,sizeof(c));
    std::vector<Mdl44Animation::LocalPose> pose(1); pose[0]={}; pose[0].rotation[3]=1;
    const float values[]={2,1,1,0};
    assert(Mdl44Controllers::Apply(data.data(),data.size(),hdr,values,4,pose));
    assert(Near(pose[0].position[0],10));
    // Z adjustment multiplies the preceding Y rotation, not vice versa.
    assert(Near(pose[0].rotation[0],-0.5f)); assert(Near(pose[0].rotation[1],0.5f));
    assert(Near(pose[0].rotation[2],0.5f)); assert(Near(pose[0].rotation[3],0.5f));
    std::vector<Mdl44Animation::LocalPose> unchanged=pose;
    c[1].bone=7; std::memcpy(&data[hdr.bonecontrollerindex],c,sizeof(c));
    assert(!Mdl44Controllers::Apply(data.data(),data.size(),hdr,values,4,pose));
    assert(!std::memcmp(&pose[0],&unchanged[0],sizeof(pose[0])));
    c[1].bone=0; c[0].inputfield=4; std::memcpy(&data[hdr.bonecontrollerindex],c,sizeof(c));
    pose[0]={}; pose[0].rotation[3]=1;
    assert(Mdl44Controllers::Apply(data.data(),data.size(),hdr,values,4,pose));
    assert(Near(pose[0].position[0],0));
    assert(!Mdl44Controllers::Apply(data.data(),data.size()-1,hdr,values,4,pose));
    return 0;
}
