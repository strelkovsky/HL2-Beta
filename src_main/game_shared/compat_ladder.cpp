#include "cbase.h"
#include "compat_ladder.h"
#if !defined(CLIENT_DLL)
#include "igamesystem.h"
#include "mapentities.h"
#include "entitymapdata.h"
#endif

CUtlVector<CCompatLadder *> CCompatLadder::s_ladders;
CCompatLadder::CCompatLadder() { m_bDisabled = false; s_ladders.AddToTail(this); }
CCompatLadder::~CCompatLadder() { s_ladders.FindAndRemove(this); }

IMPLEMENT_NETWORKCLASS_ALIASED( CompatLadder, DT_CompatLadder )
BEGIN_NETWORK_TABLE( CCompatLadder, DT_CompatLadder )
#if !defined(CLIENT_DLL)
 SendPropVector( SENDINFO(m_bottom), -1, SPROP_COORD ),
 SendPropVector( SENDINFO(m_top), -1, SPROP_COORD ),
 SendPropInt( SENDINFO(m_bDisabled), 1, SPROP_UNSIGNED ),
#else
 RecvPropVector( RECVINFO(m_bottom) ),
 RecvPropVector( RECVINFO(m_top) ),
 RecvPropInt( RECVINFO(m_bDisabled) ),
#endif
END_NETWORK_TABLE()

CUtlVector<CCompatLadderDismount *> CCompatLadderDismount::s_dismounts;
CCompatLadderDismount::CCompatLadderDismount() { s_dismounts.AddToTail(this); }
CCompatLadderDismount::~CCompatLadderDismount() { s_dismounts.FindAndRemove(this); }
IMPLEMENT_NETWORKCLASS_ALIASED( CompatLadderDismount, DT_CompatLadderDismount )
BEGIN_NETWORK_TABLE( CCompatLadderDismount, DT_CompatLadderDismount )
#if !defined(CLIENT_DLL)
 SendPropVector( SENDINFO(m_location), -1, SPROP_COORD ),
#else
 RecvPropVector( RECVINFO(m_location) ),
#endif
END_NETWORK_TABLE()

#if !defined(CLIENT_DLL)
LINK_ENTITY_TO_CLASS( func_useableladder, CCompatLadder );
BEGIN_DATADESC( CCompatLadder )
 DEFINE_KEYFIELD( CCompatLadder, m_bottom, FIELD_VECTOR, "point1" ),
 DEFINE_KEYFIELD( CCompatLadder, m_top, FIELD_VECTOR, "point0" ),
 DEFINE_KEYFIELD( CCompatLadder, m_bDisabled, FIELD_BOOLEAN, "StartDisabled" ),
 DEFINE_INPUTFUNC( CCompatLadder, FIELD_VOID, "Enable", InputEnable ),
 DEFINE_INPUTFUNC( CCompatLadder, FIELD_VOID, "Disable", InputDisable ),
END_DATADESC()
void CCompatLadder::SetEndPoints(const Vector &a, const Vector &b)
{
 m_bottom = a.z < b.z ? a : b;
 m_top = a.z < b.z ? b : a;
}
void CCompatLadder::Spawn()
{
 BaseClass::Spawn();
 SetSolid(SOLID_NONE);
 SetMoveType(MOVETYPE_NONE);
 AddEFlags(EFL_FORCE_CHECK_TRANSMIT);
 if (m_bottom.Get().z > m_top.Get().z) { Vector a=m_bottom, b=m_top; m_bottom=b; m_top=a; }
}

// Legacy maps store the two endpoints as separate named entities.
class CCompatLadderEndpoint : public CBaseEntity
{
 DECLARE_CLASS(CCompatLadderEndpoint, CBaseEntity);
public:
 virtual void Activate()
 {
  BaseClass::Activate();
  if (IsMarkedForDeletion()) return;
  CCompatLadderEndpoint *other=dynamic_cast<CCompatLadderEndpoint *>(GetNextTarget());
  if (!other || other->IsMarkedForDeletion()) return;
  CCompatLadder *ladder=static_cast<CCompatLadder *>(CreateEntityByName("func_useableladder"));
  if (!ladder) return;
  ladder->SetEndPoints(GetAbsOrigin(), other->GetAbsOrigin());
  ladder->SetAbsOrigin(GetAbsOrigin());
  ladder->SetName(GetEntityName());
  ladder->Spawn();
  UTIL_Remove(other); UTIL_Remove(this);
 }
};
LINK_ENTITY_TO_CLASS( func_ladderendpoint, CCompatLadderEndpoint );

LINK_ENTITY_TO_CLASS( info_ladder_dismount, CCompatLadderDismount );
BEGIN_DATADESC( CCompatLadderDismount )
 DEFINE_FIELD( CCompatLadderDismount, m_location, FIELD_VECTOR ),
END_DATADESC()
void CCompatLadderDismount::Spawn() { BaseClass::Spawn(); m_location=GetAbsOrigin(); AddEFlags(EFL_FORCE_CHECK_TRANSMIT); }
void CCompatLadderDismount::Activate() { BaseClass::Activate(); m_location=GetAbsOrigin(); AddEFlags(EFL_FORCE_CHECK_TRANSMIT); }

// Old saves were made when ladder endpoints were unknown and contain no ladder.
class CCompatLadderSaveRepair : public CAutoGameSystem
{
public:
 void LevelInitPostEntity()
 {
  if (CCompatLadder::s_ladders.Count()) return;
  const char *data=engine->GetMapEntitiesString(); char token[MAPKEY_MAXLENGTH];
  CUtlVector<EHANDLE> endpoints;
  while (data && (data=engine->COM_ParseFile(const_cast<char *>(data),token)) != NULL)
  {
   if (token[0]!='{') break;
   const char *block=data; CEntityMapData entityData(const_cast<char *>(block));
   char classname[MAPKEY_MAXLENGTH]=""; entityData.ExtractValue("classname",classname);
   if (!Q_stricmp(classname,"func_ladderendpoint") || !Q_stricmp(classname,"func_useableladder"))
   {
    CBaseEntity *ent=NULL; MapEntity_ParseEntity(ent,block,NULL);
    if (ent)
    {
     ent->Spawn();
     if (!ent->IsMarkedForDeletion())
     {
      if (!Q_stricmp(classname,"func_ladderendpoint")) endpoints.AddToTail(ent);
      else ent->Activate();
     }
    }
   }
   char key[MAPKEY_MAXLENGTH], value[MAPKEY_MAXLENGTH];
   for (bool ok=entityData.GetFirstKey(key,value);ok;ok=entityData.GetNextKey(key,value)) {}
   data=entityData.CurrentBufferPosition();
   if (!data || !(data=engine->COM_ParseFile(const_cast<char *>(data),token)) || token[0]!='}') break;
  }
  for (int i=0;i<endpoints.Count();++i) if (endpoints[i] && !endpoints[i]->IsMarkedForDeletion()) endpoints[i]->Activate();
 }
};
static CCompatLadderSaveRepair g_CompatLadderSaveRepair;
#endif
