// Client half of SE2007 env_tonemap_controller.
#include "cbase.h"
#include "cdll_client_int.h"
#include "c_hdr_autoexposure.h"
static EHANDLE g_ActiveTonemapController;
class C_EnvTonemapController : public C_BaseEntity
{
 DECLARE_CLASS(C_EnvTonemapController,C_BaseEntity);
public:
 DECLARE_CLIENTCLASS();
 C_EnvTonemapController();
 virtual ~C_EnvTonemapController();
 virtual void OnDataChanged(DataUpdateType_t updateType);
private:
 bool m_bUseCustomAutoExposureMin, m_bUseCustomAutoExposureMax, m_bUseCustomBloomScale;
 float m_flCustomAutoExposureMin, m_flCustomAutoExposureMax, m_flCustomBloomScale, m_flCustomBloomScaleMinimum;
 bool m_bUseCustomTonemapScale;
 float m_flCustomTonemapScale,m_flCustomTonemapRate;
};
IMPLEMENT_CLIENTCLASS_DT(C_EnvTonemapController,DT_EnvTonemapController,CEnvTonemapController)
 RecvPropInt(RECVINFO(m_bUseCustomAutoExposureMin)),
 RecvPropInt(RECVINFO(m_bUseCustomAutoExposureMax)),
 RecvPropInt(RECVINFO(m_bUseCustomBloomScale)),
 RecvPropFloat(RECVINFO(m_flCustomAutoExposureMin)),
 RecvPropFloat(RECVINFO(m_flCustomAutoExposureMax)),
 RecvPropFloat(RECVINFO(m_flCustomBloomScale)),
 RecvPropFloat(RECVINFO(m_flCustomBloomScaleMinimum)),
 RecvPropInt(RECVINFO(m_bUseCustomTonemapScale)),
 RecvPropFloat(RECVINFO(m_flCustomTonemapScale)),
 RecvPropFloat(RECVINFO(m_flCustomTonemapRate)),
END_RECV_TABLE()
C_EnvTonemapController::C_EnvTonemapController()
 :m_bUseCustomAutoExposureMin(false),m_bUseCustomAutoExposureMax(false),m_bUseCustomBloomScale(false),
  m_flCustomAutoExposureMin(0),m_flCustomAutoExposureMax(0),m_flCustomBloomScale(0),m_flCustomBloomScaleMinimum(0),
  m_bUseCustomTonemapScale(false),m_flCustomTonemapScale(1),m_flCustomTonemapRate(-1) {}
C_EnvTonemapController::~C_EnvTonemapController()
{
 if(g_ActiveTonemapController.Get()==this) { HDRExposure_ClearController(); g_ActiveTonemapController=NULL; }
}
void C_EnvTonemapController::OnDataChanged(DataUpdateType_t updateType)
{
 BaseClass::OnDataChanged(updateType);
 HDRTonemapSettings settings;
 settings.useMin=m_bUseCustomAutoExposureMin; settings.useMax=m_bUseCustomAutoExposureMax;
 settings.useBloom=m_bUseCustomBloomScale; settings.useManual=m_bUseCustomTonemapScale;
 settings.minimum=m_flCustomAutoExposureMin; settings.maximum=m_flCustomAutoExposureMax;
 settings.bloom=m_flCustomBloomScale; settings.bloomMinimum=m_flCustomBloomScaleMinimum;
 settings.manualScale=m_flCustomTonemapScale; settings.rate=m_flCustomTonemapRate;
 HDRExposure_SetController(settings); g_ActiveTonemapController=this;
 const ConVar *debug=cvar ? cvar->FindVar("mat_debug_autoexposure") : NULL;
 if(debug && debug->GetBool()) Msg("HDR controller: min %d %.3f max %d %.3f bloom %d %.3f rate %.3f manual %d %.3f\n",
  settings.useMin,settings.minimum,settings.useMax,settings.maximum,settings.useBloom,settings.bloom,settings.rate,settings.useManual,settings.manualScale);
}
