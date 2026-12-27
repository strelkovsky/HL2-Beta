// Episode Three Ice Gun, adapted to the HL2 server and save format.
#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "baseviewmodel.h"
#include "beam_shared.h"
#include "vstdlib/random.h"
#include "tier0/memdbgon.h"

static ConVar icegun_debug( "icegun_debug", "0" );
static ConVar icegun_cryodart_regen_rate( "icegun_cryodart_regen_rate", "0.3" );
static ConVar icegun_max_cryodart( "icegun_max_cryodart", "10" );
static ConVar icegun_cryodart_fire_rate( "icegun_cryodart_fire_rate", "0.1" );
static ConVar cryodart_fade_time( "cryodart_fade_time", "3" );
static ConVar sk_plr_dmg_cryodart( "sk_plr_dmg_cryodart", "6" );

class CCryoDart : public CBaseAnimating
{
    DECLARE_CLASS( CCryoDart, CBaseAnimating );
    DECLARE_DATADESC();
public:
    void Spawn();
    void DartTouch( CBaseEntity *other );
};

LINK_ENTITY_TO_CLASS( cryo_dart, CCryoDart );
BEGIN_DATADESC( CCryoDart )
    DEFINE_FUNCTION( CCryoDart, DartTouch ),
END_DATADESC()

void CCryoDart::Spawn()
{
    PrecacheModel( "models/crossbow_bolt.mdl" );
    SetModel( "models/crossbow_bolt.mdl" );
    SetRenderColor( 100, 220, 255 );
    SetSolid( SOLID_BBOX );
    UTIL_SetSize( this, -Vector(1,1,1), Vector(1,1,1) );
    SetMoveType( MOVETYPE_FLY, MOVECOLLIDE_FLY_CUSTOM );
    SetTouch( &CCryoDart::DartTouch );
    SetThink( &CBaseEntity::SUB_Remove );
    SetNextThink( gpGlobals->curtime + 6 );
}

void CCryoDart::DartTouch( CBaseEntity *other )
{
    if ( other == GetOwnerEntity() || FClassnameIs( other, "cryo_dart" ) ||
         other->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS | FSOLID_TRIGGER ) )
        return;
    trace_t tr = GetTouchTrace();
    if ( icegun_debug.GetBool() )
        Msg( "IceGun dart hit %s at %.0f %.0f %.0f\n", other->GetClassname(), tr.endpos.x, tr.endpos.y, tr.endpos.z );
    if ( other->m_takedamage != DAMAGE_NO )
    {
        Vector dir = GetAbsVelocity();
        VectorNormalize( dir );
        float damage = sk_plr_dmg_cryodart.GetFloat();
        if ( other->GetCollisionGroup() == COLLISION_GROUP_BREAKABLE_GLASS )
            damage = max( damage, (float)other->GetHealth() );
        CTakeDamageInfo info( this, GetOwnerEntity(), damage, DMG_NEVERGIB | DMG_DISSOLVE );
        CalculateMeleeDamageForce( &info, dir, tr.endpos, 0.7f );
        ClearMultiDamage();
        other->DispatchTraceAttack( info, dir, &tr );
        ApplyMultiDamage();
        if ( other->GetCollisionGroup() == COLLISION_GROUP_BREAKABLE_GLASS )
            return;
    }
    SetTouch( NULL );
    SetSolid( SOLID_NONE );
    SetAbsVelocity( vec3_origin );
    SetMoveType( MOVETYPE_NONE );
    if ( other->MyNPCPointer() || other->IsPlayer() || ( tr.surface.flags & SURF_SKY ) )
    {
        UTIL_Remove( this );
        return;
    }
    if ( other->GetMoveType() == MOVETYPE_VPHYSICS || other->GetMoveType() == MOVETYPE_PUSH )
        SetParent( other );
    SetNextThink( gpGlobals->curtime + max( 0.1f, cryodart_fade_time.GetFloat() ) );
}

class CWeaponIcegun : public CBaseHLCombatWeapon
{
    DECLARE_CLASS( CWeaponIcegun, CBaseHLCombatWeapon );
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    void Precache();
    void ItemPostFrame();
    void SecondaryAttack();
    bool Reload() { return false; }
private:
    float m_nextDart;
};

LINK_ENTITY_TO_CLASS( weapon_icegun, CWeaponIcegun );
PRECACHE_WEAPON_REGISTER( weapon_icegun );
IMPLEMENT_SERVERCLASS_ST( CWeaponIcegun, DT_WeaponIcegun )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponIcegun )
    DEFINE_FIELD( CWeaponIcegun, m_nextDart, FIELD_TIME ),
END_DATADESC()

void CWeaponIcegun::Precache()
{
    BaseClass::Precache();
    PrecacheModel( "models/crossbow_bolt.mdl" );
    PrecacheModel( "sprites/physbeam.vmt" );
}

void CWeaponIcegun::SecondaryAttack()
{
    CBasePlayer *player = ToBasePlayer( GetOwner() );
    if ( !player || m_iClip2 <= 0 || gpGlobals->curtime < m_flNextSecondaryAttack )
        return;
    CCryoDart *dart = static_cast<CCryoDart *>( CreateEntityByName( "cryo_dart" ) );
    if ( !dart )
        return;
    Vector dir;
    player->EyeVectors( &dir );
    dart->SetOwnerEntity( player );
    UTIL_SetOrigin( dart, player->EyePosition() );
    dart->SetAbsAngles( player->EyeAngles() );
    dart->Spawn();
    dart->SetAbsVelocity( dir * 4000 );
    player->ViewPunch( QAngle( random->RandomFloat( 0.25f, 0.5f ), random->RandomFloat( -0.6f, 0.6f ), 0 ) );
    WeaponSound( DOUBLE );
    SendWeaponAnim( ACT_VM_SECONDARYATTACK );
    --m_iClip2;
    m_flNextSecondaryAttack = gpGlobals->curtime + max( 0.01f, icegun_cryodart_fire_rate.GetFloat() );
    m_nextDart = gpGlobals->curtime + icegun_cryodart_regen_rate.GetFloat();
    if ( icegun_debug.GetBool() )
        Msg( "IceGun fire darts=%d\n", (int)m_iClip2 );
}

void CWeaponIcegun::ItemPostFrame()
{
    CBasePlayer *player = ToBasePlayer( GetOwner() );
    if ( !player )
        return;
    int limit = clamp( icegun_max_cryodart.GetInt(), 0, 127 );
    if ( m_iClip2 > limit )
        m_iClip2 = limit;
    if ( player->m_nButtons & IN_ATTACK2 )
        SecondaryAttack();
    if ( m_iClip2 < limit && icegun_cryodart_regen_rate.GetFloat() > 0 && gpGlobals->curtime >= m_nextDart )
    {
        ++m_iClip2;
        m_nextDart = gpGlobals->curtime + icegun_cryodart_regen_rate.GetFloat();
        if ( icegun_debug.GetBool() )
            Msg( "IceGun regen darts=%d\n", (int)m_iClip2 );
    }
    if ( !(player->m_nButtons & (IN_ATTACK | IN_ATTACK2)) )
        WeaponIdle();
}
