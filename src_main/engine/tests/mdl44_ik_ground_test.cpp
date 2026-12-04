#include "../mdl44_ik_ground.h"
#include <cassert>
#include <cstdio>

static Mdl44Binding::Matrix Matrix(float x,float y,float z)
{
    Mdl44Binding::Matrix m={}; m.m[0][0]=m.m[1][1]=m.m[2][2]=1;
    m.m[0][3]=x; m.m[1][3]=y; m.m[2][3]=z; return m;
}
int main()
{
    Mdl44IK::Target target={}; target.type=Mdl44IK::Ground; target.height=20; target.radius=2;
    target.error.position[2]=2; target.error.rotation[3]=1;
    Mdl44IK::GroundProbe probe;
    assert(Mdl44IK::BuildGroundProbe(Matrix(0,0,0),Matrix(1,2,5),target,probe));
    assert(probe.start.x==1 && probe.start.y==2 && probe.start.z==20);
    assert(probe.end.z==-20 && probe.radius==2);
    // Render interpolation changes the offset's reference frame, not the
    // physics position to which the trace is anchored.
    Mdl44IK::GroundProbe shifted; const Mdl44IK::Point absolute={4,5,6};
    assert(Mdl44IK::BuildGroundProbe(Matrix(1,2,3),Matrix(2,4,8),target,shifted,&absolute));
    assert(shifted.start.x==5 && shifted.start.y==7 && shifted.start.z==26);
    assert(shifted.end.x==5 && shifted.end.y==7 && shifted.end.z==-14);
    Mdl44Binding::Matrix result={};
    assert(Mdl44IK::GroundFootTarget(probe,{1,2,0},{0,0,1},true,result));
    assert(std::fabs(result.m[2][3]-2)<0.0001f);
    const Mdl44Binding::Matrix saved=result;
    assert(Mdl44IK::GroundFootTarget(probe,{1,2,0},{0,0,1},false,result));
    assert(std::memcmp(&saved,&result,sizeof(result))==0);
    assert(!Mdl44IK::GroundFootTarget(probe,{1,2,0},{0,0,-1},true,result));
    assert(Mdl44IK::GroundFootTarget(probe,{1,2,0},{0.6f,0,0.8f},true,result));
    assert(std::isfinite(result.m[2][3]));
    target.height=0; assert(!Mdl44IK::BuildGroundProbe(Matrix(0,0,0),Matrix(1,2,5),target,probe));
    std::puts("MDL 44 ground IK geometry: flat, slope and invalid contacts passed");
}
