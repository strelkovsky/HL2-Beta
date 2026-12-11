#ifndef CLIENT_HDR_EXPOSURE_H
#define CLIENT_HDR_EXPOSURE_H
#include <math.h>
#include <stdlib.h>

// Histogram and adaptation calculations follow SE2007's 16-bin algorithm.
namespace HDRExposure
{
 enum { BIN_COUNT = 16 };
 inline float Boundary(int i) { return powf((float)i / BIN_COUNT, 1.5f); }
 inline float Clamp(float x,float lo,float hi) { return x<lo?lo:x>hi?hi:x; }
 inline float BrightPercentile(const unsigned int bins[BIN_COUNT], float percent, float snapTarget)
 {
  unsigned long long total=0; for(int i=0;i<BIN_COUNT;++i) total+=bins[i];
  if(!total) return -1.0f;
  float remaining=Clamp(percent,0.0f,100.0f)*0.01f;
  for(int i=BIN_COUNT-1;i>=0;--i)
  {
   float fraction=(float)((double)bins[i]/(double)total);
   float low=Boundary(i), high=Boundary(i+1);
   if(fraction>0.0f && fraction>=remaining)
   {
    if(snapTarget>=low && snapTarget<=high) return snapTarget;
    return Clamp(high-(high-low)*(remaining/fraction),low,high);
   }
   remaining-=fraction;
  }
  return 0.0f;
 }
 inline float TargetScale(const unsigned int bins[BIN_COUNT],float previous,float minimum,float maximum)
 {
  if(minimum>maximum) maximum=minimum;
  float bright=BrightPercentile(bins,2.0f,0.6f);
  if(bright<0.0f) return Clamp(previous,minimum,maximum);
  bright=bright>0.0001f?bright:0.0001f;
  float target=0.6f/bright;
  float median=BrightPercentile(bins,50.0f,-1.0f);
  if(median>0.0f && 0.03f/median>target) target=0.03f/median;
  return Clamp(target*previous,minimum,maximum);
 }
 class GoalAverage
 {
  float m_values[10]; int m_count;
 public:
  GoalAverage():m_count(0) {}
  void Reset() { m_count=0; }
  float Add(float value)
  {
   if(m_count<10) m_values[m_count++]=value;
   else { for(int i=0;i<9;++i) m_values[i]=m_values[i+1]; m_values[9]=value; }
   if(m_count<10) return value;
   float total=0.0f, weights=0.0f;
   for(int i=0;i<10;++i) { float weight=(float)abs(i-5)*0.2f; total+=weight*m_values[i]; weights+=weight; }
   return total/weights;
  }
 };
 inline float Adapt(float current,float target,float elapsed,float rate,float accelerate)
 {
  if(elapsed<=0.0f) return current;
  if(rate==0.0f) return target;
  rate*=2.0f;
  if(target<current) rate*=Clamp(1.0f+(accelerate-1.0f)*(current-target)/1.5f,1.0f,accelerate);
  float alpha=Clamp(rate*elapsed,0.0f,1.0f/64.0f);
  return current+(target-current)*alpha;
 }
}
#endif
