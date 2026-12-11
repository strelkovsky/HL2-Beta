#include "cbase.h"
#include "cdll_client_int.h"
#include "c_hdr_autoexposure.h"
#include "hdr_exposure.h"
#include "rendertexture.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialocclusionquery.h"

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
 bool m_unavailable;
 IMaterialOcclusionQuery *Manager() { return materials ? (IMaterialOcclusionQuery *)materials->QueryInterface(MATERIAL_OCCLUSION_QUERY_INTERFACE_VERSION) : NULL; }
public:
 CHDRAutoExposure():m_material(NULL),m_scale(1.0f),m_frame(0),m_unavailable(false) {}
 void Reset()
 {
  IMaterialOcclusionQuery *manager=Manager();
  for(int i=0;i<HDRExposure::BIN_COUNT;++i) { if(manager && m_bins[i].handle) manager->Destroy(m_bins[i].handle); m_bins[i]=Bin(); }
  m_scale=1.0f; m_goalAverage.Reset(); m_frame=0; m_unavailable=false;
  if(cvar) { ConVar *scaleVar=(ConVar *)cvar->FindVar("mat_hdr_tonemapscale"); if(scaleVar) scaleVar->SetValue(1.0f); }
 }
 void Shutdown() { Reset(); if(m_material) m_material->DecrementReferenceCount(); m_material=NULL; }
 void Update()
 {
  ConVar *scaleVar=(ConVar *)cvar->FindVar("mat_hdr_tonemapscale");
  if(!scaleVar) return;
  float forced=mat_force_tonemap_scale.GetFloat();
  if(forced>0.0f) { m_scale=forced; scaleVar->SetValue(m_scale); return; }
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
   float minimum=max(0.001f,mat_autoexposure_min.GetFloat());
   float maximum=max(minimum,mat_autoexposure_max.GetFloat());
   float target=HDRExposure::TargetScale(bins,m_scale,minimum,maximum);
   target=HDRExposure::Clamp(m_goalAverage.Add(target),minimum,maximum);
   m_scale=HDRExposure::Adapt(m_scale,target,max(0.0f,gpGlobals->frametime),max(0.0f,mat_hdr_manual_tonemap_rate.GetFloat()),max(1.0f,mat_accelerate_adjust_exposure_down.GetFloat()));
   scaleVar->SetValue(m_scale);
   if(mat_debug_autoexposure.GetBool() && m_frame%120==0) Msg("HDR exposure: current %.3f target %.3f\n",m_scale,target);
  }
 }
};
static CHDRAutoExposure g_HDRExposure;
void HDRExposure_Update() { g_HDRExposure.Update(); }
void HDRExposure_Reset() { g_HDRExposure.Reset(); }
void HDRExposure_Shutdown() { g_HDRExposure.Shutdown(); }
