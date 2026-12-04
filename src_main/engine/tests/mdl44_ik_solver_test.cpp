#include "../mdl44_ik_solver.h"
#include <cassert>
#include <cstdio>

static Mdl44Binding::Matrix Matrix(float x,float y,float z)
{
    Mdl44Binding::Matrix m={};
    m.m[0][0]=m.m[1][1]=m.m[2][2]=1;
    m.m[0][3]=x; m.m[1][3]=y; m.m[2][3]=z; return m;
}
static float Distance(Mdl44IK::Point a,Mdl44IK::Point b)
{ Mdl44IK::Point d=Mdl44IK::Sub(a,b); return std::sqrt(Mdl44IK::Dot(d,d)); }
int main()
{
    std::vector<Mdl44Binding::Matrix> bones;
    bones.push_back(Matrix(0,0,0)); bones.push_back(Matrix(1,1,0)); bones.push_back(Matrix(2,0,0));
    const float l1=Distance(Mdl44IK::Column(bones[0],3),Mdl44IK::Column(bones[1],3));
    const float l2=Distance(Mdl44IK::Column(bones[1],3),Mdl44IK::Column(bones[2],3));
    const Mdl44IK::Point target={1.5f,0.2f,0};
    assert(Mdl44IK::SolveTwoBone(0,1,2,target,bones));
    assert(Distance(Mdl44IK::Column(bones[2],3),target)<0.0001f);
    assert(std::fabs(Distance(Mdl44IK::Column(bones[0],3),Mdl44IK::Column(bones[1],3))-l1)<0.0001f);
    assert(std::fabs(Distance(Mdl44IK::Column(bones[1],3),Mdl44IK::Column(bones[2],3))-l2)<0.0001f);
    const std::vector<Mdl44Binding::Matrix> saved=bones;
    assert(!Mdl44IK::SolveTwoBone(0,1,5,target,bones));
    assert(std::memcmp(bones.data(),saved.data(),bones.size()*sizeof(bones[0]))==0);
    std::vector<Mdl44Binding::Matrix> straight;
    straight.push_back(Matrix(0,0,0)); straight.push_back(Matrix(1,0,0)); straight.push_back(Matrix(2,0,0));
    const std::vector<Mdl44Binding::Matrix> original=straight;
    assert(!Mdl44IK::SolveTwoBone(0,1,2,target,straight));
    assert(std::memcmp(straight.data(),original.data(),straight.size()*sizeof(straight[0]))==0);
    bones=saved; const Mdl44IK::Point farTarget={100,0,0};
    assert(Mdl44IK::SolveTwoBone(0,1,2,farTarget,bones));
    const float extent=Distance(Mdl44IK::Column(bones[0],3),Mdl44IK::Column(bones[2],3));
    assert(extent<(l1+l2) && extent>(l1+l2)*0.999f);
    std::puts("MDL 44 two-bone IK solver: reachable, clamped and degenerate cases passed");
}
