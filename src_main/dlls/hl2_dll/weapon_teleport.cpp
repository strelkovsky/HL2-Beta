#include "cbase.h"
#include "basehlcombatweapon.h"
#include "in_buttons.h"
#include "player.h"
#include "movevars_shared.h"
#include "ep3_flechette.h"
#include "IEffects.h"
#include "shake.h"
#include "tier0/memdbgon.h"

static ConVar tp_debug("teleport_debug","0");
static ConVar tp_velocity("sk_teleport_projectile_vel","1000");
static ConVar tp_arc("sk_teleport_projectile_arc","5");
static ConVar tp_limit("sk_teleport_projectile_max_dist","1024");
static ConVar tp_timeout("sk_teleport_projectile_max_time","3.5");
static ConVar tp_recall("sk_teleport_projectile_revoke_allow","0.2");
static ConVar tp_charge("sk_teleport_projectile_rechargetime","3");
static ConVar tp_drop("sk_teleport_projectile_bounce_down","3");
static ConVar tp_bounce("sk_teleport_projectile_bounce_velf","0.5");
static ConVar tp_speed("sk_teleport_projectile_opt_velf","0.3");
static ConVar tp_radius("sk_teleport_projectile_opt_radius","30");
static ConVar tp_look("sk_teleport_projectile_opt_lookat","0");
static ConVar tp_angles("sk_teleport_projectile_ang_limit","0");
static ConVar tp_min("sk_teleport_projectile_ang_min","-45");
static ConVar tp_max("sk_teleport_projectile_ang_max","45");

#define TP_MODEL "models/weapons/ar2_grenade.mdl"

class CTeleportProjectile : public CBaseAnimating
{
    DECLARE_CLASS(CTeleportProjectile,CBaseAnimating);
    DECLARE_DATADESC();
public:
    void Launch(CBasePlayer *p, const Vector &dir);
    void Step();
    void Reset(const char *reason);
    void Land(CBasePlayer *p);
    bool Valid(CBasePlayer *p, const Vector &dest);
    Vector m_speed;
    float m_last, m_expire;
    bool m_limited;
};

LINK_ENTITY_TO_CLASS(teleport_projectile,CTeleportProjectile);
BEGIN_DATADESC(CTeleportProjectile)
    DEFINE_FIELD(CTeleportProjectile,m_speed,FIELD_VECTOR),
    DEFINE_FIELD(CTeleportProjectile,m_last,FIELD_TIME),
    DEFINE_FIELD(CTeleportProjectile,m_expire,FIELD_TIME),
    DEFINE_FIELD(CTeleportProjectile,m_limited,FIELD_BOOLEAN),
    DEFINE_FUNCTION(CTeleportProjectile,Step),
END_DATADESC()

void CTeleportProjectile::Launch(CBasePlayer *p, const Vector &dir)
{
    SetModel(TP_MODEL);
    SetOwnerEntity(p);
    SetSolid(SOLID_NONE);
    SetMoveType(MOVETYPE_NONE);
    SetRenderColor(80,185,255);
    UTIL_SetOrigin(this,p->Weapon_ShootPosition());
    m_speed = dir * clamp(tp_velocity.GetFloat(),1.f,4000.f);
    m_last = gpGlobals->curtime;
    m_expire = m_last + max(0.1f,tp_timeout.GetFloat());
    AttachDartTrail(this,false);
    SetThink(&CTeleportProjectile::Step);
    SetNextThink(gpGlobals->curtime);
}

void CTeleportProjectile::Reset(const char *reason)
{
    if ( tp_debug.GetBool() ) Msg("Teleport end %s\n",reason);
    g_pEffects->Sparks(GetAbsOrigin());
    SetThink(NULL);
    UTIL_Remove(this);
}

// Sweep the small projectile at fixed substeps. A blocked landing must
// never move the player into another room through a thin wall.
void CTeleportProjectile::Step()
{
    CBasePlayer *p = ToBasePlayer(GetOwnerEntity());
    if ( !p || !p->IsAlive() || p->GetVehicle() || gpGlobals->curtime >= m_expire )
    {
        Reset("expired");
        return;
    }
    const Vector box(3,3,3);
    float remaining = min(0.25f,gpGlobals->curtime-m_last);
    m_last = gpGlobals->curtime;
    while ( remaining > 0 )
    {
        float dt = min(remaining,0.01f);
        remaining -= dt;
        Vector from = GetAbsOrigin();
        Vector end = from + m_speed*dt;
        m_speed.z -= sv_gravity.GetFloat()*dt;
        trace_t tr;
        UTIL_TraceHull(from,end,-box,box,MASK_PLAYERSOLID,p,COLLISION_GROUP_NONE,&tr);
        if ( tr.startsolid || (tr.surface.flags & SURF_SKY) ) { Reset("blocked"); return; }
        UTIL_SetOrigin(this,tr.endpos);
        if ( tr.fraction < 1 )
        {
            if ( tr.plane.normal.z > 0.87f ) { Land(p); return; }
            Vector normal = tr.plane.normal;
            float speed = VectorNormalize(m_speed);
            m_speed -= normal * (2*DotProduct(normal,m_speed));
            m_speed.z -= tp_drop.GetFloat();
            VectorNormalize(m_speed);
            m_speed *= speed * clamp(tp_bounce.GetFloat(),0.f,1.f);
            UTIL_SetOrigin(this,tr.endpos+normal*0.5f);
            if ( tp_debug.GetBool() ) Msg("Teleport rebound\n");
        }
        if ( !m_limited && (GetAbsOrigin()-p->GetAbsOrigin()).Length() >= tp_limit.GetFloat() )
        {
            m_speed.Init();
            m_limited = true;
        }
    }
    SetNextThink(gpGlobals->curtime);
}

bool CTeleportProjectile::Valid(CBasePlayer *p,const Vector &dest)
{
    trace_t tr;
    UTIL_TraceLine(GetAbsOrigin(),dest,MASK_PLAYERSOLID,p,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction < 1 ) return false;
    UTIL_TraceHull(dest,dest,VEC_HULL_MIN,VEC_HULL_MAX,MASK_PLAYERSOLID,p,COLLISION_GROUP_PLAYER_MOVEMENT,&tr);
    return !tr.startsolid && !tr.allsolid;
}

void CTeleportProjectile::Land(CBasePlayer *p)
{
    Vector pos = GetAbsOrigin();
    Vector out = p->GetAbsOrigin()-pos;
    out.z = 0;
    if ( VectorNormalize(out) < 0.01f ) out.Init(1,0,0);
    Vector dest = pos+out;
    bool valid = Valid(p,dest);
    for ( int z = 1; !valid && z >= 0; --z )
        for ( int i = 1; !valid && i <= 8; ++i )
        {
            float angle = DEG2RAD((i/2)*45*(i%2 ? 1 : -1));
            Vector offset(out.x*cosf(angle)-out.y*sinf(angle),out.y*cosf(angle)+out.x*sinf(angle),0);
            dest = pos+offset*clamp(tp_radius.GetFloat(),1.f,96.f)+Vector(0,0,12*z);
            valid = Valid(p,dest);
        }
    if ( !valid ) { Reset("no room"); return; }
    Vector velocity = m_speed * tp_speed.GetFloat();
    QAngle look = p->EyeAngles();
    if ( tp_look.GetInt() == 2 ) VectorAngles(m_speed,look);
    else if ( tp_look.GetInt() == 1 ) VectorAngles(p->GetAbsOrigin()-dest,look);
    if ( tp_debug.GetBool() ) Msg("Teleport landed %.1f %.1f %.1f\n",dest.x,dest.y,dest.z);
    p->Teleport(&dest,&look,&velocity);
    UTIL_ScreenShake(dest,15,150,1,384,SHAKE_START);
    EmitSound("NPC_Hunter.FlechetteExplode");
    Reset("success");
}

class CWeaponTeleport : public CBaseHLCombatWeapon
{
    DECLARE_CLASS(CWeaponTeleport,CBaseHLCombatWeapon);
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    CHandle<CTeleportProjectile> m_ball;
    void Precache()
    {
        BaseClass::Precache();
        PrecacheModel(TP_MODEL);
        PrecacheModel(EP3_DART_TRAIL);
        PrecacheScriptSound("Weapon_PhysCannon.Launch");
        PrecacheScriptSound("NPC_Hunter.FlechetteExplode");
    }
    void ItemPostFrame()
    {
        CBasePlayer *p = ToBasePlayer(GetOwner());
        if ( !p ) return;
        if ( (p->m_afButtonPressed & IN_ATTACK) && gpGlobals->curtime >= m_flNextPrimaryAttack )
            PrimaryAttack();
        else WeaponIdle();
    }
    void PrimaryAttack()
    {
        CBasePlayer *p = ToBasePlayer(GetOwner());
        if ( !p || p->GetVehicle() ) return;
        if ( m_ball )
        {
            m_ball->Reset("recalled");
            m_ball = NULL;
            return;
        }
        if ( gpGlobals->curtime < m_flNextSecondaryAttack ) return;
        QAngle angle = p->EyeAngles();
        angle.x = AngleNormalize(angle.x)-tp_arc.GetFloat();
        if ( tp_angles.GetBool() ) angle.x = clamp(angle.x,-tp_max.GetFloat(),-tp_min.GetFloat());
        Vector dir;
        AngleVectors(angle,&dir);
        m_ball = static_cast<CTeleportProjectile *>(CreateEntityByName("teleport_projectile"));
        if ( !m_ball ) return;
        m_ball->Launch(p,dir);
        m_flNextPrimaryAttack = gpGlobals->curtime + tp_recall.GetFloat();
        m_flNextSecondaryAttack = gpGlobals->curtime + tp_charge.GetFloat();
        WeaponSound(SINGLE);
        SendWeaponAnim(ACT_VM_PRIMARYATTACK);
        if ( tp_debug.GetBool() ) Msg("Teleport launch\n");
    }
};
LINK_ENTITY_TO_CLASS(weapon_teleport,CWeaponTeleport);
PRECACHE_WEAPON_REGISTER(weapon_teleport);
IMPLEMENT_SERVERCLASS_ST(CWeaponTeleport,DT_WeaponTeleport)
END_SEND_TABLE()
BEGIN_DATADESC(CWeaponTeleport)
    DEFINE_FIELD(CWeaponTeleport,m_ball,FIELD_EHANDLE),
END_DATADESC()
