#include "../studio44_eye_glint.h"
#include <cassert>
#include <cmath>
#include <limits>

int main()
{
    const float origin[3]={10,20,30}, right[3]={1,0,0}, up[3]={0,0,1};
    float u[4],v[4];
    assert(Studio44EyeGlint::Project(origin,2,right,up,u,v));
    assert(u[0]==0.25f && u[3]==-2.0f && v[2]==0.25f && v[3]==-7.0f);
    assert(std::fabs(origin[0]*u[0]+origin[1]*u[1]+origin[2]*u[2]+u[3]-0.5f)<0.00001f);
    assert(!Studio44EyeGlint::Project(origin,0,right,up,u,v));
    assert(!Studio44EyeGlint::Project(origin,std::numeric_limits<float>::quiet_NaN(),right,up,u,v));
    const float invalid[3]={std::numeric_limits<float>::infinity(),0,0};
    assert(!Studio44EyeGlint::Project(origin,1,invalid,up,u,v));
}
