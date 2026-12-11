#include "cbase.h"
#include "view.h"
#include "c_pixel_visibility.h"
#include "cdll_client_int.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterial.h"

int ScreenTransform( const Vector &point, Vector &screen );
static IMaterial *g_visibleMaterial=NULL, *g_totalMaterial=NULL;
static bool g_proxyUnavailable=false;

void PixelVisibility_Shutdown()
{
 if (g_visibleMaterial) g_visibleMaterial->DecrementReferenceCount();
 if (g_totalMaterial) g_totalMaterial->DecrementReferenceCount();
 g_visibleMaterial=g_totalMaterial=NULL;
 g_proxyUnavailable=false;
}


static IMaterialOcclusionQuery *QueryManager()
{
 return materials ? (IMaterialOcclusionQuery *)materials->QueryInterface( MATERIAL_OCCLUSION_QUERY_INTERFACE_VERSION ) : NULL;
}

CPixelVisibility::CPixelVisibility() : m_visible(0), m_total(0), m_visiblePixels(0), m_totalPixels(0),
 m_pendingVisible(false), m_pendingTotal(false), m_lastFraction(-1.0f) {}
CPixelVisibility::~CPixelVisibility() { Reset(); }

void CPixelVisibility::Reset()
{
 IMaterialOcclusionQuery *manager=QueryManager();
 if (manager) { if (m_visible) manager->Destroy(m_visible); if (m_total) manager->Destroy(m_total); }
 m_visible=m_total=0; m_pendingVisible=m_pendingTotal=false; m_lastFraction=-1.0f;
}

static bool DrawVisibilityProxy( IMaterialOcclusionQuery *manager, MaterialOcclusionQueryHandle_t query,
                                  IMaterial *material, const Vector &origin, float radius )
{
 const Vector right=CurrentViewRight()*radius, up=CurrentViewUp()*radius;
 materials->Flush();
 if (!manager->Begin(query)) return false;
 IMesh *mesh=materials->GetDynamicMesh(false,0,0,material);
 CMeshBuilder builder;
 builder.Begin(mesh,MATERIAL_QUADS,1);
 Vector point=origin-right+up; builder.Position3fv(point.Base()); builder.AdvanceVertex();
 point=origin+right+up; builder.Position3fv(point.Base()); builder.AdvanceVertex();
 point=origin+right-up; builder.Position3fv(point.Base()); builder.AdvanceVertex();
 point=origin-right-up; builder.Position3fv(point.Base()); builder.AdvanceVertex();
 builder.End(false,true);
 materials->Flush();
 return manager->End(query);
}

float CPixelVisibility::Update( const Vector &position, float radius )
{
 IMaterialOcclusionQuery *manager=QueryManager();
 if (!manager || g_proxyUnavailable) return -1.0f;
 if (!m_visible || !m_total)
 {
  Reset(); m_visible=manager->Create(); m_total=manager->Create();
  if (!m_visible || !m_total) { Reset(); return -1.0f; }
 }
 if (m_pendingVisible)
 {
  int result=manager->GetPixels(m_visible,false);
  if (result==MATERIAL_OCCLUSION_ERROR) { Reset(); return -1.0f; }
  if (result!=MATERIAL_OCCLUSION_PENDING) { m_visiblePixels=result; m_pendingVisible=false; }
 }
 if (m_pendingTotal)
 {
  int result=manager->GetPixels(m_total,false);
  if (result==MATERIAL_OCCLUSION_ERROR) { Reset(); return -1.0f; }
  if (result!=MATERIAL_OCCLUSION_PENDING) { m_totalPixels=result; m_pendingTotal=false; }
 }
 if (m_pendingVisible || m_pendingTotal) return m_lastFraction;
 if (m_totalPixels>0) m_lastFraction=clamp((float)m_visiblePixels/(float)m_totalPixels,0.0f,1.0f);
 else if (m_totalPixels==0 && m_lastFraction>=0) m_lastFraction=0.0f;

 // Keep this small proxy on the near side of the light, as in SE2007.
 Vector direction=position-CurrentViewOrigin();
 if (VectorNormalize(direction)<=radius) return -1.0f;
 Vector origin=position-direction*radius;
 // Match SE2007's minimum on-screen proxy size to avoid zero-pixel queries.
 Vector center, edge;
 int vx,vy,width,height;
 materials->GetViewport(vx,vy,width,height);
 if (width>0 && !ScreenTransform(origin,center) && !ScreenTransform(origin+CurrentViewRight()*radius,edge))
 {
  float pixels=fabsf(edge.x-center.x)*width*0.5f;
  if (pixels>0.0001f && pixels<5.0f) radius*=5.0f/pixels;
 }
 if (!g_visibleMaterial) { g_visibleMaterial=materials->CreateMaterial(); g_visibleMaterial->SetShader("OcclusionProxy"); }
 if (!g_totalMaterial) { g_totalMaterial=materials->CreateMaterial(); g_totalMaterial->SetShader("OcclusionProxyCount"); }
 bool visibleValid=false, totalValid=false;
 g_visibleMaterial->FindVar("$PIXELVISMARKER", &visibleValid, false);
 g_totalMaterial->FindVar("$PIXELVISMARKER", &totalValid, false);
 if (!visibleValid || !totalValid)
 {
  // SetShader falls back to wireframe for missing shaders; never draw it here.
  PixelVisibility_Shutdown(); g_proxyUnavailable=true; Reset(); return -1.0f;
 }
 if (!DrawVisibilityProxy(manager,m_visible,g_visibleMaterial,origin,radius)) { Reset(); return -1.0f; }
 m_pendingVisible=true;
 if (!DrawVisibilityProxy(manager,m_total,g_totalMaterial,origin,radius)) { Reset(); return -1.0f; }
 m_pendingTotal=true;
 return m_lastFraction;
}
