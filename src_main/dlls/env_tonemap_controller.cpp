// Map-authored HDR controls, adapted from the SE2007 env_tonemap_controller.
#include "cbase.h"
#include "baseentity.h"
#include "entityoutput.h"
#include <stdio.h>
#include "tier0/memdbgon.h"

class CEnvTonemapController : public CPointEntity
{
 DECLARE_CLASS(CEnvTonemapController,CPointEntity);
public:
 DECLARE_DATADESC();
 DECLARE_SERVERCLASS();
 CEnvTonemapController();
 void Spawn();
 virtual bool ShouldTransmit(const edict_t *,const void *,int) { return true; }
 void UpdateTonemapScaleBlend();
 void InputSetTonemapScale(inputdata_t &data);
 void InputBlendTonemapScale(inputdata_t &data);
 void InputSetTonemapRate(inputdata_t &data);
 void InputSetAutoExposureMin(inputdata_t &data);
 void InputSetAutoExposureMax(inputdata_t &data);
 void InputUseDefaultAutoExposure(inputdata_t &data);
 void InputSetBloomScale(inputdata_t &data);
 void InputUseDefaultBloomScale(inputdata_t &data);
 void InputSetBloomScaleRange(inputdata_t &data);
private:
 float m_flBlendTonemapStart, m_flBlendTonemapEnd, m_flBlendStartTime, m_flBlendEndTime;
 CNetworkVar(bool,m_bUseCustomAutoExposureMin);
 CNetworkVar(bool,m_bUseCustomAutoExposureMax);
 CNetworkVar(bool,m_bUseCustomBloomScale);
 CNetworkVar(float,m_flCustomAutoExposureMin);
 CNetworkVar(float,m_flCustomAutoExposureMax);
 CNetworkVar(float,m_flCustomBloomScale);
 CNetworkVar(float,m_flCustomBloomScaleMinimum);
 // The older engine cannot rely on replicated ConVars for these inputs.
 CNetworkVar(bool,m_bUseCustomTonemapScale);
 CNetworkVar(float,m_flCustomTonemapScale);
 CNetworkVar(float,m_flCustomTonemapRate);
};
LINK_ENTITY_TO_CLASS(env_tonemap_controller,CEnvTonemapController);
BEGIN_DATADESC(CEnvTonemapController)
 DEFINE_FIELD(CEnvTonemapController,m_flBlendTonemapStart,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flBlendTonemapEnd,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flBlendStartTime,FIELD_TIME),
 DEFINE_FIELD(CEnvTonemapController,m_flBlendEndTime,FIELD_TIME),
 DEFINE_FIELD(CEnvTonemapController,m_bUseCustomAutoExposureMin,FIELD_BOOLEAN),
 DEFINE_FIELD(CEnvTonemapController,m_bUseCustomAutoExposureMax,FIELD_BOOLEAN),
 DEFINE_FIELD(CEnvTonemapController,m_bUseCustomBloomScale,FIELD_BOOLEAN),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomAutoExposureMin,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomAutoExposureMax,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomBloomScale,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomBloomScaleMinimum,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_bUseCustomTonemapScale,FIELD_BOOLEAN),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomTonemapScale,FIELD_FLOAT),
 DEFINE_FIELD(CEnvTonemapController,m_flCustomTonemapRate,FIELD_FLOAT),
 DEFINE_THINKFUNC(CEnvTonemapController,UpdateTonemapScaleBlend),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_FLOAT,"SetTonemapScale",InputSetTonemapScale),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_STRING,"BlendTonemapScale",InputBlendTonemapScale),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_FLOAT,"SetTonemapRate",InputSetTonemapRate),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_FLOAT,"SetAutoExposureMin",InputSetAutoExposureMin),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_FLOAT,"SetAutoExposureMax",InputSetAutoExposureMax),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_VOID,"UseDefaultAutoExposure",InputUseDefaultAutoExposure),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_FLOAT,"SetBloomScale",InputSetBloomScale),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_VOID,"UseDefaultBloomScale",InputUseDefaultBloomScale),
 DEFINE_INPUTFUNC(CEnvTonemapController,FIELD_STRING,"SetBloomScaleRange",InputSetBloomScaleRange),
END_DATADESC()
IMPLEMENT_SERVERCLASS_ST(CEnvTonemapController,DT_EnvTonemapController)
 SendPropInt(SENDINFO(m_bUseCustomAutoExposureMin),1,SPROP_UNSIGNED),
 SendPropInt(SENDINFO(m_bUseCustomAutoExposureMax),1,SPROP_UNSIGNED),
 SendPropInt(SENDINFO(m_bUseCustomBloomScale),1,SPROP_UNSIGNED),
 SendPropFloat(SENDINFO(m_flCustomAutoExposureMin),0,SPROP_NOSCALE),
 SendPropFloat(SENDINFO(m_flCustomAutoExposureMax),0,SPROP_NOSCALE),
 SendPropFloat(SENDINFO(m_flCustomBloomScale),0,SPROP_NOSCALE),
 SendPropFloat(SENDINFO(m_flCustomBloomScaleMinimum),0,SPROP_NOSCALE),
 SendPropInt(SENDINFO(m_bUseCustomTonemapScale),1,SPROP_UNSIGNED),
 SendPropFloat(SENDINFO(m_flCustomTonemapScale),0,SPROP_NOSCALE),
 SendPropFloat(SENDINFO(m_flCustomTonemapRate),0,SPROP_NOSCALE),
END_SEND_TABLE()
CEnvTonemapController::CEnvTonemapController()
{
 m_flBlendTonemapStart=m_flBlendTonemapEnd=m_flBlendStartTime=m_flBlendEndTime=0;
 m_bUseCustomAutoExposureMin=false; m_bUseCustomAutoExposureMax=false; m_bUseCustomBloomScale=false;
 m_flCustomAutoExposureMin=0; m_flCustomAutoExposureMax=0;
 m_flCustomBloomScale=0; m_flCustomBloomScaleMinimum=0;
 m_bUseCustomTonemapScale=false; m_flCustomTonemapScale=1; m_flCustomTonemapRate=-1;
}
void CEnvTonemapController::Spawn() { SetSolid(SOLID_NONE); SetMoveType(MOVETYPE_NONE); AddEFlags(EFL_FORCE_CHECK_TRANSMIT); }
void CEnvTonemapController::InputSetTonemapScale(inputdata_t &data)
{
 float value=data.value.Float(); if(!IsFinite(value) || value<0) { Warning("%s: invalid tonemap scale\n",GetDebugName()); return; }
 SetThink(NULL); m_flCustomTonemapScale=value; m_bUseCustomTonemapScale=true;
}
void CEnvTonemapController::InputBlendTonemapScale(inputdata_t &data)
{
 float target,duration;
 if(sscanf(data.value.String(),"%f %f",&target,&duration)!=2 || !IsFinite(target) || !IsFinite(duration) || target<0 || duration<0)
 { Warning("%s: BlendTonemapScale expects nonnegative scale and duration\n",GetDebugName()); return; }
 const ConVar *scale=cvar->FindVar("mat_hdr_tonemapscale");
 m_flBlendTonemapStart=m_bUseCustomTonemapScale ? (float)m_flCustomTonemapScale : (scale?scale->GetFloat():1.0f);
 m_flBlendTonemapEnd=target; m_flBlendStartTime=gpGlobals->curtime; m_flBlendEndTime=gpGlobals->curtime+duration;
 m_bUseCustomTonemapScale=true;
 if(duration==0) { m_flCustomTonemapScale=target; SetThink(NULL); return; }
 m_flCustomTonemapScale=m_flBlendTonemapStart;
 SetThink(&CEnvTonemapController::UpdateTonemapScaleBlend); SetNextThink(gpGlobals->curtime+0.1f);
}
void CEnvTonemapController::UpdateTonemapScaleBlend()
{
 float fraction=(gpGlobals->curtime-m_flBlendStartTime)/(m_flBlendEndTime-m_flBlendStartTime);
 fraction=max(0.0f,min(1.0f,fraction));
 m_flCustomTonemapScale=m_flBlendTonemapStart+(m_flBlendTonemapEnd-m_flBlendTonemapStart)*fraction;
 if(gpGlobals->curtime<m_flBlendEndTime) SetNextThink(gpGlobals->curtime+0.1f); else SetThink(NULL);
}
void CEnvTonemapController::InputSetTonemapRate(inputdata_t &data) { float value=data.value.Float(); if(IsFinite(value) && value>=0) m_flCustomTonemapRate=value; }
void CEnvTonemapController::InputSetAutoExposureMin(inputdata_t &data) { float value=data.value.Float(); if(IsFinite(value) && value>=0) { m_flCustomAutoExposureMin=value; m_bUseCustomAutoExposureMin=true; } }
void CEnvTonemapController::InputSetAutoExposureMax(inputdata_t &data) { float value=data.value.Float(); if(IsFinite(value) && value>=0) { m_flCustomAutoExposureMax=value; m_bUseCustomAutoExposureMax=true; } }
void CEnvTonemapController::InputUseDefaultAutoExposure(inputdata_t &) { SetThink(NULL); m_bUseCustomAutoExposureMin=false; m_bUseCustomAutoExposureMax=false; m_bUseCustomTonemapScale=false; }
void CEnvTonemapController::InputSetBloomScale(inputdata_t &data) { float value=data.value.Float(); if(IsFinite(value) && value>=0) { m_flCustomBloomScale=value; m_flCustomBloomScaleMinimum=value; m_bUseCustomBloomScale=true; } }
void CEnvTonemapController::InputUseDefaultBloomScale(inputdata_t &) { m_bUseCustomBloomScale=false; }
void CEnvTonemapController::InputSetBloomScaleRange(inputdata_t &data)
{
 float high,low;
 if(sscanf(data.value.String(),"%f %f",&high,&low)!=2 || !IsFinite(high) || !IsFinite(low) || high<0 || low<0)
 { Warning("%s: SetBloomScaleRange expects two nonnegative values\n",GetDebugName()); return; }
 m_flCustomBloomScale=high; m_flCustomBloomScaleMinimum=low; m_bUseCustomBloomScale=true;
}
