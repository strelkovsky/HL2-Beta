// Speech filters for release-map NPC dialogue, adapted from SE2007.
#include "cbase.h"
#include "ai_speechfilter.h"
#include "npc_talker.h"
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( ai_speechfilter, CAI_SpeechFilter );
BEGIN_DATADESC( CAI_SpeechFilter )
 DEFINE_KEYFIELD( CAI_SpeechFilter, m_iszSubject, FIELD_STRING, "subject" ),
 DEFINE_KEYFIELD( CAI_SpeechFilter, m_flIdleModifier, FIELD_FLOAT, "IdleModifier" ),
 DEFINE_KEYFIELD( CAI_SpeechFilter, m_bNeverSayHello, FIELD_BOOLEAN, "NeverSayHello" ),
 DEFINE_KEYFIELD( CAI_SpeechFilter, m_bDisabled, FIELD_BOOLEAN, "StartDisabled" ),
 DEFINE_INPUTFUNC( CAI_SpeechFilter, FIELD_VOID, "Enable", InputEnable ),
 DEFINE_INPUTFUNC( CAI_SpeechFilter, FIELD_VOID, "Disable", InputDisable ),
 DEFINE_INPUTFUNC( CAI_SpeechFilter, FIELD_FLOAT, "SetIdleModifier", InputSetIdleModifier ),
 DEFINE_THINKFUNC( CAI_SpeechFilter, RefreshSubjects ),
END_DATADESC()
CAI_SpeechFilter::CAI_SpeechFilter() : m_iszSubject(NULL_STRING), m_flIdleModifier(1.0f), m_bNeverSayHello(false), m_bDisabled(false) {}
void CAI_SpeechFilter::Spawn() { BaseClass::Spawn(); gEntList.AddListenerEntity(this); }
void CAI_SpeechFilter::Activate() { BaseClass::Activate(); RefreshSubjects(); }
void CAI_SpeechFilter::OnRestore()
{
 BaseClass::OnRestore();
 gEntList.RemoveListenerEntity(this); gEntList.AddListenerEntity(this);
 SetThink(&CAI_SpeechFilter::RefreshSubjects); SetNextThink(gpGlobals->curtime+0.1f);
}
void CAI_SpeechFilter::UpdateOnRemove()
{
 gEntList.RemoveListenerEntity(this); ClearSubjects(); BaseClass::UpdateOnRemove();
}
void CAI_SpeechFilter::ClearSubjects()
{
 for ( CBaseEntity *entity=gEntList.FirstEnt(); entity; entity=gEntList.NextEnt(entity) )
 {
  CAI_PlayerAlly *ally=dynamic_cast<CAI_PlayerAlly *>(entity);
  if ( ally && ally->GetSpeechFilter()==this ) ally->SetSpeechFilter(NULL);
 }
}
void CAI_SpeechFilter::RefreshSubjects()
{
 SetThink(NULL);
 if ( m_bDisabled || m_iszSubject==NULL_STRING ) { ClearSubjects(); return; }
 const char *subject=STRING(m_iszSubject); bool foundName=false;
 for ( CBaseEntity *entity=gEntList.FirstEnt(); entity; entity=gEntList.NextEnt(entity) )
  if ( entity->NameMatches(subject) ) { foundName=true; break; }
 for ( CBaseEntity *entity=gEntList.FirstEnt(); entity; entity=gEntList.NextEnt(entity) )
 {
  CAI_PlayerAlly *ally=dynamic_cast<CAI_PlayerAlly *>(entity); if ( !ally ) continue;
  const bool match=foundName ? entity->NameMatches(subject) : entity->ClassMatches(subject);
  if ( match ) ally->SetSpeechFilter(this);
  else if ( ally->GetSpeechFilter()==this ) ally->SetSpeechFilter(NULL);
 }
}
void CAI_SpeechFilter::OnEntityCreated( CBaseEntity *entity )
{
 // Entity names are parsed after creation; resolve them on the next server tick.
 if ( !m_bDisabled && entity && entity->MyNPCPointer() )
 { SetThink(&CAI_SpeechFilter::RefreshSubjects); SetNextThink(gpGlobals->curtime+0.1f); }
}
void CAI_SpeechFilter::OnEntityDeleted( CBaseEntity *entity ) {}
void CAI_SpeechFilter::InputEnable( inputdata_t &input ) { m_bDisabled=false; RefreshSubjects(); }
void CAI_SpeechFilter::InputDisable( inputdata_t &input ) { m_bDisabled=true; SetThink(NULL); ClearSubjects(); }
void CAI_SpeechFilter::InputSetIdleModifier( inputdata_t &input ) { m_flIdleModifier=input.value.Float(); }
