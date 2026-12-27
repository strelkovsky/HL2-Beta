//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "c_weapon__stubs.h"
#include "basehlcombatweapon_shared.h"
#include "c_basehlcombatweapon.h"
#include "materialsystem/IMaterial.h"
#include "cdll_util.h"
#include "ClientEffectPrecacheSystem.h"

extern void DrawHalo( IMaterial *material, const Vector &origin, float scale, float const *color );

CLIENTEFFECT_REGISTER_BEGIN( PrecacheStunStick )
 CLIENTEFFECT_MATERIAL( "effects/stunstick" )
CLIENTEFFECT_REGISTER_END()

//STUB_WEAPON_CLASS( foo_weapon_machinegun, HLMachineGun, C_BaseHLCombatWeapon );
//STUB_WEAPON_CLASS( foo_weapon_select_fire_machinegun, HLSelectFireMachineGun, C_HLMachineGun );
//STUB_WEAPON_CLASS( foo_weapon_basebludgeonweapon, BaseBludgeonWeapon, C_BaseHLCombatWeapon );

STUB_WEAPON_CLASS( cycler_weapon, WeaponCycler, C_BaseCombatWeapon );
STUB_WEAPON_CLASS( weapon_citizenpackage, WeaponCitizenPackage, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_citizensuitcase, WeaponCitizenSuitcase, C_WeaponCitizenPackage );

STUB_WEAPON_CLASS( weapon_physcannon, WeaponPhysCannon, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_ar1, WeaponAR1, C_HLMachineGun );
STUB_WEAPON_CLASS( weapon_ar2, WeaponAR2, C_HLMachineGun );
STUB_WEAPON_CLASS( weapon_binoculars, WeaponBinoculars, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_brickbat, WeaponBrickbat, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_bugbait, WeaponBugBait, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_cguard, WeaponCGuard, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_immolator, WeaponImmolator, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_crowbar, WeaponCrowbar, C_BaseHLBludgeonWeapon );
STUB_WEAPON_CLASS( weapon_extinguisher, WeaponExtinguisher, C_HLSelectFireMachineGun );
STUB_WEAPON_CLASS( weapon_flaregun, Flaregun, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_frag, WeaponFrag, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_hmg1, WeaponHMG1, C_HLSelectFireMachineGun );
STUB_WEAPON_CLASS( weapon_iceaxe, WeaponIceAxe, C_BaseHLBludgeonWeapon );
STUB_WEAPON_CLASS( weapon_rpg, WeaponRPG, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_molotov, WeaponMolotov, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_357, Weapon357, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_annabelle, WeaponAnnabelle, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_pistol, WeaponPistol, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_crossbow, WeaponCrossbow, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_icegun, WeaponIcegun, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_weaponizer, WeaponWeaponizer, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_flamethrower, WeaponFlamethrower, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_teleport, WeaponTeleport, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_proto1, WeaponProto1, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_pipebomblauncher, WeaponPipeBombLauncher, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_ep3_gauss, WeaponEP3Gauss, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_egon, WeaponEgon, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_flechettegun, WeaponFlechetteGun, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_alyxgun, WeaponAlyxGun, C_WeaponPistol );
STUB_WEAPON_CLASS( weapon_rollerwand, WeaponRollerWand, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_shotgun, WeaponShotgun, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_slam, Weapon_SLAM, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_smg1, WeaponSMG1, C_HLSelectFireMachineGun );
STUB_WEAPON_CLASS( weapon_smg2, WeaponSMG2, C_HLSelectFireMachineGun );
STUB_WEAPON_CLASS( weapon_sniperrifle, WeaponSniperRifle, C_BaseHLCombatWeapon );
// The active state is sent by the server when a metrocop energizes the baton.
class C_WeaponStunStick : public C_BaseHLBludgeonWeapon
{
 DECLARE_CLASS( C_WeaponStunStick, C_BaseHLBludgeonWeapon );
public:
 DECLARE_CLIENTCLASS();
 DECLARE_PREDICTABLE();
 C_WeaponStunStick() : m_bActive(false), m_glow("effects/stunstick") {}
 int DrawModel( int flags )
 {
  int drawn = BaseClass::DrawModel( flags );
  if ( drawn && m_bActive )
  {
   Vector origin; QAngle angles;
   if ( GetAttachment( 1, origin, angles ) )
   {
    IMaterial *material = m_glow;
    if ( material )
    {
     const float outer[3] = { 0.18f, 0.18f, 0.18f };
     const float inner[3] = { 1.0f, 1.0f, 1.0f };
     materials->Bind( material, this );
     DrawHalo( material, origin, 5.0f, outer );
     DrawHalo( material, origin, 2.5f, inner );
    }
   }
  }
  return drawn;
 }
private:
 bool m_bActive;
 CMaterialReference m_glow;
};
STUB_WEAPON_CLASS_IMPLEMENT( weapon_stunstick, C_WeaponStunStick );
IMPLEMENT_CLIENTCLASS_DT( C_WeaponStunStick, DT_WeaponStunStick, CWeaponStunStick )
 RecvPropInt( RECVINFO( m_bActive ) ),
END_RECV_TABLE()
STUB_WEAPON_CLASS( weapon_thumper, WeaponThumper, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_tripwire, Weapon_Tripwire, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_irifle, WeaponIRifle, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_gauss, WeaponGaussGun, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_manhack, Weapon_Manhack, C_BaseHLCombatWeapon );
STUB_WEAPON_CLASS( weapon_cubemap, WeaponCubemap, C_BaseCombatWeapon );
STUB_WEAPON_CLASS( weapon_hopwire, WeaponHopWire, C_BaseHLCombatWeapon );

//STUB_WEAPON_CLASS( weapon_stickylauncher, WeaponStickyLauncher, C_BaseHLCombatWeapon );

//STUB_WEAPON_CLASS( weapon_physgun, WeaponGravityGun, C_BaseHLCombatWeapon );


