#include "../studio_eye_projection_impl.h"
#include <cassert>
#include <cfloat>
#include <cmath>
static float FASTCALL TestNormalize(Vector &v)
{
    const float length=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    const float inverse=1.0f/(length+FLT_EPSILON);
    v.x*=inverse;v.y*=inverse;v.z*=inverse;return length;
}
float (FASTCALL *pfVectorNormalize)(Vector &) = TestNormalize;
int main()
{
    StudioEyeInput eye={}; eye.bone[0][0]=eye.bone[1][1]=eye.bone[2][2]=1;
    eye.bone[0][3]=1;eye.bone[1][3]=2;eye.bone[2][3]=3;
    eye.up[2]=1;eye.forward[0]=-1;eye.radius=2;eye.irisScale=0.5f;
    eye.hasTarget=true;eye.target[0]=11;eye.target[1]=2;eye.target[2]=3;
    eye.viewRight[0]=1;eye.viewUp[2]=1;
    StudioEyeOutput out={};assert(StudioEyeProjection::Compute(eye,out));
    assert(std::fabs(out.origin[0]-1)<0.00001f && std::fabs(out.origin[1]-2)<0.00001f && std::fabs(out.origin[2]-3)<0.00001f);
    assert(out.glintValid && std::fabs(out.irisU[1]-0.5f)<0.00001f && std::fabs(out.irisV[2]+0.5f)<0.00001f);
    float centerU=out.irisU[3],centerV=out.irisV[3];
    for(int i=0;i<3;++i) { centerU+=out.irisU[i]*out.origin[i];centerV+=out.irisV[i]*out.origin[i]; }
    assert(std::fabs(centerU-0.5f)<0.00001f && std::fabs(centerV-0.5f)<0.00001f);
    eye.radius=0;assert(StudioEyeProjection::Compute(eye,out) && !out.glintValid);
    eye.up[2]=0;StudioEyeOutput unchanged=out;assert(!StudioEyeProjection::Compute(eye,out));
    assert(out.origin[0]==unchanged.origin[0]);
}
