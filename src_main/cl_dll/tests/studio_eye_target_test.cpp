#include "../studio_eye_target.h"
#include <cassert>
#include <cmath>
#include <cfloat>

static float FASTCALL TestNormalize(Vector &v)
{
    const float length=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    const float inverse=1.0f/(length+FLT_EPSILON);
    v.x*=inverse;v.y*=inverse;v.z*=inverse;return length;
}
float (FASTCALL *pfVectorNormalize)(Vector &) = TestNormalize;
void VectorTransform(const float *v,const matrix3x4_t &m,float *out)
{ for (int i=0;i<3;++i) out[i]=v[0]*m[i][0]+v[1]*m[i][1]+v[2]*m[i][2]+m[i][3]; }
void VectorITransform(const float *v,const matrix3x4_t &m,float *out)
{ for (int i=0;i<3;++i) out[i]=(v[0]-m[0][3])*m[0][i]+(v[1]-m[1][3])*m[1][i]+(v[2]-m[2][3])*m[2][i]; }
void AngleVectors(const QAngle &angles,Vector *forward)
{
    const float pitch=angles.x*3.14159265358979323846f/180.0f, yaw=angles.y*3.14159265358979323846f/180.0f;
    forward->Init(std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),-std::sin(pitch));
}
static bool Near(float a,float b) { return std::fabs(a-b)<0.001f; }
int main()
{
    matrix3x4_t m; for(int i=0;i<3;++i) for(int j=0;j<4;++j) m[i][j]=(i==j) ? 1.0f : 0.0f;
    Vector front=StudioEyeTarget::Adjust(Vector(10,0,0),m,0,0);
    assert(Near(front.x,10) && Near(front.y,0) && Near(front.z,0));
    Vector near=StudioEyeTarget::Adjust(Vector(1,0,0),m,0,0);
    assert(Near(near.x,6) && Near(near.y,0) && Near(near.z,0));
    Vector side=StudioEyeTarget::Adjust(Vector(6,10,0),m,0,0);
    const float distance=std::sqrt(136.0f);
    assert(Near(side.x/distance,0.866f) && Near(side.y/distance,std::sqrt(1-0.866f*0.866f)));
    Vector deflected=StudioEyeTarget::Adjust(Vector(10,0,0),m,0,10);
    assert(deflected.y>0 && deflected.x<10);
    m[0][3]=20; m[1][3]=5; m[2][3]=-2;
    Vector translated=StudioEyeTarget::Adjust(Vector(30,5,-2),m,0,0);
    assert(Near(translated.x,30) && Near(translated.y,5) && Near(translated.z,-2));
}
