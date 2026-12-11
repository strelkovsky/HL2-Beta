#ifndef C_HDR_AUTOEXPOSURE_H
#define C_HDR_AUTOEXPOSURE_H
struct HDRTonemapSettings
{
 bool useMin,useMax,useBloom,useManual;
 float minimum,maximum,bloom,bloomMinimum,manualScale,rate;
 HDRTonemapSettings():useMin(false),useMax(false),useBloom(false),useManual(false),
  minimum(0),maximum(0),bloom(0),bloomMinimum(0),manualScale(1),rate(-1) {}
};
void HDRExposure_SetController(const HDRTonemapSettings &settings);
void HDRExposure_ClearController();
float HDRExposure_GetMapBloomScale();
void HDRExposure_Update();
void HDRExposure_Reset();
void HDRExposure_Shutdown();
#endif
