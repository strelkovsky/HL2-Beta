#include "../hdr_exposure.h"
#include <cassert>
#include <cmath>
int main() {
 unsigned int bins[16]={}; assert(HDRExposure::TargetScale(bins,1,0.5f,2)==1);
 bins[15]=100; float bright=HDRExposure::TargetScale(bins,1,0.5f,2); assert(bright>=0.5f && bright<0.7f);
 bins[15]=0;bins[0]=100;float dark=HDRExposure::TargetScale(bins,1,0.5f,2);assert(dark==2.0f);
 assert(HDRExposure::Adapt(1.0f,2.0f,0,1,3)==1.0f);
 assert(HDRExposure::Adapt(1.0f,2.0f,0.016f,0,3)==2.0f);
 HDRExposure::GoalAverage average; for(int i=0;i<20;++i) assert(fabs(average.Add(0.75f)-0.75f)<0.0001f);
 average.Reset(); assert(average.Add(1.25f)==1.25f);
 float a=HDRExposure::Adapt(1.0f,2.0f,0.016f,1,3); assert(a>1 && a<=1.015625f);
 float b=HDRExposure::Adapt(1.0f,0.5f,0.016f,1,3); assert(b<1 && b>=0.984375f);
}
