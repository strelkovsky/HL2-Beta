#include "../studio_mouth_lighting.h"
#include <cassert>
int main()
{
    StudioMouthInput input={};
    input.bone[0][1]=-1;input.bone[1][0]=1;input.bone[2][2]=1;
    input.bone[0][3]=100;input.bone[1][3]=200;input.forward[0]=1;
    input.flexWeight=0.25f;StudioMouthOutput result;
    StudioMouthLighting::Compute(input,result);
    assert(result.forward[0]==0 && result.forward[1]==-1 && result.forward[2]==0 && result.illumination==0.25f);
    input.flexWeight=-2;StudioMouthLighting::Compute(input,result);assert(result.illumination==0);
    input.flexWeight=2;StudioMouthLighting::Compute(input,result);assert(result.illumination==1);
}
