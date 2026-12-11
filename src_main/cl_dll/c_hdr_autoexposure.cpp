#include "cbase.h"
#include "cdll_client_int.h"
#include "c_hdr_autoexposure.h"
#include "hdr_exposure.h"
#include "rendertexture.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialocclusionquery.h"

static HDRTonemapSettings g_tonemapSettings;
static bool g_tonemapControllerActive=false;
static float g_mapBloomScale=1.0f;
void HDRExposure_SetController(const HDRTonemapSettings &settings) { g_tonemapSettings=settings; g_tonemapControllerActive=true; }
void HDRExposure_ClearController() { g_tonemapSettings=HDRTonemapSettings(); g_tonemapControllerActive=false; g_mapBloomScale=1.0f; }
float HDRExposure_GetMapBloomScale() { return g_tonemapControllerActive && g_tonemapSettings.useBloom ? g_mapBloomScale : -1.0f; }

static ConVar mat_dynamic_tonemapping("mat_dynamic_tonemapping","1",FCVAR_CHEAT);
static ConVar mat_autoexposure_min("mat_autoexposure_min","0.5");
static ConVar mat_autoexposure_max("mat_autoexposure_max","2");
static ConVar mat_hdr_manual_tonemap_rate("mat_hdr_manual_tonemap_rate","1.0");
static ConVar mat_accelerate_adjust_exposure_down("mat_accelerate_adjust_exposure_down","3.0",FCVAR_CHEAT);
static ConVar mat_force_tonemap_scale("mat_force_tonemap_scale","0",FCVAR_CHEAT);
static ConVar mat_debug_autoexposure("mat_debug_autoexposure","0",FCVAR_CHEAT);

class CHDRAutoExposure
{
 struct Bin { MaterialOcclusionQueryHandle_t handle; int count, frame; bool pending,valid; Bin():handle(0),count(0),frame(0),pending(false),valid(false) {} };
 Bin m_bins[HDRExposure::BIN_COUNT];
 IMaterial *m_material;
 float m_scale;
 HDRExposure::GoalAverage m_goalAverage;
 int m_frame;
 bool m_unavailable, m_wasManual;
 IMaterialOcclusionQuery *Manager() { return materials ? (IMaterialOcclusionQuery *)materials->QueryInterface(MATERIAL_OCCLUSION_QUERY_INTERFACE_VERSION) : NULL; }
public:
 CHDRAutoExposure():m_material(NULL),m_scale(1.0f),m_frame(0),m_unavailable(false),m_wasManual(false) {}
 void Reset()
 {
  IMaterialOcclusionQuery *manager=Manager();
  for(int i=0;i<HDRExposure::BIN_COUNT;++i) { if(manager && m_bins[i].handle) manager->Destroy(m_bins[i].handle); m_bins[i]=Bin(); }
  m_scale=1.0f; m_goalAverage.Reset(); m_frame=0; m_unavailable=false; m_wasManual=false;
  HDRExposure_ClearController();
  if(cvar) { ConVar *scaleVar=(ConVar *)cvar->FindVar("mat_hdr_tonemapscale"); if(scaleVar) scaleVar->SetValue(1.0f); }
 }
 void Shutdown() { Reset(); if(m_material) m_material->DecrementReferenceCount(); m_material=NULL; }
 void Update()
 {
  ConVar *scaleVar=(ConVar *)cvar->FindVar("mat_hdr_tonemapscale");
  if(!scaleVar) return;
  if(g_tonemapControllerActive && g_tonemapSettings.useBloom)
   g_mapBloomScale=0.05f*max(0.0f,g_tonemapSettings.bloom)+0.95f*g_mapBloomScale;
  float forced=mat_force_tonemap_scale.GetFloat();
  if(forced>0.0f) { m_scale=forced; m_wasManual=true; scaleVar->SetValue(m_scale); return; }
  if(g_tonemapControllerActive && g_tonemapSettings.useManual)
  { m_scale=max(0.0f,g_tonemapSettings.manualScale); m_wasManual=true; scaleVar->SetValue(m_scale); return; }
  if(m_wasManual) { m_goalAverage.Reset(); m_wasManual=false; }
  if(!mat_dynamic_tonemapping.GetBool() || m_unavailable) return;
  IMaterialOcclusionQuery *manager=Manager(); ITexture *frameTexture=GetFullFrameFrameBufferTexture();
  if(!manager || !frameTexture) return;
  if(!m_material)
  {
   m_material=materials->CreateMaterial(); m_material->SetShader("HDRLuminance");
   bool foundTexture=false, foundMin=false, foundMax=false;
   IMaterialVar *texture=m_material->FindVar("$FBTEXTURE",&foundTexture,false);
   m_material->FindVar("$LUMINANCEMIN",&foundMin,false);
   m_material->FindVar("$LUMINANCEMAX",&foundMax,false);
   if(!foundTexture || !foundMin || !foundMax) { m_material->DecrementReferenceCount(); m_material=NULL; m_unavailable=true; return; }
   texture->SetTextureValue(frameTexture);
  }
  ++m_frame;
  for(int i=0;i<HDRExposure::BIN_COUNT;++i)
  {
   Bin &bin=m_bins[i];
   if(bin.pending && m_frame>bin.frame+2)
   {
    int result=manager->GetPixels(bin.handle,false);
    if(result==MATERIAL_OCCLUSION_ERROR) { bin.pending=false; bin.valid=false; }
    else if(result!=MATERIAL_OCCLUSION_PENDING) { bin.count=result; bin.pending=false; bin.valid=true; }
   }
  }
  int next=-1;
  for(int i=0;i<HDRExposure::BIN_COUNT;++i)
  {
   Bin &bin=m_bins[i]; if(bin.pending) continue;
   if(next<0 || (!bin.valid && m_bins[next].valid) || (bin.valid==m_bins[next].valid && bin.frame<m_bins[next].frame)) next=i;
  }
  if(next>=0)
  {
   Bin &bin=m_bins[next]; if(!bin.handle) bin.handle=manager->Create();
   if(bin.handle)
   {
    m_material->FindVar("$LUMINANCEMIN",NULL,false)->SetFloatValue(HDRExposure::Boundary(next));
    m_material->FindVar("$LUMINANCEMAX",NULL,false)->SetFloatValue(next==HDRExposure::BIN_COUNT-1?1.0001f:HDRExposure::Boundary(next+1)-0.000001f);
    materials->CopyRenderTargetToTexture(frameTexture);
    materials->Flush();
    if(manager->Begin(bin.handle)) { materials->DrawScreenSpaceQuad(m_material); materials->Flush(); bin.pending=manager->End(bin.handle); bin.frame=m_frame; }
   }
  }
  unsigned int bins[HDRExposure::BIN_COUNT]; bool ready=true;
  for(int i=0;i<HDRExposure::BIN_COUNT;++i) { ready &= m_bins[i].valid; bins[i]=(unsigned int)m_bins[i].count; }
  if(ready)
  {
   float minValue=g_tonemapControllerActive && g_tonemapSettings.useMin ? g_tonemapSettings.minimum : mat_autoexposure_min.GetFloat();
   float maxValue=g_tonemapControllerActive && g_tonemapSettings.useMax ? g_tonemapSettings.maximum : mat_autoexposure_max.GetFloat();
   float minimum=max(0.001f,minValue);
   float maximum=max(minimum,maxValue);
   float target=HDRExposure::TargetScale(bins,m_scale,minimum,maximum);
   target=HDRExposure::Clamp(m_goalAverage.Add(target),minimum,maximum);
   float rate=g_tonemapControllerActive && g_tonemapSettings.rate>=0.0f ? g_tonemapSettings.rate : mat_hdr_manual_tonemap_rate.GetFloat();
   m_scale=HDRExposure::Adapt(m_scale,target,max(0.0f,gpGlobals->frametime),max(0.0f,rate),max(1.0f,mat_accelerate_adjust_exposure_down.GetFloat()));
   scaleVar->SetValue(m_scale);
   if(mat_debug_autoexposure.GetBool() && m_frame%120==0) Msg("HDR exposure: current %.3f target %.3f range %.3f..%.3f rate %.3f bloom %.3f\n",m_scale,target,minimum,maximum,rate,HDRExposure_GetMapBloomScale());
  }
 }
};
static CHDRAutoExposure g_HDRExposure;
void HDRExposure_Update() { g_HDRExposure.Update(); }
void HDRExposure_Reset() { g_HDRExposure.Reset(); }
void HDRExposure_Shutdown() { g_HDRExposure.Shutdown(); }
