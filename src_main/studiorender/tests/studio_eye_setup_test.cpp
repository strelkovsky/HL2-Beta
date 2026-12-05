#include "../studio_eye_setup.h"
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstring>
static float FASTCALL TestNormalize(Vector &v)
{
    const float length=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    const float inverse=1.0f/(length+FLT_EPSILON);
    v.x*=inverse; v.y*=inverse; v.z*=inverse; return length;
}
float (FASTCALL *pfVectorNormalize)(Vector &) = TestNormalize;
int main()
{
    StudioEyeInput eye={}; eye.bone[0][1]=-1; eye.bone[1][0]=1; eye.bone[2][2]=1;
    eye.bone[0][3]=1; eye.bone[1][3]=2; eye.bone[2][3]=3;
    eye.up[2]=1; eye.forward[0]=1; eye.radius=2; eye.irisScale=0.5f;
    eye.hasTarget=true; eye.target[0]=3; eye.target[1]=12; eye.target[2]=4;
    eye.viewRight[0]=1; eye.viewUp[2]=1;
    StudioEyelidInput lid={}; lid.radius=2; lid.up[2]=1; lid.upperLid=6; lid.lowerLid=7;
    for(int i=0;i<3;++i) { lid.upper[i]=i; lid.lower[i]=i+3; lid.upperTarget[i]=0.1f*(i+1); lid.lowerTarget[i]=-0.1f*(i+1); }
    float expected[8]={0.2f,0.3f,0.5f,0.1f,0.4f,0.5f,0,0}, actual[8];
    std::memcpy(actual,expected,sizeof(actual));
    StudioEyeOutput reference={}, result={}; assert(StudioEyeProjection::Compute(eye,reference));
    float up[3]={}, forward[3]={};
    for(int j=0;j<3;++j) for(int r=0;r<3;++r) { up[j]+=eye.bone[r][j]*reference.worldUp[r]; forward[j]+=eye.bone[r][j]*reference.worldForward[r]; }
    assert(StudioEyeEyelids::Compute(lid,up,forward,expected,8));
    assert(StudioEyeSetup::Compute(eye,&lid,actual,8,result));
    for(int i=0;i<8;++i) assert(std::fabs(actual[i]-expected[i])<0.00001f);
    for(int i=0;i<4;++i) assert(result.irisU[i]==reference.irisU[i] && result.irisV[i]==reference.irisV[i]);
    assert(StudioEyeSetup::Compute(eye,NULL,NULL,0,result));
    eye.up[2]=0; StudioEyeOutput unchanged=result;
    assert(!StudioEyeSetup::Compute(eye,&lid,actual,8,result));
    assert(result.origin[0]==unchanged.origin[0]);
}
