// Validate copying MDL 44 local poses to the server's contiguous arrays.
#include "../mdl44_binding.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <vector>
int main()
{
    std::vector<Mdl44Animation::LocalPose> poses(2);
    poses[0].position[0]=1; poses[0].position[1]=2; poses[0].position[2]=3;
    poses[0].rotation[0]=0; poses[0].rotation[1]=0; poses[0].rotation[2]=0; poses[0].rotation[3]=2;
    poses[1].position[0]=4; poses[1].position[1]=5; poses[1].position[2]=6;
    poses[1].rotation[0]=0; poses[1].rotation[1]=2; poses[1].rotation[2]=0; poses[1].rotation[3]=2;
    float positions[6]={}, rotations[8]={}; unsigned int count=99;
    assert(!Mdl44Binding::CopyLocalPoses(poses,positions,rotations,1,count) && count==99);
    assert(!Mdl44Binding::CopyLocalPoses(poses,NULL,rotations,2,count) && count==99);
    assert(Mdl44Binding::CopyLocalPoses(poses,positions,rotations,2,count) && count==2);
    assert(positions[0]==1 && positions[3]==4 && rotations[3]==1);
    assert(std::fabs(rotations[5]-0.70710678f)<0.00001f && std::fabs(rotations[7]-0.70710678f)<0.00001f);
    Mdl44Binding::Matrix expected;
    assert(Mdl44Binding::LocalMatrix(poses[1],expected));
    Mdl44Animation::LocalPose copied={};
    std::memcpy(copied.position,positions+3,sizeof(copied.position));
    std::memcpy(copied.rotation,rotations+4,sizeof(copied.rotation));
    Mdl44Binding::Matrix actual; assert(Mdl44Binding::LocalMatrix(copied,actual));
    for(int r=0;r<3;++r) for(int c=0;c<4;++c) assert(std::fabs(expected.m[r][c]-actual.m[r][c])<0.00001f);
    poses[1].rotation[0]=std::numeric_limits<float>::quiet_NaN();
    positions[0]=42; rotations[0]=43; count=99;
    assert(!Mdl44Binding::CopyLocalPoses(poses,positions,rotations,2,count));
    assert(positions[0]==42 && rotations[0]==43 && count==99);
    poses[1].rotation[0]=0; poses[1].rotation[1]=0; poses[1].rotation[2]=0; poses[1].rotation[3]=0;
    assert(!Mdl44Binding::CopyLocalPoses(poses,positions,rotations,2,count));
}
