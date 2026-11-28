// Act-busy animation definitions adapted from SE2007.
#ifndef AI_ACTBUSY_DATA_H
#define AI_ACTBUSY_DATA_H

#include "ai_activity.h"
#include "igamesystem.h"
#include "utlvector.h"

enum busyinterrupt_t
{
 BA_INT_NONE, BA_INT_DANGER, BA_INT_PLAYER, BA_INT_AMBUSH, BA_INT_COMBAT,
 BA_INT_ZOMBIESLUMP, BA_INT_SIEGE_DEFENSE
};
enum busyanimparts_t { BA_BUSY, BA_ENTRY, BA_EXIT, BA_MAX_ANIMS };
struct busyanim_t
{
 string_t iszName;
 Activity iActivities[BA_MAX_ANIMS];
 string_t iszSequences[BA_MAX_ANIMS];
 string_t iszSounds[BA_MAX_ANIMS];
 float flMinTime, flMaxTime;
 busyinterrupt_t iBusyInterruptType;
 bool bUseAutomovement;
};

class CActBusyAnimData : public CAutoGameSystem
{
public:
 virtual void LevelInitPostEntity();
 virtual void LevelShutdownPostEntity();
 int FindBusyAnim( Activity activity, const char *name );
 const busyanim_t *GetBusyAnim( int index ) const;
 int Count() const { return m_ActBusyAnims.Count(); }
private:
 CUtlVector<busyanim_t> m_ActBusyAnims;
};
extern CActBusyAnimData g_ActBusyAnimDataSystem;
#endif
