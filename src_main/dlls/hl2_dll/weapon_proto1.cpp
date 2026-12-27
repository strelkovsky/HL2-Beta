#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "ai_basenpc.h"
#include "beam_shared.h"
#include "physics.h"
#include "vstdlib/random.h"
#include "tier0/memdbgon.h"

void StartEntityDissolve( CBaseEntity *subject );
static ConVar proto_debug("proto1_debug","0");
static ConVar proto_rate("weapon_proto1_rate_of_fire","5");
static ConVar proto_mass("weapon_proto1_mass_limit","250");
static ConVar proto_range("weapon_proto1_alt_fire_range","250");
static ConVar proto_delay("weapon_proto1_ping_delay","1");
static ConVar proto_radius("weapon_proto1_ping_radius","1200");
static ConVar proto_depth("weapon_proto1_penetrate_depth","24");
static ConVar proto_echo("weapon_proto1_echo_sound_duration","0.25");

class CWeaponProto1 : public CBaseHLCombatWeapon
{
    DECLARE_CLASS(CWeaponProto1,CBaseHLCombatWeapon);
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    void Precache();
    void ItemPostFrame();
    bool HasAmmo() { return true; } // Secondary fire supplies the ammunition.
    bool HasAnyAmmo() { return true; }
    void PrimaryAttack();
    void SecondaryAttack();
    void Ping(CBasePlayer *player);
    void DissolveHit(const trace_t &tr, CBasePlayer *player);
    int m_ring, m_echoes;
    float m_nextPing, m_nextEcho, m_echoStep;
};
LINK_ENTITY_TO_CLASS(weapon_proto1,CWeaponProto1);
PRECACHE_WEAPON_REGISTER(weapon_proto1);
IMPLEMENT_SERVERCLASS_ST(CWeaponProto1,DT_WeaponProto1)
END_SEND_TABLE()
BEGIN_DATADESC(CWeaponProto1)
    DEFINE_FIELD(CWeaponProto1,m_echoes,FIELD_INTEGER),
    DEFINE_FIELD(CWeaponProto1,m_nextPing,FIELD_TIME),
    DEFINE_FIELD(CWeaponProto1,m_nextEcho,FIELD_TIME),
    DEFINE_FIELD(CWeaponProto1,m_echoStep,FIELD_FLOAT),
END_DATADESC()

void CWeaponProto1::Precache()
{
    BaseClass::Precache();
    m_ring = PrecacheModel("sprites/physbeam.vmt");
    PrecacheScriptSound("Weapon_Proto1.Ping");
    PrecacheScriptSound("Weapon_Proto1.Echo");
    PrecacheScriptSound("Weapon_AR2.NPC_Double");
    PrecacheScriptSound("Weapon_AR2.Single");
}

void CWeaponProto1::ItemPostFrame()
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    if ( m_echoes && gpGlobals->curtime >= m_nextEcho )
    {
        EmitSound("Weapon_Proto1.Echo");
        --m_echoes;
        m_nextEcho += m_echoStep;
    }
    if ( (p->m_nButtons & IN_ATTACK2) && gpGlobals->curtime >= m_flNextSecondaryAttack ) SecondaryAttack();
    else if ( (p->m_nButtons & IN_ATTACK) && gpGlobals->curtime >= m_flNextPrimaryAttack ) PrimaryAttack();
    else WeaponIdle();
}

void CWeaponProto1::DissolveHit(const trace_t &tr, CBasePlayer *player)
{
    CBaseEntity *target = tr.m_pEnt;
    if ( !target || !target->MyNPCPointer() || !target->IsAlive() ) return;
    if ( proto_debug.GetBool() ) Msg("Proto1 bolt hit %s\n",target->GetClassname());
    CTakeDamageInfo info(this,player,target->GetHealth(),DMG_DISSOLVE);
    info.SetDamagePosition(tr.endpos);
    info.SetDamageForce(Vector(0,0,100));
    target->TakeDamage(info);
}

void CWeaponProto1::PrimaryAttack()
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    m_flNextPrimaryAttack = gpGlobals->curtime + 1.f/clamp(proto_rate.GetFloat(),0.1f,60.f);
    if ( !p->GetAmmoCount(m_iPrimaryAmmoType) ) { WeaponSound(EMPTY); return; }
    p->RemoveAmmo(1,m_iPrimaryAmmoType);
    WeaponSound(SINGLE);
    SendWeaponAnim(ACT_VM_PRIMARYATTACK);
    p->SetMuzzleFlashTime(gpGlobals->curtime+0.1f);
    Vector start = p->Weapon_ShootPosition(), dir = p->GetAutoaimVector(0);
    trace_t tr;
    UTIL_TraceLine(start,start+dir*MAX_TRACE_LENGTH,MASK_SHOT,p,COLLISION_GROUP_NONE,&tr);
    p->ViewPunch(QAngle(-1,random->RandomFloat(-1,1),0));
    if ( proto_debug.GetBool() ) Msg("Proto1 fire ammo=%d\n",p->GetAmmoCount(m_iPrimaryAmmoType));
    if ( !tr.m_pEnt || tr.surface.flags & SURF_SKY ) return;
    CBaseEntity *ignore = tr.m_pEnt;
    DissolveHit(tr,p);
    start = tr.endpos + dir;
    if ( !ignore->entindex() )
    {
        float depth = max(0.f,proto_depth.GetFloat());
        UTIL_TraceLine(start,start+dir*depth,MASK_SHOT,p,COLLISION_GROUP_NONE,&tr);
        if ( tr.fractionleftsolid <= 0 || tr.fractionleftsolid >= 1 ) return;
        start += dir * (depth*tr.fractionleftsolid+0.1f);
        ignore = p;
        if ( proto_debug.GetBool() ) Msg("Proto1 penetrated wall\n");
    }
    UTIL_TraceLine(start,start+dir*MAX_TRACE_LENGTH,MASK_SHOT,ignore,COLLISION_GROUP_NONE,&tr);
    DissolveHit(tr,p);
}

void CWeaponProto1::SecondaryAttack()
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    m_flNextSecondaryAttack = gpGlobals->curtime+0.1f;
    Vector start = p->Weapon_ShootPosition();
    trace_t tr;
    UTIL_TraceLine(start,start+p->GetAutoaimVector(0)*proto_range.GetFloat(),MASK_SHOT|CONTENTS_GRATE,p,COLLISION_GROUP_NONE,&tr);
    CBaseEntity *object = tr.m_pEnt;
    if ( object && FClassnameIs(object,"prop_physics") && object->VPhysicsGetObject() )
    {
        if ( object->IsSolidFlagSet(FSOLID_NOT_SOLID) || !object->VPhysicsGetObject()->IsMoveable() ||
             object->VPhysicsGetObject()->GetMass() > proto_mass.GetFloat() ) return;
        if ( p->GiveAmmo(1,"ammo_proto1") <= 0 ) return;
        object->EmitSound("Weapon_AR2.NPC_Double");
        StartEntityDissolve(object);
        m_flNextSecondaryAttack = gpGlobals->curtime+1;
        if ( proto_debug.GetBool() ) Msg("Proto1 consume ammo=%d\n",p->GetAmmoCount(m_iPrimaryAmmoType));
        return;
    }
    if ( gpGlobals->curtime >= m_nextPing ) Ping(p);
}

void CWeaponProto1::Ping(CBasePlayer *player)
{
    float radius = clamp(proto_radius.GetFloat(),1.f,2000.f);
    m_nextPing = gpGlobals->curtime + max(0.1f,proto_delay.GetFloat());
    EmitSound("Weapon_Proto1.Ping");
    CPASFilter filter(player->GetAbsOrigin());
    te->BeamRingPoint(filter,0,player->GetAbsOrigin(),16,radius*2,m_ring,0,0,2,0.5f,64,0,0,255,255,225,128,0);
    m_echoes = 0;
    CAI_BaseNPC **ais = g_AI_Manager.AccessAIs();
    for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
    {
        CAI_BaseNPC *npc = ais[i];
        if ( !npc->IsAlive() || npc->IRelationType(player) == D_LI || npc->Classify() == CLASS_BULLSEYE ||
             (npc->GetAbsOrigin()-player->GetAbsOrigin()).LengthSqr() > radius*radius ) continue;
        ++m_echoes;
        Vector pos = npc->WorldSpaceCenter();
        te->BeamRingPoint(filter,0,pos,4,50,m_ring,0,0,2,0.45f,4,0,0,255,220,85,200,0);
    }
    m_nextEcho = gpGlobals->curtime;
    m_echoStep = proto_echo.GetFloat()/max(1,m_echoes);
    if ( proto_debug.GetBool() ) Msg("Proto1 sonar targets=%d\n",m_echoes);
}
