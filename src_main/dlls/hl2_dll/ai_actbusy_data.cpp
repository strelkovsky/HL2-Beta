// Act-busy animation definitions adapted from SE2007.
#include "cbase.h"
#include "ai_actbusy_data.h"
#include "activitylist.h"
#include "KeyValues.h"
#include "filesystem.h"
#include "gameinterface.h"
#include "tier0/memdbgon.h"

CActBusyAnimData g_ActBusyAnimDataSystem;

static string_t ActBusyString( const char *value )
{
 return value && *value ? AllocPooledString( value ) : NULL_STRING;
}

void CActBusyAnimData::LevelInitPostEntity()
{
 m_ActBusyAnims.Purge();
 KeyValues *data = new KeyValues( "ActBusyAnimDatafile" );
 if ( !data->LoadFromFile( filesystem, "scripts/actbusy.txt" ) )
 {
  Warning( "Unable to load scripts/actbusy.txt\n" );
  data->deleteThis();
  return;
 }
 const char *activityKeys[BA_MAX_ANIMS] = { "busy_anim", "entry_anim", "exit_anim" };
 const char *sequenceKeys[BA_MAX_ANIMS] = { "busy_sequence", "entry_sequence", "exit_sequence" };
 const char *soundKeys[BA_MAX_ANIMS] = { "busy_sound", "entry_sound", "exit_sound" };
 for ( KeyValues *section = data->GetFirstSubKey(); section; section = section->GetNextKey() )
 {
  busyanim_t item;
  item.iszName = ActBusyString( section->GetName() );
  for ( int i = 0; i < BA_MAX_ANIMS; ++i )
  {
   const char *activity = section->GetString( activityKeys[i], "" );
   item.iActivities[i] = ACT_INVALID;
   if ( *activity && Q_stricmp( activity, "ACT_INVALID" ) )
   {
    int activityId = ActivityList_IndexForName( activity );
    // Release act-busy activities are absent from the beta shared enum.
    if ( activityId == ACT_INVALID ) activityId = ActivityList_RegisterPrivateActivity( activity );
    item.iActivities[i] = (Activity)activityId;
   }
   item.iszSequences[i] = ActBusyString( section->GetString( sequenceKeys[i], "" ) );
   item.iszSounds[i] = ActBusyString( section->GetString( soundKeys[i], "" ) );
  }
  item.flMinTime = section->GetFloat( "min_time", 10.0f );
  item.flMaxTime = section->GetFloat( "max_time", 20.0f );
  item.bUseAutomovement = section->GetInt( "use_automovement", 0 ) != 0;
  const char *interrupt = section->GetString( "interrupts", "BA_INT_DANGER" );
  if ( !Q_stricmp( interrupt, "BA_INT_PLAYER" ) ) item.iBusyInterruptType = BA_INT_PLAYER;
  else if ( !Q_stricmp( interrupt, "BA_INT_DANGER" ) ) item.iBusyInterruptType = BA_INT_DANGER;
  else if ( !Q_stricmp( interrupt, "BA_INT_AMBUSH" ) ) item.iBusyInterruptType = BA_INT_AMBUSH;
  else if ( !Q_stricmp( interrupt, "BA_INT_COMBAT" ) ) item.iBusyInterruptType = BA_INT_COMBAT;
  else if ( !Q_stricmp( interrupt, "BA_INT_ZOMBIESLUMP" ) ) item.iBusyInterruptType = BA_INT_ZOMBIESLUMP;
  else if ( !Q_stricmp( interrupt, "BA_INT_SIEGE_DEFENSE" ) ) item.iBusyInterruptType = BA_INT_SIEGE_DEFENSE;
  else item.iBusyInterruptType = BA_INT_NONE;
  m_ActBusyAnims.AddToTail( item );
 }
 data->deleteThis();
}

void CActBusyAnimData::LevelShutdownPostEntity() { m_ActBusyAnims.Purge(); }

int CActBusyAnimData::FindBusyAnim( Activity activity, const char *name )
{
 for ( int i = 0; i < m_ActBusyAnims.Count(); ++i )
 {
  const busyanim_t &item = m_ActBusyAnims[i];
  if ( name && item.iszName != NULL_STRING && !Q_stricmp( STRING(item.iszName), name ) ) return i;
  if ( activity != ACT_INVALID && item.iActivities[BA_BUSY] == activity ) return i;
 }
 return -1;
}

const busyanim_t *CActBusyAnimData::GetBusyAnim( int index ) const
{
 return index >= 0 && index < m_ActBusyAnims.Count() ? &m_ActBusyAnims[index] : NULL;
}
