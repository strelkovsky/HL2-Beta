// Episode Three Ice Gun, adapted to the HL2 server and save format.
#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "baseviewmodel.h"
#include "beam_shared.h"
#include "vstdlib/random.h"
#include "ice_collision.h"
#include "tier0/memdbgon.h"

static ConVar icegun_debug( "icegun_debug", "0" );
static ConVar icegun_cryodart_regen_rate( "icegun_cryodart_regen_rate", "0.3" );
static ConVar icegun_max_cryodart( "icegun_max_cryodart", "10" );
static ConVar icegun_cryodart_fire_rate( "icegun_cryodart_fire_rate", "0.1" );
static ConVar cryodart_fade_time( "cryodart_fade_time", "3" );
static ConVar sk_plr_dmg_cryodart( "sk_plr_dmg_cryodart", "6" );

static ConVar icegun_max_fixed_ice( "icegun_max_fixed_ice", "3000" );
static ConVar icegun_sphere_health( "icegun_sphere_health", "15" );
static ConVar icegun_fixed_width( "icegun_fixed_width", "5" );
static ConVar icegun_sphere_spacing( "icegun_sphere_spacing", "5" );
static ConVar icegun_max_build_dist( "icegun_max_build_dist", "512" );
static ConVar icegun_max_melt_dist( "icegun_max_melt_dist", "2048" );
static ConVar icegun_min_eye_dist( "icegun_min_eye_dist", "20" );
static ConVar icegun_ice_fire_rate( "icegun_ice_fire_rate", "0.02" );
static ConVar ice_probe_velocity( "ice_probe_velocity", "4000" );
static ConVar icegun_extrude_spherical( "icegun_extrude_spherical", "1" );
static ConVar icegun_extrude_dist( "icegun_extrude_dist", "128" );
static ConVar icegun_ramp_upslope( "icegun_ramp_upslope", "30" );
static ConVar icegun_ramp_downslope( "icegun_ramp_downslope", "-40" );
static ConVar icegun_mindistsq( "icegun_mindistsq", "50" );

class CIceSculpture : public CBaseEntity
{
    DECLARE_CLASS( CIceSculpture, CBaseEntity );
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    void Spawn();
    static CIceSculpture *Next( CIceSculpture *page )
    {
        return static_cast<CIceSculpture *>( gEntList.FindEntityByClassname( page, "ice_sculpture" ) );
    }
    bool TestCollision( const Ray_t &ray, unsigned int, trace_t &tr )
    {
        return TraceIce( ray, tr, GetAbsOrigin(), m_points.Base(), m_live );
    }
    void Add( const Vector &pos );
    Vector Point( int i ) const { return GetAbsOrigin() + m_points[i]; }
    int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }

    EHANDLE m_gun;
    int m_stroke, m_used, m_roots;
    CNetworkVar( int, m_live );
    CNetworkArray( Vector, m_points, ICE_PAGE );
    float m_health[ICE_PAGE];
};

LINK_ENTITY_TO_CLASS( ice_sculpture, CIceSculpture );
IMPLEMENT_SERVERCLASS_ST( CIceSculpture, DT_IceSculpture )
    SendPropArray( SendPropVector( SENDINFO_ARRAY( m_points ), -1, SPROP_COORD ), m_points ),
    SendPropInt( SENDINFO( m_live ), ICE_PAGE, SPROP_UNSIGNED ),
END_SEND_TABLE()

BEGIN_DATADESC( CIceSculpture )
    DEFINE_FIELD( CIceSculpture, m_gun, FIELD_EHANDLE ),
    DEFINE_FIELD( CIceSculpture, m_stroke, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_used, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_live, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_roots, FIELD_INTEGER ),
    DEFINE_AUTO_ARRAY( CIceSculpture, m_points, FIELD_VECTOR ),
    DEFINE_AUTO_ARRAY( CIceSculpture, m_health, FIELD_FLOAT ),
END_DATADESC()

void CIceSculpture::Spawn()
{
    // The legacy visibility code needs a model index. The client draws the
    // ice mesh instead, and both sides use the same custom collision hull.
    SetModel( "models/crossbow_bolt.mdl" );
    SetMoveType( MOVETYPE_NONE );
    SetSolid( SOLID_CUSTOM );
    for ( int i = 0; i < ICE_PAGE; ++i )
        m_points.GetForModify(i).Init();
}

void CIceSculpture::Add( const Vector &pos )
{
    const Vector extent( ICE_RADIUS, ICE_RADIUS, ICE_RADIUS );
    Vector local = pos - GetAbsOrigin();
    m_points.GetForModify(m_used) = local;
    m_health[m_used] = max( 1.f, icegun_sphere_health.GetFloat() );
    m_live = m_live | (1 << m_used);
    ++m_used;
    Vector lo = local - extent, hi = local + extent;
    if ( m_used > 1 )
    {
        VectorMin( lo, WorldAlignMins(), lo );
        VectorMax( hi, WorldAlignMaxs(), hi );
    }
    UTIL_SetSize( this, lo, hi );
}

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
    void PrimaryAttack();
    void StopSculpting();
    void UpdateOnRemove();
    bool Holster( CBaseCombatWeapon *next );
    void Beam( CBasePlayer *player, const Vector &end );
    bool AddRow( CBasePlayer *player, Vector center, const Vector &right, int &ammo, bool base );
    int IceCount() const;
    enum { IDLE, PROBE, EXTRUDE, FREEZE, MELT, RELEASE };
    CHandle<CBeam> m_beam;
    CHandle<CIceSculpture> m_page;
    int m_state, m_stroke;
    float m_lastTime, m_range;
    Vector m_point, m_direction, m_normal, m_anchor;
    bool Reload() { return false; }
private:
    float m_nextDart;
};

LINK_ENTITY_TO_CLASS( weapon_icegun, CWeaponIcegun );
PRECACHE_WEAPON_REGISTER( weapon_icegun );
IMPLEMENT_SERVERCLASS_ST( CWeaponIcegun, DT_WeaponIcegun )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponIcegun )
    DEFINE_FIELD( CWeaponIcegun, m_page, FIELD_EHANDLE ),
    DEFINE_FIELD( CWeaponIcegun, m_beam, FIELD_EHANDLE ),
    DEFINE_FIELD( CWeaponIcegun, m_state, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponIcegun, m_stroke, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponIcegun, m_lastTime, FIELD_TIME ),
    DEFINE_FIELD( CWeaponIcegun, m_range, FIELD_FLOAT ),
    DEFINE_FIELD( CWeaponIcegun, m_point, FIELD_POSITION_VECTOR ),
    DEFINE_FIELD( CWeaponIcegun, m_direction, FIELD_VECTOR ),
    DEFINE_FIELD( CWeaponIcegun, m_normal, FIELD_VECTOR ),
    DEFINE_FIELD( CWeaponIcegun, m_anchor, FIELD_POSITION_VECTOR ),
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
    if ( player->m_nButtons & IN_ATTACK )
        PrimaryAttack();
    else if ( m_state != IDLE )
        StopSculpting();
    int capacity = clamp( icegun_max_fixed_ice.GetInt(), 1, 3000 );
    m_iClip1 = clamp( 100 - 100 * IceCount() / capacity, 0, 100 );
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

void CWeaponIcegun::Beam( CBasePlayer *player, const Vector &end )
{
    if ( !m_beam && player->GetViewModel() )
    {
        CBeam *beam = CBeam::BeamCreate( "sprites/physbeam.vmt", 2.4f );
        if ( !beam ) return;
        beam->PointEntInit( end, player->GetViewModel() );
        beam->SetEndAttachment( 1 );
        beam->SetEndWidth( 0.9f );
        beam->SetBrightness( 210 );
        beam->SetColor( 100, 220, 255 );
        beam->SetNoise( 1.5f );
        m_beam = beam;
    }
    if ( m_beam )
    {
        m_beam->SetStartPos( end );
        m_beam->RelinkBeam();
    }
}

void CWeaponIcegun::StopSculpting()
{
    if ( m_beam ) UTIL_Remove( m_beam );
    m_beam = NULL;
    m_page = NULL;
    m_state = IDLE;
}

bool CWeaponIcegun::Holster( CBaseCombatWeapon *next )
{
    StopSculpting();
    return BaseClass::Holster( next );
}

void CWeaponIcegun::UpdateOnRemove()
{
    StopSculpting();
    BaseClass::UpdateOnRemove();
}

int CWeaponIcegun::IceCount() const
{
    int total = 0;
    for ( CIceSculpture *p = CIceSculpture::Next(NULL); p; p = CIceSculpture::Next(p) )
    {
        if ( p->m_gun.Get() != this ) continue;
        for ( int bits = p->m_live; bits; bits &= bits-1 ) ++total;
    }
    return total;
}

static void TraceBrush( const Vector &start, const Vector &end, trace_t &tr )
{
    Ray_t ray;
    ray.Init( start, end );
    CTraceFilterWorldAndPropsOnly filter;
    enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &filter, &tr );
}

bool CWeaponIcegun::AddRow( CBasePlayer *player, Vector center, const Vector &right, int &ammo, bool base )
{
    int width = clamp( icegun_fixed_width.GetInt(), 1, 9 );
    float spacing = clamp( icegun_sphere_spacing.GetFloat(), 3.f, 7.f );
    Vector across = right - m_normal * DotProduct( right, m_normal );
    if ( fabsf( m_normal.z ) < 0.7f )
        across = CrossProduct( m_normal, right );
    if ( VectorNormalize( across ) < 0.01f )
        across = Vector(0,0,1);
    bool added = false;
    for ( int col = 0; col < width && ammo > 0; ++col )
    {
        Vector pos = center + across * ((2*col - width + 1) * spacing);
        // Keep the entire player hull free, even when building at our feet.
        Vector delta = pos - player->GetAbsOrigin();
        if ( fabsf(delta.x) < 25 && fabsf(delta.y) < 25 && delta.z > -9 && delta.z < player->WorldAlignMaxs().z + 9 )
            continue;
        if ( (pos - player->EyePosition()).Length() < icegun_min_eye_dist.GetFloat() )
            continue;
        trace_t tr;
        TraceBrush( center, pos, tr );
        if ( tr.startsolid || tr.fraction < 1 ) continue;
        if ( !m_page || m_page->m_used == ICE_PAGE )
        {
            if ( gEntList.NumberOfEntities() >= MAX_EDICTS - 64 ) return added;
            CIceSculpture *p = static_cast<CIceSculpture *>( CreateEntityByName("ice_sculpture") );
            if ( !p ) return added;
            p->m_stroke = m_stroke;
            p->m_gun = this;
            UTIL_SetOrigin( p, pos );
            p->Spawn();
            m_page = p;
        }
        if ( base ) m_page->m_roots |= 1 << m_page->m_used;
        m_page->Add( pos );
        --ammo;
        added = true;
    }
    return added;
}

void CWeaponIcegun::PrimaryAttack()
{
    CBasePlayer *player = ToBasePlayer( GetOwner() );
    if ( !player || gpGlobals->curtime < m_flNextPrimaryAttack || m_state == RELEASE ) return;
    m_flNextPrimaryAttack = gpGlobals->curtime + max( 0.01f, icegun_ice_fire_rate.GetFloat() );
    Vector forward, right;
    player->EyeVectors( &forward, &right );
    Vector start = player->Weapon_ShootPosition();
    float reach = clamp( icegun_max_build_dist.GetFloat(), 32.f, 4096.f );
    if ( m_state == IDLE )
    {
        // Sweep a moving probe rather than relying on touches from a tiny,
        // fast projectile. This also keeps probes alive across save/load.
        m_point = start;
        m_direction = forward;
        m_lastTime = gpGlobals->curtime;
        m_range = 0;
        m_state = PROBE;
        WeaponSound( SINGLE );
        SendWeaponAnim( ACT_VM_PRIMARYATTACK );
        return;
    }
    int capacity = clamp( icegun_max_fixed_ice.GetInt(), 1, 3000 );
    int ammo = capacity - IceCount();
    float step = clamp( icegun_sphere_spacing.GetFloat(), 3.f, 7.f );
    if ( m_state == PROBE )
    {
        float travel = min( 4096.f, max( 1.f, ice_probe_velocity.GetFloat() ) * (gpGlobals->curtime - m_lastTime) );
        m_lastTime = gpGlobals->curtime;
        trace_t tr;
        UTIL_TraceLine( m_point, m_point + m_direction * travel, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
        m_point = tr.endpos;
        m_range += travel * tr.fraction;
        Beam( player, m_point );
        if ( tr.fraction == 1 && m_range < max( reach, icegun_max_melt_dist.GetFloat() ) ) return;
        if ( tr.fraction == 1 || tr.startsolid || (tr.surface.flags & SURF_SKY) || m_range > reach )
        {
            StopSculpting();
            m_state = RELEASE;
            return;
        }
        m_normal = tr.plane.normal;
        m_point += m_normal * 2;
        m_anchor = m_point;
        m_range = (m_point - start).Length();
        ++m_stroke;
        m_state = EXTRUDE;
        if ( !AddRow( player, m_point, right, ammo, true ) )
        {
            StopSculpting();
            m_state = RELEASE;
        }
        if ( icegun_debug.GetBool() )
            Msg( "IceGun probe hit %s state=%d range=%.1f cells=%d\n", tr.m_pEnt ? tr.m_pEnt->GetClassname() : "world", m_state, m_range, IceCount() );
        return;
    }
    if ( m_state != EXTRUDE ) return;
    bool surfing = dynamic_cast<CIceSculpture *>( player->GetGroundEntity() ) != NULL;
    if ( surfing )
    {
        float limit = max( 32.f, icegun_extrude_dist.GetFloat() );
        if ( (m_point - player->GetAbsOrigin()).Length() > limit ) return;
        m_range = limit;
    }
    Vector target = start + forward * m_range;
    if ( !icegun_extrude_spherical.GetBool() )
    {
        float denom = DotProduct( m_direction, forward );
        if ( denom < 0.1f ) return;
        target = start + forward * clamp( DotProduct(m_anchor-start,m_direction)/denom, 0.f, reach );
    }
    if ( surfing )
    {
        float run = (target - m_point).Length2D();
        float rise = tanf( DEG2RAD( clamp(icegun_ramp_upslope.GetFloat(), 0.f, 85.f) ) );
        float fall = tanf( DEG2RAD( clamp(icegun_ramp_downslope.GetFloat(), -85.f, 0.f) ) );
        trace_t ceiling;
        TraceBrush( target, target + Vector(0,0,128), ceiling );
        if ( ceiling.fraction < 1 ) rise = 0;
        target.z = clamp( target.z, m_point.z + run * fall, m_point.z + run * rise );
    }
    else if ( !player->GetGroundEntity() )
        target.z = m_point.z;
    trace_t wall;
    TraceBrush( m_point, target, wall );
    if ( wall.fraction < 1 ) target = wall.endpos + wall.plane.normal * 2;
    Vector dir = target - m_point;
    float length = VectorNormalize( dir );
    step = max( step, sqrtf( clamp(icegun_mindistsq.GetFloat(), 0.f, 196.f) ) );
    int rows = min( 64, (int)(length / step) );
    for ( int i = 0; i < rows && ammo > 0; ++i )
    {
        Vector pos = m_point + dir * step;
        if ( !AddRow( player, pos, right, ammo, false ) ) break;
        m_point = pos;
    }
    Beam( player, m_point );
    if ( icegun_debug.GetBool() && rows )
        Msg( "IceGun stroke=%d cells=%d end %.0f %.0f %.0f\n", m_stroke, IceCount(), m_point.x, m_point.y, m_point.z );
}
