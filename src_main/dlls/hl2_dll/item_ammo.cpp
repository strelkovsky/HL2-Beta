//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: The various ammo types for HL2	
//
//=============================================================================

#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "items.h"
#include "ammodef.h"
#include "weapon_parse.h"


// Orange Box scales ammunition picked up from the world, not weapon reloads.
static int GiveSkillAdjustedAmmo( CBasePlayer *player, float count, const char *name )
{
    const int ammoType = GetAmmoDef()->Index( name );
    if ( ammoType < 0 ) return 0;
    count = max( 1.0f, count * g_pGameRules->GetAmmoQuantityScale( ammoType ) );
    return player->GiveAmmo( count, ammoType );
}

// The release .357 pickup contains six rounds.
class CItem_Box357Rounds : public CItem
{
public:
	DECLARE_CLASS( CItem_Box357Rounds, CItem );
	void Precache() { engine->PrecacheModel( "models/items/357ammo.mdl" ); }
	void Spawn() { Precache(); SetModel( "models/items/357ammo.mdl" ); BaseClass::Spawn(); }
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if ( GiveSkillAdjustedAmmo( pPlayer, 6, "357" ) )
		{
			UTIL_Remove( this );
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS( item_ammo_357, CItem_Box357Rounds );

class CItem_BoxXBowRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxXBowRounds, CItem );

	void Precache( void )
	{
		engine->PrecacheModel( "models/items/crossbowrounds.mdl");
	}

	void Spawn( void )
	{
		Precache( );
		SetModel( "models/items/crossbowrounds.mdl");
		BaseClass::Spawn( );
	}

	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, 6, "XBowBolt" ))
		{
			if ( g_pGameRules->ItemShouldRespawn( this ) == GR_ITEM_RESPAWN_NO )
			{
				UTIL_Remove(this);
			}
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_ammo_crossbow, CItem_BoxXBowRounds);

class CItem_AR2AltFireRound : public CItem
{
public:
	DECLARE_CLASS( CItem_AR2AltFireRound, CItem );

	void Precache( void )
	{

		engine->PrecacheModel( "models/items/combine_rifle_ammo01.mdl");
	}

	void Spawn( void )
	{
		Precache( );
		SetModel( "models/items/combine_rifle_ammo01.mdl");
		BaseClass::Spawn( );
	}

	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, 1, "AR2AltFire" ) )
		{
			if ( g_pGameRules->ItemShouldRespawn( this ) == GR_ITEM_RESPAWN_NO )
			{
				UTIL_Remove(this);
			}
			return true;
		}
		return false;
	}
};

LINK_ENTITY_TO_CLASS( item_ammo_ar2_altfire, CItem_AR2AltFireRound );

// ========================================================================
//	>> BoxSRounds
// ========================================================================
#define SIZE_BOX_SROUNDS 20

class CItem_BoxSRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxSRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/boxsrounds.mdl" );
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/boxsrounds.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_BOX_SROUNDS, "SmallRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_box_srounds, CItem_BoxSRounds);

// ========================================================================
//	>> LargeBoxSRounds
// ========================================================================
#define SIZE_LARGE_BOX_SROUNDS 100

class CItem_LargeBoxSRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_LargeBoxSRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/largeboxsrounds.mdl" );
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/largeboxsrounds.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_LARGE_BOX_SROUNDS, "SmallRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_large_box_srounds, CItem_LargeBoxSRounds);

// ========================================================================
//	>> BoxMRounds
// ========================================================================
#define SIZE_BOX_MROUNDS 20

class CItem_BoxMRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxMRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/boxmrounds.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/boxmrounds.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_BOX_MROUNDS, "MediumRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_box_mrounds, CItem_BoxMRounds);

// ========================================================================
//	>> LargeBoxMRounds
// ========================================================================
#define SIZE_LARGE_BOX_MROUNDS 100

class CItem_LargeBoxMRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_LargeBoxMRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/largeboxmrounds.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/largeboxmrounds.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_LARGE_BOX_MROUNDS, "MediumRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_large_box_mrounds, CItem_LargeBoxMRounds);

// ========================================================================
//	>> FlareRound
// ========================================================================
class CItem_FlareRound : public CItem
{
public:
	DECLARE_CLASS( CItem_FlareRound, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/flare.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/flare.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, 1, "FlareRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_flare_round, CItem_FlareRound);

// ========================================================================
//	>> BoxFlareRounds
// ========================================================================
#define SIZE_BOX_FLARE_ROUNDS 5

class CItem_BoxFlareRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxFlareRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/boxflares.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/boxflares.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_BOX_FLARE_ROUNDS, "FlareRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_box_flare_rounds, CItem_BoxFlareRounds);

// ========================================================================
//	>> ML_Grenade
// ========================================================================
class CItem_ML_Grenade : public CItem
{
public:
	DECLARE_CLASS( CItem_ML_Grenade, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/weapons/w_missile_closed.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/weapons/w_missile_closed.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, 1, "ML_Grenade" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_ml_grenade, CItem_ML_Grenade);
LINK_ENTITY_TO_CLASS(item_rpg_round, CItem_ML_Grenade);

// ========================================================================
//	>> AR2_Grenade
// ========================================================================
class CItem_AR2_Grenade : public CItem
{
public:
	DECLARE_CLASS( CItem_AR2_Grenade, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/ar2_grenade.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/ar2_grenade.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, 1, "AR2_Grenade" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_ar2_grenade, CItem_AR2_Grenade);
// Release maps use this name for the same grenade pickup.
LINK_ENTITY_TO_CLASS(item_ammo_smg1_grenade, CItem_AR2_Grenade);

// ========================================================================
//	>> BoxSniperRounds
// ========================================================================
#define SIZE_BOX_SNIPER_ROUNDS 10

class CItem_BoxSniperRounds : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxSniperRounds, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/boxsniperrounds.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/boxsniperrounds.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_BOX_SNIPER_ROUNDS, "SniperRound" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_box_sniper_rounds, CItem_BoxSniperRounds);


// ========================================================================
//	>> BoxBuckshot
// ========================================================================
#define SIZE_BOX_BUCKSHOT 20

class CItem_BoxBuckshot : public CItem
{
public:
	DECLARE_CLASS( CItem_BoxBuckshot, CItem );

	void Spawn( void )
	{ 
		Precache( );
		SetModel( "models/items/boxbuckshot.mdl");
		BaseClass::Spawn( );
	}
	void Precache( void )
	{
		engine->PrecacheModel ("models/items/boxbuckshot.mdl");
	}
	bool MyTouch( CBasePlayer *pPlayer )
	{
		if (GiveSkillAdjustedAmmo( pPlayer, SIZE_BOX_BUCKSHOT, "Buckshot" ))
		{
			UTIL_Remove(this);	
			return true;
		}
		return false;
	}
};
LINK_ENTITY_TO_CLASS(item_box_buckshot, CItem_BoxBuckshot);
// Release-map ammo entities. Resolve the ammo name from the installed weapon
// script, because the beta and release use different ammunition names.
struct RetailAmmoPickup
{
    const char *entityName;
    const char *model;
    const char *weapon;
    int count;
};
static const RetailAmmoPickup kRetailAmmoPickups[] =
{
    { "item_ammo_pistol",       "models/items/boxsrounds.mdl", "weapon_pistol", 20 },
    { "item_ammo_pistol_large", "models/items/boxsrounds.mdl", "weapon_pistol", 100 },
    { "item_ammo_smg1",         "models/items/boxmrounds.mdl", "weapon_smg1", 45 },
    { "item_ammo_smg1_large",   "models/items/boxmrounds.mdl", "weapon_smg1", 225 },
    { "item_ammo_ar2",          "models/items/combine_rifle_cartridge01.mdl", "weapon_ar2", 20 },
    { "item_ammo_ar2_large",    "models/items/combine_rifle_cartridge01.mdl", "weapon_ar2", 100 },
    { "item_ammo_357_large",    "models/items/357ammobox.mdl", "weapon_357", 20 },
};
class CItem_RetailAmmo : public CItem
{
    DECLARE_CLASS( CItem_RetailAmmo, CItem );
    const RetailAmmoPickup *Pickup()
    {
        // Retail maps still use both original names for AR2 cartridges.
        const char *name = GetClassname();
        if ( FClassnameIs( this, "item_box_lrounds" ) ) name = "item_ammo_ar2";
        if ( FClassnameIs( this, "item_large_box_lrounds" ) ) name = "item_ammo_ar2_large";
        for ( int i=0; i<ARRAYSIZE(kRetailAmmoPickups); ++i )
            if ( !Q_stricmp( name, kRetailAmmoPickups[i].entityName ) ) return &kRetailAmmoPickups[i];
        return NULL;
    }
public:
    void Precache()
    {
        const RetailAmmoPickup *item = Pickup();
        if ( item ) engine->PrecacheModel( item->model );
    }
    void Spawn()
    {
        const RetailAmmoPickup *item = Pickup();
        if ( !item ) { UTIL_Remove(this); return; }
        Precache(); SetModel( item->model ); BaseClass::Spawn();
    }
    bool MyTouch( CBasePlayer *player )
    {
        const RetailAmmoPickup *item = Pickup();
        if ( !item || !player ) return false;
        WEAPON_FILE_INFO_HANDLE handle = GetInvalidWeaponInfoHandle();
        if ( !ReadWeaponDataFromFileForSlot( filesystem, item->weapon, &handle ) ) return false;
        FileWeaponInfo_t *info = GetFileWeaponInfoFromHandle( handle );
        if ( !info || !info->szAmmo1[0] || !Q_stricmp(info->szAmmo1, "none") ) return false;
        if ( !GiveSkillAdjustedAmmo( player, item->count, info->szAmmo1 ) ) return false;
        UTIL_Remove( this );
        return true;
    }
};
LINK_ENTITY_TO_CLASS( item_ammo_pistol, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_pistol_large, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_smg1, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_smg1_large, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_box_lrounds, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_large_box_lrounds, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_ar2, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_ar2_large, CItem_RetailAmmo );
LINK_ENTITY_TO_CLASS( item_ammo_357_large, CItem_RetailAmmo );
