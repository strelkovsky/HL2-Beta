// Speech filters for release-map NPC dialogue, adapted from SE2007.
#ifndef AI_SPEECHFILTER_H
#define AI_SPEECHFILTER_H
#include "baseentity.h"
#include "entitylist.h"
class CAI_SpeechFilter : public CBaseEntity, public IEntityListener
{
 DECLARE_CLASS( CAI_SpeechFilter, CBaseEntity );
public:
 DECLARE_DATADESC();
 CAI_SpeechFilter();
 void Spawn();
 void Activate();
 void OnRestore();
 void UpdateOnRemove();
 void OnEntityCreated( CBaseEntity *entity );
 void OnEntityDeleted( CBaseEntity *entity );
 float GetIdleModifier() const { return m_flIdleModifier; }
 bool NeverSayHello() const { return m_bNeverSayHello; }
private:
 void RefreshSubjects();
 void ClearSubjects();
 void InputEnable( inputdata_t &input );
 void InputDisable( inputdata_t &input );
 void InputSetIdleModifier( inputdata_t &input );
 string_t m_iszSubject;
 float m_flIdleModifier;
 bool m_bNeverSayHello, m_bDisabled;
};
#endif
