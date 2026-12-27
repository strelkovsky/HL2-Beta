#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "ai_basenpc.h"
#include "fire.h"
#include "sprite.h"
#include "ep3_stream.h"
#include "tier0/memdbgon.h"

static ConVar flameDamage("flamethrower_fire_damage","2");
static ConVar liquidVelocity("flamethrower_liquid_velocity","900");
static ConVar streamDebug("ep3_stream_debug","0");
static const char *s_flame = "sprites/flamelet1.vmt";
static const char *s_drop = "sprites/glow01.vmt";

void PrecacheEP3Streams(CBaseEntity *gun)
{
    gun->PrecacheModel(s_flame);
    gun->PrecacheModel(s_drop);
    UTIL_PrecacheOther("env_fire");
}

static void FuelAt(CBasePlayer *p, const Vector &pos, EP3StreamType kind)
{
    CBaseEntity *pool = NULL;
    float radius = kind == STREAM_FUEL ? 14 : 36;
    while ( (pool = gEntList.FindEntityInSphere(pool,pos,radius)) != NULL )
    {
        if ( !pool->NameMatches("ep3_liquid_fuel") || !pool->ClassMatches("env_sprite") ) continue;
        if ( kind == STREAM_FUEL ) return;
        if ( kind == STREAM_FIRE )
        {
            bool lit = FireSystem_StartFire(pool->GetAbsOrigin(),64,1,7,SF_FIRE_START_ON|SF_FIRE_START_FULL|
                SF_FIRE_SMOKELESS|SF_FIRE_DIE_PERMANENT,p);
            if ( streamDebug.GetBool() ) Msg("Flame ignition %d\n",lit);
        }
        UTIL_Remove(pool);
    }
    if ( kind != STREAM_FUEL || (enginetrace->GetPointContents(pos)&MASK_WATER) ) return;
    CSprite *mark = CSprite::SpriteCreate(s_drop,pos,false);
    if ( !mark ) return;
    mark->SetName(AllocPooledString("ep3_liquid_fuel"));
    mark->SetTransparency(kRenderTransAdd,255,124,32,175,kRenderFxNone);
    mark->SetScale(0.55f);
    mark->FadeAndDie(20);
    if ( streamDebug.GetBool() ) Msg("Flame fuel deposited\n");
}

// Sweep short segments along the jet, so liquids hit the first obstruction on the arc.
void FireEP3Stream(CBasePlayer *p, CBaseEntity *gun, EP3StreamType kind)
{
    const bool hot = kind == STREAM_FIRE;
    const bool water = kind == STREAM_WATER;
    const Vector start = p->Weapon_ShootPosition();
    Vector dir = p->GetAutoaimVector(0);
    Vector velocity = dir * (hot ? 2300 : clamp(liquidVelocity.GetFloat(),100.f,2000.f));
    Vector pos = start;
    const Vector size = hot ? Vector(6,6,6) : Vector(2,2,2);
    const float dt = hot ? 0.02f : 0.05f;
    float remaining = 350;
    for ( int i=0; i<(hot ? 25 : 15); ++i )
    {
        Vector step = velocity*dt;
        if ( hot && step.Length() > remaining ) step = dir*remaining;
        trace_t tr;
        UTIL_TraceHull(pos,pos+step,-size,size,MASK_SHOT|MASK_WATER,p,COLLISION_GROUP_NONE,&tr);
        Vector end = tr.endpos;
        if ( i%2 == 0 && !tr.startsolid )
        {
            CSprite *s = CSprite::SpriteCreate(hot ? s_flame : s_drop,(pos+end)*0.5f,false);
            if ( s )
            {
                s->SetTransparency(kRenderTransAdd,water ? 60 : 255,water ? 180 : 145,water ? 255 : 45,210,kRenderFxNone);
                s->SetScale(hot ? 0.28f+i*0.04f : 0.11f);
                s->SetMoveType(MOVETYPE_FLY);
                s->SetAbsVelocity((end-pos)*6);
                s->FadeAndDie(0.16f);
            }
        }
        if ( tr.fraction < 1 || tr.startsolid )
        {
            if ( tr.startsolid || (tr.contents&MASK_WATER) || (tr.surface.flags&SURF_SKY) ) return;
            if ( water ) FireSystem_ExtinguishInRadius(end,70,0.5f);
            if ( hot && tr.m_pEnt && tr.m_pEnt->m_takedamage != DAMAGE_NO )
            {
                CAI_BaseNPC *npc = tr.m_pEnt->MyNPCPointer();
                if ( npc && npc->IRelationType(p) == D_LI ) return;
                float dist = (end-start).Length();
                float mult = dist < 125 ? 1.2f : 1.f-0.75f*clamp((dist-175)/175,0.f,1.f);
                float dmg = clamp(mult*flameDamage.GetFloat(),1.f,10000.f);
                CTakeDamageInfo hit(gun,p,dmg,DMG_BURN);
                hit.SetDamagePosition(end);
                tr.m_pEnt->TakeDamage(hit);
                if ( streamDebug.GetBool() ) Msg("Flame touch dmg %.1f\n",dmg);
            }
            if ( kind != STREAM_FUEL || tr.plane.normal.z > 0.45f ) FuelAt(p,end,kind);
            return;
        }
        pos = end;
        if ( hot )
        {
            remaining -= step.Length();
            if ( remaining <= 0.01f ) return;
            velocity *= 0.89f;
        }
        else velocity.z -= 600*dt;
    }
}

class CWeaponFlamethrower : public CBaseHLCombatWeapon
{
    DECLARE_CLASS(CWeaponFlamethrower,CBaseHLCombatWeapon);
    DECLARE_SERVERCLASS();
public:
    void Precache()
    {
        BaseClass::Precache();
        PrecacheEP3Streams(this);
        PrecacheScriptSound("Weapon_FlameThrower.FireLoop");
    }
    void StopJet()
    {
        if ( m_running ) StopSound("Weapon_FlameThrower.FireLoop");
        m_running = false;
    }
    bool Holster(CBaseCombatWeapon *next = NULL)
    {
        StopJet();
        return BaseClass::Holster(next);
    }
    void Drop(const Vector &velocity)
    {
        StopJet();
        BaseClass::Drop(velocity);
    }
    void ItemPostFrame()
    {
        CBasePlayer *p = ToBasePlayer(GetOwner());
        if ( !p ) return;
        bool fuel = (p->m_nButtons & IN_ATTACK2) != 0;
        if ( (!fuel && !(p->m_nButtons & IN_ATTACK)) || p->GetWaterLevel() == 3 || !p->GetAmmoCount(m_iPrimaryAmmoType) )
        {
            StopJet();
            WeaponIdle();
            return;
        }
        if ( gpGlobals->curtime < m_flNextPrimaryAttack ) return;
        if ( fuel ) StopJet();
        else if ( !m_running )
        {
            m_running = true;
            EmitSound("Weapon_FlameThrower.FireLoop");
            SendWeaponAnim(ACT_VM_PRIMARYATTACK);
        }
        FireEP3Stream(p,this,fuel ? STREAM_FUEL : STREAM_FIRE);
        p->RemoveAmmo(1,m_iPrimaryAmmoType);
        m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime+0.1f;
        if ( streamDebug.GetBool() ) Msg("Flame %s ammo %d\n",fuel ? "liquid" : "jet",p->GetAmmoCount(m_iPrimaryAmmoType));
    }
private:
    bool m_running;
};

LINK_ENTITY_TO_CLASS(weapon_flamethrower,CWeaponFlamethrower);
PRECACHE_WEAPON_REGISTER(weapon_flamethrower);
IMPLEMENT_SERVERCLASS_ST(CWeaponFlamethrower,DT_WeaponFlamethrower)
END_SEND_TABLE()
