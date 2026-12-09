// Citizen carried props, adapted from SE2007.
#include "cbase.h"
#include "basehlcombatweapon.h"

class CWeaponCitizenPackage : public CBaseHLCombatWeapon
{
    DECLARE_CLASS( CWeaponCitizenPackage, CBaseHLCombatWeapon );
public:
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
    DECLARE_ACTTABLE();
    void ItemPostFrame() {}
    void Drop( const Vector &velocity ) { BaseClass::Drop( velocity ); UTIL_Remove( this ); }
};
IMPLEMENT_SERVERCLASS_ST( CWeaponCitizenPackage, DT_WeaponCitizenPackage )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponCitizenPackage )
END_DATADESC()
LINK_ENTITY_TO_CLASS( weapon_citizenpackage, CWeaponCitizenPackage );
PRECACHE_WEAPON_REGISTER( weapon_citizenpackage );
acttable_t CWeaponCitizenPackage::m_acttable[] =
{
    { ACT_IDLE, ACT_IDLE_PACKAGE, false },
    { ACT_WALK, ACT_WALK_PACKAGE, false },
};
IMPLEMENT_ACTTABLE( CWeaponCitizenPackage );

class CWeaponCitizenSuitcase : public CWeaponCitizenPackage
{
    DECLARE_CLASS( CWeaponCitizenSuitcase, CWeaponCitizenPackage );
public:
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
    DECLARE_ACTTABLE();
};
IMPLEMENT_SERVERCLASS_ST( CWeaponCitizenSuitcase, DT_WeaponCitizenSuitcase )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponCitizenSuitcase )
END_DATADESC()
LINK_ENTITY_TO_CLASS( weapon_citizensuitcase, CWeaponCitizenSuitcase );
PRECACHE_WEAPON_REGISTER( weapon_citizensuitcase );
acttable_t CWeaponCitizenSuitcase::m_acttable[] =
{
    { ACT_IDLE, ACT_IDLE_SUITCASE, false },
    { ACT_WALK, ACT_WALK_SUITCASE, false },
};
IMPLEMENT_ACTTABLE( CWeaponCitizenSuitcase );
