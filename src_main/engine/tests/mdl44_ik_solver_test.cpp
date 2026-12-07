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
    // Both model formats use the same planar joint solver, while retaining
    // their distinct projection policies.
    const float endpoint[3]={1,0,0}, upHint[3]={0,1,0}, downHint[3]={0,-1,0};
    float joint[3]={9,9,9};
    assert(StudioBoneIK::SolveJointArrays(1,1,endpoint,upHint,joint));
    assert(std::fabs(joint[0]-.5f)<.0001f && joint[1]>.86f);
    assert(StudioBoneIK::SolveJointArrays(1,1,endpoint,downHint,joint) && joint[1]<-.86f);
    const float collinear[3]={2,0,0}; joint[0]=joint[1]=joint[2]=9;
    assert(!StudioBoneIK::SolveJointArrays(1,1,endpoint,collinear,joint));
    assert(joint[0]==9 && joint[1]==9 && joint[2]==9);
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
    // A chain-specified bend direction solves a straight limb and selects
    // opposite knee sides without changing the end target.
    const Mdl44IK::Point kneePosition={1,0,0}, up={0,1,0}, down={0,-1,0};
    std::vector<Mdl44Binding::Matrix> positive=original,negative=original;
    assert(Mdl44IK::SolveTwoBone(0,1,2,target,positive,&kneePosition,&up));
    assert(Mdl44IK::SolveTwoBone(0,1,2,target,negative,&kneePosition,&down));
    assert(Mdl44IK::Column(positive[1],3).y>0 && Mdl44IK::Column(negative[1],3).y<0);
    assert(Distance(Mdl44IK::Column(positive[2],3),target)<.0001f);
    assert(Distance(Mdl44IK::Column(negative[2],3),target)<.0001f);
    Mdl44Binding::Matrix rotated=Matrix(0,0,0);
    rotated.m[0][0]=0; rotated.m[0][1]=-1; rotated.m[1][0]=1; rotated.m[1][1]=0;
    float local[3]={1,0,0}; Mdl44IK::Point rotatedDirection=Mdl44IK::RotateDirection(rotated,local);
    assert(std::fabs(rotatedDirection.x)<.0001f && std::fabs(rotatedDirection.y-1)<.0001f);
    const Mdl44IK::Point zero={0,0,0}; positive=original;
    assert(!Mdl44IK::SolveTwoBone(0,1,2,target,positive,&kneePosition,&zero));
    assert(std::memcmp(positive.data(),original.data(),positive.size()*sizeof(positive[0]))==0);
    bones=saved; const Mdl44IK::Point farTarget={100,0,0};
    assert(Mdl44IK::SolveTwoBone(0,1,2,farTarget,bones));
    const float extent=Distance(Mdl44IK::Column(bones[0],3),Mdl44IK::Column(bones[2],3));
    assert(extent<(l1+l2) && extent>(l1+l2)*0.999f);
    std::puts("MDL 44 two-bone IK solver: reachable, clamped and degenerate cases passed");
}
