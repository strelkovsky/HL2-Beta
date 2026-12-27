#include "cbase.h"
#include "basehlcombatweapon.h"
#include "grenade_ar2.h"
#include "player.h"
#include "in_buttons.h"
#include "soundent.h"
#include "tier0/memdbgon.h"

static ConVar pipe_debug("pipebomb_debug","0");

// EP3 derives the remote bomb from the rifle grenade, replacing its
// timed/contact detonation with a bounce and a launcher-controlled fuse.
class CGrenadePipeBomb : public CGrenadeAR2
{
    DECLARE_CLASS(CGrenadePipeBomb,CGrenadeAR2);
    DECLARE_DATADESC();
public:
    void Spawn()
    {
        BaseClass::Spawn();
        SetMoveType(MOVETYPE_FLYGRAVITY,MOVECOLLIDE_FLY_BOUNCE);
        SetTouch(&CGrenadePipeBomb::BombTouch);
        SetThink(&CGrenadePipeBomb::BombThink);
        SetNextThink(gpGlobals->curtime+0.05f);
    }
    void BombThink()
    {
        if ( gpGlobals->curtime >= m_fSpawnTime+0.1f ) m_bIsLive = true;
        if ( !m_launcher && m_bIsLive ) { Detonate(); return; }
        m_danger = min(50.f,m_danger+2.5f);
        CSoundEnt::InsertSound(SOUND_DANGER,GetAbsOrigin()+GetAbsVelocity()*0.5f,m_danger,0.2f,this);
        SetNextThink(gpGlobals->curtime+0.05f);
    }
    void BombTouch(CBaseEntity *other)
    {
        if ( !other->IsSolid() || other == GetOwnerEntity() || other == GetOwner() ) return;
        if ( other->IsPlayer() || other->MyNPCPointer() )
        {
            if ( pipe_debug.GetBool() ) Msg("Pipebomb contact %s\n",other->GetClassname());
            m_bIsLive = true;
            Detonate();
        }
    }
    void Detonate()
    {
        if ( !m_bIsLive || IsMarkedForDeletion() ) return;
        if ( pipe_debug.GetBool() ) Msg("Pipebomb explode time=%.2f\n",gpGlobals->curtime-m_fSpawnTime);
        SetThink(NULL);
        SetTouch(NULL);
        BaseClass::Detonate();
    }
    EHANDLE m_launcher;
    float m_danger;
};

LINK_ENTITY_TO_CLASS(grenade_pipebomb,CGrenadePipeBomb);
BEGIN_DATADESC(CGrenadePipeBomb)
    DEFINE_FIELD(CGrenadePipeBomb,m_launcher,FIELD_EHANDLE),
    DEFINE_FIELD(CGrenadePipeBomb,m_danger,FIELD_FLOAT),
    DEFINE_FUNCTION(CGrenadePipeBomb,BombTouch),
    DEFINE_FUNCTION(CGrenadePipeBomb,BombThink),
END_DATADESC()

class CWeaponPipeBombLauncher : public CBaseHLCombatWeapon
{
    DECLARE_CLASS(CWeaponPipeBombLauncher,CBaseHLCombatWeapon);
    DECLARE_SERVERCLASS();
public:
    void Precache()
    {
        BaseClass::Precache();
        UTIL_PrecacheOther("grenade_pipebomb");
        PrecacheScriptSound("Weapon_SMG1.Double");
    }
    bool HasAmmo()
    {
        return BaseClass::HasAmmo() || FindBomb(NULL);
    }
    CGrenadePipeBomb *FindBomb(CGrenadePipeBomb *p)
    {
        while ( (p = static_cast<CGrenadePipeBomb *>(gEntList.FindEntityByClassname(p,"grenade_pipebomb"))) != NULL )
            if ( !p->IsMarkedForDeletion() && p->m_launcher.Get() == this ) return p;
        return NULL;
    }
    void ItemPostFrame()
    {
        CBasePlayer *p = ToBasePlayer(GetOwner());
        if ( !p ) return;
        if ( (p->m_nButtons & IN_ATTACK2) && gpGlobals->curtime >= m_flNextSecondaryAttack ) SecondaryAttack();
        else if ( (p->m_nButtons & IN_ATTACK) && gpGlobals->curtime >= m_flNextPrimaryAttack ) PrimaryAttack();
        else WeaponIdle();
    }
    void PrimaryAttack()
    {
        CBasePlayer *p = ToBasePlayer(GetOwner());
        if ( !p ) return;
        if ( p->GetWaterLevel() == 3 || p->GetAmmoCount(m_iPrimaryAmmoType) <= 0 )
        {
            WeaponSound(EMPTY);
            m_flNextPrimaryAttack = gpGlobals->curtime+0.5f;
            return;
        }
        Vector forward;
        p->EyeVectors(&forward);
        CGrenadePipeBomb *bomb = static_cast<CGrenadePipeBomb *>(Create("grenade_pipebomb",p->Weapon_ShootPosition(),p->EyeAngles(),p));
        if ( !bomb ) return;
        bomb->m_launcher = this;
        bomb->SetOwner(p);
        bomb->SetAbsVelocity(forward * 1000.f);
        bomb->SetLocalAngularVelocity(RandomAngle(-400,400));
        p->RemoveAmmo(1,m_iPrimaryAmmoType);
        WeaponSound(SINGLE);
        SendWeaponAnim(ACT_VM_SECONDARYATTACK);
        p->ViewPunch(QAngle(-8,0,0));
        CSoundEnt::InsertSound(SOUND_COMBAT,GetAbsOrigin(),1000,0.2f,p);
        m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime+1;
        if ( pipe_debug.GetBool() ) Msg("Pipebomb launch ammo=%d\n",p->GetAmmoCount(m_iPrimaryAmmoType));
    }
    void SecondaryAttack()
    {
        // Detonation can remove other bombs in the same frame.
        CUtlVector<EHANDLE> bombs;
        for ( CGrenadePipeBomb *bomb = FindBomb(NULL); bomb; bomb = FindBomb(bomb) )
        {
            EHANDLE handle = bomb;
            bombs.AddToTail(handle);
        }
        for ( int i = 0; i < bombs.Count(); ++i )
            if ( bombs[i] ) static_cast<CGrenadePipeBomb *>(bombs[i].Get())->Detonate();
        if ( pipe_debug.GetBool() ) Msg("Pipebomb remote count=%d\n",bombs.Count());
        m_flNextSecondaryAttack = gpGlobals->curtime+0.3f;
    }
};

LINK_ENTITY_TO_CLASS(weapon_pipebomblauncher,CWeaponPipeBombLauncher);
PRECACHE_WEAPON_REGISTER(weapon_pipebomblauncher);
IMPLEMENT_SERVERCLASS_ST(CWeaponPipeBombLauncher,DT_WeaponPipeBombLauncher)
END_SEND_TABLE()
