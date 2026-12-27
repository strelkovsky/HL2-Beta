#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "vstdlib/random.h"
#include "ep3_flechette.h"
#include "IEffects.h"
#include "shake.h"
#include "gamerules.h"
#include "soundent.h"
#include "tier0/memdbgon.h"

static ConVar flechette_debug( "flechette_debug", "0" );
static ConVar flBurst( "sk_flechettegun_projectiles_burst", "6" );
static ConVar flRate( "sk_flechettegun_projectiles_rate", "0.05" );
static ConVar flCycle( "sk_flechettegun_projectiles_cycle", "2" );
static ConVar flDelay( "sk_flechettegun_projectiles_det_delay", "0.30" );
static ConVar flInterval( "sk_flechettegun_projectiles_det_rate", "0.14" );
static ConVar flGravity( "sk_flechettegun_projectiles_gravity", "0.5" );
static ConVar flVelocity( "sk_flechettegun_projectiles_vel", "800" );
static ConVar flArc( "sk_flechettegun_projectiles_arc", "10" );
static ConVar flDamage( "sk_flechettegun_projectiles_hit_dmg", "3" );
static ConVar flBlast( "sk_flechettegun_projectiles_explode_dmg", "25" );
static ConVar flRadius( "sk_flechettegun_projectiles_explode_radius", "100" );
static ConVar flWarn( "sk_flechettegun_projectiles_warn", "10" );
static ConVar flRemote( "sk_flechettegun_projectiles_remotedet", "1" );
static ConVar flAir( "sk_flechettegun_projectiles_explode_inair", "1" );

class CFlechetteProjectile : public CBaseAnimating
{
    DECLARE_CLASS( CFlechetteProjectile, CBaseAnimating );
    DECLARE_DATADESC();
public:
    void Spawn();
    void Impact( CBaseEntity *target );
    void Warn();
    void Explode();
    EHANDLE m_gun;
    int m_order;
    bool m_stuck, m_spent;
};

LINK_ENTITY_TO_CLASS( flechette_projectile, CFlechetteProjectile );
BEGIN_DATADESC( CFlechetteProjectile )
    DEFINE_FIELD( CFlechetteProjectile, m_gun, FIELD_EHANDLE ),
    DEFINE_FIELD( CFlechetteProjectile, m_order, FIELD_INTEGER ),
    DEFINE_FIELD( CFlechetteProjectile, m_stuck, FIELD_BOOLEAN ),
    DEFINE_FIELD( CFlechetteProjectile, m_spent, FIELD_BOOLEAN ),
    DEFINE_FUNCTION( CFlechetteProjectile, Impact ),
    DEFINE_FUNCTION( CFlechetteProjectile, Warn ),
    DEFINE_FUNCTION( CFlechetteProjectile, Explode ),
END_DATADESC()

void CFlechetteProjectile::Spawn()
{
    SetModel( EP3_DART_MODEL );
    SetSolid( SOLID_BBOX );
    UTIL_SetSize( this, -Vector(1,1,1), Vector(1,1,1) );
    SetMoveType( flGravity.GetFloat() > 0 ? MOVETYPE_FLYGRAVITY : MOVETYPE_FLY, MOVECOLLIDE_FLY_CUSTOM );
    SetGravity( flGravity.GetFloat() );
    SetTouch( &CFlechetteProjectile::Impact );
    AttachDartTrail( this, false );
    SetThink( &CBaseEntity::SUB_Remove );
    SetNextThink( gpGlobals->curtime + 15 );
}

void CFlechetteProjectile::Impact( CBaseEntity *target )
{
    if ( m_stuck || m_spent || target == GetOwnerEntity() || FClassnameIs(target,"flechette_projectile")
        || target->IsSolidFlagSet(FSOLID_VOLUME_CONTENTS | FSOLID_TRIGGER) ) return;
    trace_t tr = GetTouchTrace();
    if ( tr.surface.flags & SURF_SKY ) { m_spent = true; UTIL_Remove(this); return; }
    bool flesh = target->MyNPCPointer() || target->IsPlayer();
    Vector dir = GetAbsVelocity();
    VectorNormalize(dir);
    if ( target->m_takedamage == DAMAGE_YES )
    {
        CTakeDamageInfo info( this, GetOwnerEntity(), flDamage.GetFloat(), DMG_NEVERGIB | DMG_DISSOLVE );
        info.SetDamagePosition( tr.endpos );
        info.SetDamageForce( dir * 100.f );
        target->TakeDamage(info);
        if ( target->GetCollisionGroup() == COLLISION_GROUP_BREAKABLE_GLASS && target->GetHealth() <= 0 ) return;
    }
    m_stuck = true;
    SetTouch(NULL);
    SetSolid(SOLID_NONE);
    SetAbsVelocity(vec3_origin);
    SetMoveType(MOVETYPE_NONE);
    EmitSound( flesh ? "NPC_Hunter.FlechetteHitBody" : "NPC_Hunter.FlechetteHitWorld" );
    if ( target->entindex() != 0 && !target->IsMarkedForDeletion() && target->GetMoveType() != MOVETYPE_NONE )
        SetParent(target);
    if ( flechette_debug.GetBool() )
        Msg( "Flechette stick #%d %s\n", m_order, target->GetClassname() );
    SetThink(&CFlechetteProjectile::Warn);
    SetNextThink( gpGlobals->curtime + max(0.05f,flWarn.GetFloat()) );
}

void CFlechetteProjectile::Warn()
{
    EmitSound("NPC_Hunter.FlechettePreExplode");
    CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 150, 0.5f, this );
    bool remote = flRemote.GetBool() && m_gun && GetOwnerEntity();
    if ( !remote ) SetThink(&CFlechetteProjectile::Explode);
    SetNextThink( gpGlobals->curtime + max(0.05f,flWarn.GetFloat()) * (remote ? 2 : 1) );
}

void CFlechetteProjectile::Explode()
{
    if ( m_spent ) return;
    m_spent = true;
    SetTouch(NULL);
    SetSolid(SOLID_NONE);
    SetAbsVelocity(vec3_origin);
    SetMoveType(MOVETYPE_NONE);
    Vector pos = GetAbsOrigin();
    EmitSound("NPC_Hunter.FlechetteExplode");
    g_pEffects->Sparks(pos,3,2);
    UTIL_ScreenShake(pos,5,150,1,384,SHAKE_START);
    if ( flechette_debug.GetBool() )
        Msg( "Flechette burst #%d %s\n", m_order, m_stuck ? "attached" : "air" );
    CBaseEntity *owner = GetOwnerEntity();
    RadiusDamage( CTakeDamageInfo(this,owner ? owner : this,flBlast.GetFloat(),DMG_BLAST),
        pos, max(1.f,flRadius.GetFloat()), CLASS_NONE );
    m_fEffects |= EF_NODRAW;
    SetThink(&CBaseEntity::SUB_Remove);
    SetNextThink(gpGlobals->curtime+0.1f);
}

class CWeaponFlechetteGun : public CBaseHLCombatWeapon
{
    DECLARE_CLASS( CWeaponFlechetteGun, CBaseHLCombatWeapon );
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    void Precache();
    void ItemPostFrame();
    void PrimaryAttack();
    void SecondaryAttack();
    void VolleyThink();
    void ChainThink();
    CFlechetteProjectile *Oldest( bool eligibleOnly, int *count = NULL );
    int m_remaining, m_total, m_order;
    bool m_chain;
    float m_next;
};

LINK_ENTITY_TO_CLASS( weapon_flechettegun, CWeaponFlechetteGun );
PRECACHE_WEAPON_REGISTER( weapon_flechettegun );
IMPLEMENT_SERVERCLASS_ST( CWeaponFlechetteGun, DT_WeaponFlechetteGun )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponFlechetteGun )
    DEFINE_FIELD( CWeaponFlechetteGun, m_remaining, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponFlechetteGun, m_total, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponFlechetteGun, m_order, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponFlechetteGun, m_chain, FIELD_BOOLEAN ),
    DEFINE_FIELD( CWeaponFlechetteGun, m_next, FIELD_TIME ),
    DEFINE_FUNCTION( CWeaponFlechetteGun, VolleyThink ),
    DEFINE_FUNCTION( CWeaponFlechetteGun, ChainThink ),
END_DATADESC()

void CWeaponFlechetteGun::Precache()
{
    BaseClass::Precache();
    PrecacheModel(EP3_DART_MODEL);
    PrecacheModel(EP3_DART_TRAIL);
    PrecacheScriptSound("NPC_Hunter.FlechetteShoot");
    PrecacheScriptSound("NPC_Hunter.FlechetteHitBody");
    PrecacheScriptSound("NPC_Hunter.FlechetteHitWorld");
    PrecacheScriptSound("NPC_Hunter.FlechettePreExplode");
    PrecacheScriptSound("NPC_Hunter.FlechetteExplode");
}

CFlechetteProjectile *CWeaponFlechetteGun::Oldest( bool eligibleOnly, int *count )
{
    CFlechetteProjectile *first = NULL;
    CBaseEntity *e = NULL;
    if ( count ) *count = 0;
    while ( (e = gEntList.FindEntityByClassname(e,"flechette_projectile")) != NULL )
    {
        CFlechetteProjectile *p = static_cast<CFlechetteProjectile *>(e);
        if ( p->m_gun.Get() != this || p->m_spent || p->IsMarkedForDeletion() ) continue;
        if ( eligibleOnly && !p->m_stuck && !flAir.GetBool() ) continue;
        if ( !first || p->m_order < first->m_order ) first = p;
        if ( count ) ++*count;
    }
    return first;
}

void CWeaponFlechetteGun::ItemPostFrame()
{
    CBasePlayer *player = ToBasePlayer(GetOwner());
    if ( !player || m_remaining || m_chain ) return;
    if ( (player->m_nButtons & IN_ATTACK2) && gpGlobals->curtime >= m_flNextSecondaryAttack ) SecondaryAttack();
    else if ( (player->m_nButtons & IN_ATTACK) && gpGlobals->curtime >= m_flNextPrimaryAttack ) PrimaryAttack();
    else WeaponIdle();
}

void CWeaponFlechetteGun::PrimaryAttack()
{
    if ( !GetOwner() || m_chain || m_remaining ) return;
    m_remaining = m_total = clamp(flBurst.GetInt(),1,60);
    m_next = gpGlobals->curtime;
    m_flNextPrimaryAttack = m_next + max(0.1f,flCycle.GetFloat());
    m_flNextSecondaryAttack = m_next + max(0.f,flDelay.GetFloat());
    VolleyThink();
}

void CWeaponFlechetteGun::VolleyThink()
{
    CBasePlayer *player = ToBasePlayer(GetOwner());
    if ( !player || !player->IsAlive() || player->GetActiveWeapon() != this ) m_remaining = 0;
    int bias = 0;
    while ( (bias+1)*(bias+1) < m_total ) ++bias;
    int span = 2*bias+1;
    while ( m_remaining && m_next <= gpGlobals->curtime )
    {
        int count;
        Oldest(false,&count);
        if ( count >= 60 || gEntList.NumberOfEntities() >= MAX_EDICTS-64 )
        {
            WeaponSound(EMPTY);
            m_remaining = 0;
            break;
        }
        int index = m_total - m_remaining;
        int x = index/span, y = index%span;
        Vector origin = player->Weapon_ShootPosition();
        origin.x += 5 * ((x+1)/2) * (x%2 ? 1 : -1);
        origin.y += 5 * ((y+1)/2) * (y%2 ? 1 : -1);
        QAngle angles = player->EyeAngles();
        angles.x -= flArc.GetFloat();
        if ( index )
        {
            angles.x += random->RandomFloat(-2.49f,2.49f);
            angles.y += random->RandomFloat(-2.49f,2.49f);
        }
        Vector forward;
        AngleVectors(angles,&forward);
        CFlechetteProjectile *p = static_cast<CFlechetteProjectile *>(CreateEntityByName("flechette_projectile"));
        if ( !p ) { m_remaining = 0; break; }
        p->m_gun = this;
        p->m_order = ++m_order;
        p->SetOwnerEntity(player);
        UTIL_SetOrigin(p,origin);
        p->SetAbsAngles(angles);
        p->Spawn();
        p->SetAbsVelocity(forward * max(1.f,flVelocity.GetFloat()));
        WeaponSound(SINGLE);
        SendWeaponAnim(ACT_VM_PRIMARYATTACK);
        --m_remaining;
        m_next += max(0.01f,flRate.GetFloat());
        if ( flechette_debug.GetBool() ) Msg("Flechette fire #%d\n",m_order);
    }
    if ( m_remaining )
    {
        SetThink(&CWeaponFlechetteGun::VolleyThink);
        SetNextThink(m_next);
    }
    else SetThink(NULL);
}

void CWeaponFlechetteGun::SecondaryAttack()
{
    if ( m_remaining || m_chain ) return;
    m_next = gpGlobals->curtime;
    if ( !Oldest(true) )
    {
        WeaponSound(EMPTY);
        m_flNextSecondaryAttack = m_next + 0.3f;
        return;
    }
    m_chain = true;
    ChainThink();
}

void CWeaponFlechetteGun::ChainThink()
{
    float dt = max(0.01f,flInterval.GetFloat());
    while ( m_next <= gpGlobals->curtime )
    {
        CFlechetteProjectile *p = Oldest(true);
        if ( !p ) { m_chain = false; SetThink(NULL); return; }
        p->Explode();
        m_next += dt;
        m_flNextPrimaryAttack = m_flNextSecondaryAttack = m_next + dt;
    }
    SetThink(&CWeaponFlechetteGun::ChainThink);
    SetNextThink(m_next);
}
