#ifndef COMPAT_LADDER_H
#define COMPAT_LADDER_H

#include "utlvector.h"
#if defined(CLIENT_DLL)
#define CCompatLadder C_CompatLadder
#endif

// Shared ladder endpoints follow the usable-ladder representation in SE2007.
class CCompatLadder : public CBaseEntity
{
 DECLARE_CLASS( CCompatLadder, CBaseEntity );
public:
 DECLARE_NETWORKCLASS();
#if !defined(CLIENT_DLL)
 DECLARE_DATADESC();
 virtual void Spawn();
 virtual bool ShouldTransmit(const edict_t *, const void *, int) { return true; }
 void SetEndPoints(const Vector &a, const Vector &b);
 void InputEnable(inputdata_t &) { m_bDisabled = false; }
 void InputDisable(inputdata_t &) { m_bDisabled = true; }
#endif
 CCompatLadder();
 ~CCompatLadder();
 Vector Bottom() const { return m_bottom; }
 Vector Top() const { return m_top; }
 bool Enabled() const { return !m_bDisabled; }
 static CUtlVector<CCompatLadder *> s_ladders;
private:
 CNetworkVector(m_bottom);
 CNetworkVector(m_top);
 CNetworkVar(bool, m_bDisabled);
};
#endif
