// Episode Three Ice Gun, adapted to the HL2 server and save format.
#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "in_buttons.h"
#include "movevars_shared.h"
#include "baseviewmodel.h"
#include "beam_shared.h"
#include "vstdlib/random.h"
#include "ice_collision.h"
#include "npc_blob.h"
#include "ep3_flechette.h"
#include "soundenvelope.h"
#include "physics.h"
#include "physics_shared.h"
#include "ai_basenpc.h"
#include "func_break.h"
#include "IEffects.h"
#include "shake.h"
#include "gamerules.h"
#include "tier0/memdbgon.h"

static ConVar icegun_debug( "icegun_debug", "0" );
static ConVar icegun_cryodart_regen_rate( "icegun_cryodart_regen_rate", "0.3" );
static ConVar icegun_max_cryodart( "icegun_max_cryodart", "10" );
static ConVar icegun_cryodart_fire_rate( "icegun_cryodart_fire_rate", "0.1" );
static ConVar cryodart_fade_time( "cryodart_fade_time", "3" );
static ConVar sk_plr_dmg_cryodart( "sk_plr_dmg_cryodart", "6" );

static ConVar icegun_max_fixed_ice( "icegun_max_fixed_ice", "3000" );
static ConVar icegun_sphere_health( "icegun_sphere_health", "15" );
static ConVar icegun_ramming_speed( "icegun_ramming_speed", "300" );
static ConVar icegun_ramming_force( "icegun_ramming_force", "1000" );
static ConVar icegun_fixed_width( "icegun_fixed_width", "5" );
static ConVar icegun_sphere_spacing( "icegun_sphere_spacing", "5" );
static ConVar icegun_max_build_dist( "icegun_max_build_dist", "512" );
static ConVar icegun_max_melt_dist( "icegun_max_melt_dist", "2048" );
static ConVar icegun_min_eye_dist( "icegun_min_eye_dist", "20" );
static ConVar icegun_ice_fire_rate( "icegun_ice_fire_rate", "0.02" );
static ConVar ice_probe_gravity( "ice_probe_gravity", "0" );
static ConVar icegun_autoramp( "icegun_autoramp", "0" );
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
    void Dissolve( const Vector &hit, bool shatter, float delay, CBaseEntity *attacker );
    void Decay();
    void CheckSupport();
    void DropChunk( int mask );
    void VPhysicsUpdate( IPhysicsObject *body )
    {
        BaseClass::VPhysicsUpdate(body);
        if ( icegun_debug.GetInt() > 1 && m_falling )
            Msg( "IceGun falling id=%d z=%.1f\n", entindex(), GetAbsOrigin().z );
    }
    CNetworkVar( bool, m_falling );
    void SyncBodies();
    void OnRestore();
    void VPhysicsDestroyObject();
    IPhysicsObject *m_bodies[ICE_PAGE];
    int OnTakeDamage( const CTakeDamageInfo &info );
    int m_first;
    EHANDLE m_attacker;
    bool m_dying, m_shatter;
    float m_expiry[ICE_PAGE];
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
    SendPropBool( SENDINFO( m_falling ) ),
    SendPropInt( SENDINFO( m_live ), ICE_PAGE, SPROP_UNSIGNED ),
END_SEND_TABLE()

BEGIN_DATADESC( CIceSculpture )
    DEFINE_FIELD( CIceSculpture, m_falling, FIELD_BOOLEAN ),
    DEFINE_FIELD( CIceSculpture, m_first, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_attacker, FIELD_EHANDLE ),
    DEFINE_FIELD( CIceSculpture, m_dying, FIELD_BOOLEAN ),
    DEFINE_FIELD( CIceSculpture, m_shatter, FIELD_BOOLEAN ),
    DEFINE_AUTO_ARRAY( CIceSculpture, m_expiry, FIELD_TIME ),
    DEFINE_FUNCTION( CIceSculpture, Decay ),
    DEFINE_FIELD( CIceSculpture, m_gun, FIELD_EHANDLE ),
    DEFINE_FIELD( CIceSculpture, m_stroke, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_used, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_live, FIELD_INTEGER ),
    DEFINE_FIELD( CIceSculpture, m_roots, FIELD_INTEGER ),
    DEFINE_AUTO_ARRAY( CIceSculpture, m_points, FIELD_VECTOR ),
    DEFINE_AUTO_ARRAY( CIceSculpture, m_health, FIELD_FLOAT ),
END_DATADESC()

// VPhysics props do not use the movement trace callback. Mirror the
// live cells as static bodies sharing a single cached box shape. Pointers
// belong to this physics environment only, never to the save file.
void CIceSculpture::SyncBodies()
{
    if ( m_falling ) return;
    const Vector extent(ICE_RADIUS,ICE_RADIUS,ICE_RADIUS);
    objectparams_t params = g_PhysDefaultObjectParams;
    params.pGameData = this;
    params.pName = "ice_sculpture";
    for ( int i = 0; i < m_used; ++i )
    {
        if ( !(m_live & (1<<i)) )
        {
            if ( m_bodies[i] )
            {
                m_bodies[i]->SetGameData( NULL );
                physenv->DestroyObject( m_bodies[i] );
                m_bodies[i] = NULL;
            }
        }
        else if ( !m_bodies[i] )
        {
            CPhysCollide *box = physcollision->BBoxToCollide( -extent, extent );
            m_bodies[i] = physenv->CreatePolyObjectStatic( box, 0, Point(i), vec3_angle, &params );
        }
    }
}

void CIceSculpture::VPhysicsDestroyObject()
{
    for ( int i = 0; i < ICE_PAGE; ++i )
    {
        if ( !m_bodies[i] ) continue;
        m_bodies[i]->SetGameData( NULL );
        physenv->DestroyObject( m_bodies[i] );
        m_bodies[i] = NULL;
    }
    BaseClass::VPhysicsDestroyObject();
}

void CIceSculpture::OnRestore()
{
    BaseClass::OnRestore();
    SyncBodies();
    if ( icegun_debug.GetBool() ) Msg( "IceGun restored page stroke=%d slots=%d\n", m_stroke, m_used );
}

void CIceSculpture::Spawn()
{
    // The legacy visibility code needs a model index. The client draws the
    // ice mesh instead, and both sides use the same custom collision hull.
    SetModel( "models/crossbow_bolt.mdl" );
    SetMoveType( MOVETYPE_NONE );
    SetSolid( SOLID_CUSTOM );
    m_takedamage = DAMAGE_YES;
    SetHealth( 100 );
    for ( int i = 0; i < ICE_PAGE; ++i )
        m_points.GetForModify(i).Init();
}

static ConVar icegun_melt_sculptures( "icegun_melt_sculptures", "1" );
static ConVar icegun_melt_delay( "icegun_melt_delay", "0.3" );
static ConVar icegun_shatter_chain_reaction_speed( "icegun_shatter_chain_reaction_speed", "300" );
static ConVar icegun_sphere_explode( "icegun_sphere_explode", "1" );
static ConVar icegun_sphere_damage( "icegun_sphere_damage", "20" );
static ConVar icegun_sphere_explode_radius( "icegun_sphere_explode_radius", "60" );
static ConVar icegun_reload_melt_time( "icegun_reload_melt_time", "1.5" );
static ConVar icegun_auto_reload( "icegun_auto_reload", "1" );
static ConVar icegun_recycle_ice( "icegun_recycle_ice", "1" );
static ConVar icegun_regen_ice( "icegun_regen_ice", "0" );
static ConVar icegun_max_regen_ice( "icegun_max_regen_ice", "60" );
static ConVar icegun_ice_regen_rate( "icegun_ice_regen_rate", "0.1" );
static ConVar icegun_sphere_lifetime( "icegun_sphere_lifetime", "30" );

static int IceCapacity()
{
    int limit = icegun_regen_ice.GetBool() ? icegun_max_regen_ice.GetInt() : icegun_max_fixed_ice.GetInt();
    return clamp( limit, 1, 3000 );
}

void CIceSculpture::Dissolve( const Vector &hit, bool shatter, float delay, CBaseEntity *attacker )
{
    if ( m_dying ) return;
    if ( icegun_debug.GetBool() )
        Msg( "IceGun %s stroke=%d delay=%.2f\n", shatter ? "shatter" : "melt", m_stroke, delay );
    float speed = max( 1.f, icegun_shatter_chain_reaction_speed.GetFloat() );
    float dt = max( 0.f, icegun_reload_melt_time.GetFloat() ) / IceCapacity();
    for ( CIceSculpture *p = Next(NULL); p; p = Next(p) )
    {
        if ( p->m_gun != m_gun || p->m_stroke != m_stroke || p->m_dying ) continue;
        p->m_dying = true;
        p->m_shatter = shatter;
        p->m_attacker = attacker;
        p->m_takedamage = DAMAGE_NO;
        for ( int i = 0; i < p->m_used; ++i )
        {
            float t = shatter ? (p->Point(i)-hit).Length()/speed : (p->m_first+i)*dt;
            p->m_expiry[i] = gpGlobals->curtime + delay + t;
        }
        p->SetThink( &CIceSculpture::Decay );
        p->SetNextThink( gpGlobals->curtime + delay );
    }
}

void CIceSculpture::Decay()
{
    float next = FLT_MAX;
    int removed = 0;
    for ( int i = 0; i < m_used; ++i )
    {
        if ( !(m_live & (1<<i)) || m_expiry[i] <= 0 ) continue;
        if ( m_expiry[i] > gpGlobals->curtime )
        {
            next = min( next, m_expiry[i] );
            continue;
        }
        m_live = m_live & ~(1<<i);
        if ( m_shatter )
        {
            Vector pos = Point(i);
            if ( !removed )
            {
                g_pEffects->Sparks( pos );
                EmitSound( "Glass.Break" );
                UTIL_ScreenShake( pos, 4.f, 100.f, 0.2f, 250.f, SHAKE_START );
            }
            if ( icegun_sphere_explode.GetBool() && icegun_sphere_damage.GetFloat() > 0 )
            {
                CBaseEntity *owner = m_attacker.Get() ? m_attacker.Get() : this;
                RadiusDamage( CTakeDamageInfo( this, owner, icegun_sphere_damage.GetFloat(), DMG_BLAST ),
                              pos, max(1.f,icegun_sphere_explode_radius.GetFloat()), CLASS_NONE );
            }
        }
        ++removed;
    }
    SyncBodies();
    if ( !m_live )
    {
        if ( icegun_debug.GetBool() ) Msg( "IceGun page gone stroke=%d\n", m_stroke );
        SetSolid( SOLID_NONE );
        UTIL_Remove( this );
    }
    else if ( next != FLT_MAX )
        SetNextThink( next );
}

// Recompute support only when a cell is cut. Adjacent pages can share
// anchors. An iterative flood also handles long, looping structures.
// Detached ice is short-lived debris. Keep the surface points on each
// page and give the chunk a single dynamic hull in place of its static cells.
void CIceSculpture::DropChunk( int mask )
{
    const Vector extent(ICE_RADIUS,ICE_RADIUS,ICE_RADIUS);
    int count = 0;
    Vector lo(FLT_MAX,FLT_MAX,FLT_MAX), hi = -lo;
    for ( int i = 0; i < m_used; ++i )
    {
        if ( !(mask & (1<<i)) ) continue;
        ++count;
        VectorMin( lo, Point(i)-extent, lo );
        VectorMax( hi, Point(i)+extent, hi );
    }
    if ( count <= 2 || gEntList.NumberOfEntities() >= MAX_EDICTS - 64 ) return;
    CIceSculpture *p = static_cast<CIceSculpture *>( CreateEntityByName("ice_sculpture") );
    if ( !p ) return;
    Vector center = (hi+lo)*0.5f;
    UTIL_SetOrigin( p, center );
    p->Spawn();
    p->m_falling = true;
    p->m_dying = true;
    p->m_takedamage = DAMAGE_NO;
    p->m_live = mask;
    p->m_used = m_used;
    for ( int i = 0; i < m_used; ++i )
        if ( mask & (1<<i) ) p->m_points.GetForModify(i) = Point(i) - center;
    p->SetCollisionGroup( COLLISION_GROUP_DEBRIS );
    p->SetSolid( SOLID_BBOX );
    UTIL_SetSize( p, lo-center, hi-center );
    // Ice cells overlap, so the outside visual bounds of neighboring
    // chunks interpenetrate. Inset the physics hull before waking it.
    Vector half = hi-center-Vector(6,6,6);
    IPhysicsObject *body = PhysModelCreateBox( p, -half, half, center, false );
    if ( !body ) { UTIL_Remove(p); return; }
    p->VPhysicsSetObject( body );
    p->SetMoveType( MOVETYPE_VPHYSICS );
    body->EnableMotion( true );
    body->EnableGravity( true );
    body->SetMass( count * 0.6f );
    body->SetInertia( Vector(1.e6f,1.e6f,1.e6f) );
    Vector velocity(0,0,-24);
    body->SetVelocity(&velocity,NULL);
    body->Wake();
    p->SetThink( &CBaseEntity::SUB_Remove );
    p->SetNextThink( gpGlobals->curtime + 10.f );
    if ( icegun_debug.GetBool() ) Msg( "IceGun dropped chunk cells=%d z=%.1f\n", count, center.z );
}

void CIceSculpture::CheckSupport()
{
    CUtlVector<CIceSculpture *> pages;
    CUtlVector<int> reached, queue;
    for ( CIceSculpture *p = Next(NULL); p; p = Next(p) )
    {
        if ( p->m_gun != m_gun || p->m_stroke != m_stroke || p->m_dying ) continue;
        int n = pages.AddToTail( p );
        int seeds = p->m_live & p->m_roots;
        reached.AddToTail( seeds );
        for ( int i = 0; i < p->m_used; ++i )
            if ( seeds & (1<<i) ) queue.AddToTail( n * ICE_PAGE + i );
    }
    for ( int k = 0; k < queue.Count(); ++k )
    {
        Vector pos = pages[queue[k]/ICE_PAGE]->Point(queue[k]%ICE_PAGE);
        for ( int n = 0; n < pages.Count(); ++n )
        {
            CIceSculpture *p = pages[n];
            if ( reached[n] == p->m_live ) continue;
            Vector offset = pos - p->GetAbsOrigin();
            if ( CalcDistanceToAABB( p->WorldAlignMins(), p->WorldAlignMaxs(), offset ) > 17 ) continue;
            for ( int i = 0; i < p->m_used; ++i )
            {
                if ( !(p->m_live & (1<<i)) || (reached[n] & (1<<i)) ) continue;
                if ( (p->Point(i)-pos).LengthSqr() > 4*ICE_RADIUS*ICE_RADIUS + 1 ) continue;
                reached[n] |= (1<<i);
                queue.AddToTail( n * ICE_PAGE + i );
            }
        }
    }
    for ( int n = 0; n < pages.Count(); ++n )
    {
        CIceSculpture *p = pages[n];
        int detached = p->m_live & ~reached[n];
        p->m_live = reached[n];
        p->SyncBodies();
        if ( detached ) p->DropChunk( detached );
        if ( !p->m_live )
        {
            p->SetSolid( SOLID_NONE );
            UTIL_Remove( p );
        }
    }
}

int CIceSculpture::OnTakeDamage( const CTakeDamageInfo &info )
{
    if ( m_dying || !m_live ) return 0;
    CBaseEntity *source = info.GetInflictor();
    if ( source && ( FClassnameIs(source,"cryo_dart") ||
        ((info.GetDamageType() & DMG_BLAST) && FClassnameIs(source,"flechette_projectile")) ) )
    {
        Dissolve( info.GetDamagePosition(), true, 0.5f, info.GetAttacker() );
        return 1;
    }
    if ( source && FClassnameIs(source,"ice_sculpture") ) return 0;

    float damage = info.GetDamage();
    if ( info.GetAttacker() && info.GetAttacker()->IsPlayer() && !(info.GetDamageType() & DMG_BLAST) )
        damage *= 9;
    int broken = 0;
    while ( damage > 0 && m_live && broken < 10 )
    {
        int index = -1;
        float best = FLT_MAX;
        for ( int i = 0; i < m_used; ++i )
        {
            if ( !(m_live & (1<<i)) ) continue;
            float d = (Point(i) - info.GetDamagePosition()).LengthSqr();
            if ( d < best ) { best = d; index = i; }
        }
        if ( index < 0 ) break;
        float health = m_health[index];
        m_health[index] -= damage;
        damage -= health;
        if ( m_health[index] <= 0 )
        {
            m_live = m_live & ~(1<<index);
            ++broken;
        }
    }
    if ( broken )
    {
        EmitSound( "Glass.Break" );
        CheckSupport();
        if ( icegun_debug.GetBool() ) Msg( "IceGun cut %d cells\n", broken );
    }
    return 1;
}

void CIceSculpture::Add( const Vector &pos )
{
    const Vector extent( ICE_RADIUS, ICE_RADIUS, ICE_RADIUS );
    Vector local = pos - GetAbsOrigin();
    m_points.GetForModify(m_used) = local;
    if ( icegun_regen_ice.GetBool() && icegun_sphere_lifetime.GetFloat() > 0 )
    {
        m_expiry[m_used] = gpGlobals->curtime + icegun_sphere_lifetime.GetFloat();
        SetThink( &CIceSculpture::Decay );
        if ( !m_used ) SetNextThink( m_expiry[0] );
    }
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
    SyncBodies();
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
    SetModel( EP3_DART_MODEL );
    AttachDartTrail( this, true );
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
    if ( !(tr.surface.flags & SURF_SKY) )
        EmitSound( other->MyNPCPointer() ? "Weapon_IceGun.CryoDartHitBody" : "Weapon_IceGun.CryoDartHitWorld" );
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

// EP3 used CBaseAnimating::Freeze and a server statue. Keep temporary
// frost on a separate saved entity so unmodified HL2 actors need no new
// network fields. A completed freeze replaces the victim in its last pose.
static ConVar icegun_sphere_freeze_amount( "icegun_sphere_freeze_amount", "0.05" );

class CIceStatue : public CBaseAnimating
{
    DECLARE_CLASS( CIceStatue, CBaseAnimating );
    DECLARE_DATADESC();
public:
    void Capture( CAI_BaseNPC *npc )
    {
        UTIL_SetOrigin( this, npc->GetAbsOrigin() );
        SetAbsAngles( npc->GetAbsAngles() );
        SetModel( STRING( npc->GetModelName() ) );
        ResetSequence( npc->GetSequence() );
        m_flCycle = npc->m_flCycle;
        m_nSkin = npc->m_nSkin;
        m_nBody = npc->m_nBody;
        for ( int i = 0; i < NUM_POSEPAREMETERS; ++i )
            SetPoseParameter( i, npc->GetPoseParameter(i) );
        SetPlaybackRate( 0 );
        SetRenderColor( 90, 193, 255 );
        SetSolid( SOLID_BBOX );
        UTIL_SetSize( this, npc->WorldAlignMins(), npc->WorldAlignMaxs() );
        m_takedamage = DAMAGE_YES;
        SetHealth( max(1,icegun_sphere_health.GetInt()) );
        SetThink( &CBaseEntity::SUB_Remove );
        SetNextThink( gpGlobals->curtime + max(1.f,icegun_sphere_lifetime.GetFloat()) );
    }
    int OnTakeDamage( const CTakeDamageInfo &info )
    {
        SetHealth( GetHealth() - max( 1, (int)info.GetDamage() ) );
        if ( GetHealth() <= 0 || (info.GetInflictor() && FClassnameIs(info.GetInflictor(),"cryo_dart")) )
        {
            m_takedamage = DAMAGE_NO;
            EmitSound( "Glass.Break" );
            g_pEffects->Sparks( WorldSpaceCenter() );
            SetSolid( SOLID_NONE );
            UTIL_Remove( this );
            if ( icegun_debug.GetBool() ) Msg( "IceGun statue shattered\n" );
        }
        return 1;
    }
};
LINK_ENTITY_TO_CLASS( ice_statue, CIceStatue );
BEGIN_DATADESC( CIceStatue )
END_DATADESC()

class CIceCoating : public CBaseEntity
{
    DECLARE_CLASS( CIceCoating, CBaseEntity );
    DECLARE_DATADESC();
public:
    CHandle<CBaseAnimating> m_target;
    float m_frost, m_lastHit, m_rate;
    int m_color;
    bool m_locked;
    int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
    void Paint()
    {
        if ( !m_target ) return;
        float k = m_frost;
        m_target->SetRenderColor( (m_color & 255)*(1-k) + 60*k, ((m_color>>8)&255)*(1-k) + 182*k,
                                  ((m_color>>16)&255)*(1-k) + 255*k );
        if ( m_target->MyNPCPointer() && m_target->IsAlive() )
            m_target->SetPlaybackRate( m_rate * (1.f - 0.9f*k) );
    }
    void Unlock()
    {
        if ( m_locked && m_target && m_target->VPhysicsGetObject() )
        {
            m_target->VPhysicsGetObject()->EnableMotion( true );
            m_target->VPhysicsGetObject()->Wake();
        }
        m_locked = false;
    }
    void UpdateOnRemove()
    {
        Unlock();
        m_frost = 0;
        Paint();
        BaseClass::UpdateOnRemove();
    }
    void Thaw()
    {
        if ( !m_target || (m_target->MyNPCPointer() && !m_target->IsAlive()) )
        {
            UTIL_Remove( this );
            return;
        }
        if ( gpGlobals->curtime > m_lastHit + 0.15f )
        {
            m_frost = max(0.f, m_frost - 0.01f);
            if ( m_frost < 0.5f ) Unlock();
            Paint();
        }
        if ( m_frost <= 0 ) UTIL_Remove( this );
        else SetNextThink( gpGlobals->curtime + 0.1f );
    }
    static bool Apply( CBaseAnimating *target, CBasePlayer *player, float amount )
    {
        CAI_BaseNPC *npc = target->MyNPCPointer();
        if ( npc && ( !npc->IsAlive() || player->IRelationType(npc) == D_LI || npc->IRelationType(player) == D_LI ) )
        {
            if ( icegun_debug.GetBool() ) Msg( "IceGun ignored friendly or dead %s\n", target->GetClassname() );
            return false;
        }
        CIceCoating *p = NULL;
        while ( (p = static_cast<CIceCoating *>(gEntList.FindEntityByClassname(p,"ice_coating"))) != NULL )
            if ( p->m_target.Get() == target ) break;
        if ( !p )
        {
            p = static_cast<CIceCoating *>(CreateEntityByName("ice_coating"));
            if ( !p ) return false;
            p->m_target = target;
            p->m_rate = target->GetPlaybackRate();
            color32 color = target->GetRenderColor();
            p->m_color = color.r | (color.g<<8) | (color.b<<16);
            p->SetThink( &CIceCoating::Thaw );
            p->SetNextThink( gpGlobals->curtime + 0.1f );
        }
        p->m_lastHit = gpGlobals->curtime;
        p->m_frost = clamp( p->m_frost + amount, 0.f, 1.f );
        p->Paint();
        if ( icegun_debug.GetBool() )
            Msg( "IceGun frost %s %.2f\n", target->GetClassname(), p->m_frost );
        if ( npc && p->m_frost > 0.5f )
            npc->SetNextAttack( max( npc->GetNextAttack(), gpGlobals->curtime + 0.2f ) );
        if ( p->m_frost < 1 ) return true;
        if ( !npc )
        {
            IPhysicsObject *body = target->VPhysicsGetObject();
            if ( body && body->IsMoveable() )
            {
                body->EnableMotion( false );
                p->m_locked = true;
                if ( icegun_debug.GetBool() ) Msg( "IceGun prop locked\n" );
            }
            return true;
        }
        if ( npc->m_takedamage != DAMAGE_YES || !npc->CanBecomeRagdoll() ) return false;
        CIceStatue *statue = static_cast<CIceStatue *>(CreateEntityByName("ice_statue"));
        if ( !statue ) return false;
        statue->Capture( npc );
        statue->SetSolid( SOLID_NONE );
        npc->TakeDamage( CTakeDamageInfo( player, player, 1000.f, DMG_REMOVENORAGDOLL | DMG_PHYSGUN ) );
        if ( npc->IsAlive() )
            UTIL_Remove( statue );
        else
        {
            statue->SetSolid( SOLID_BBOX );
            if ( icegun_debug.GetBool() ) Msg( "IceGun statue formed\n" );
        }
        UTIL_Remove( p );
        return false;
    }
};

LINK_ENTITY_TO_CLASS( ice_coating, CIceCoating );
BEGIN_DATADESC( CIceCoating )
    DEFINE_FIELD( CIceCoating, m_target, FIELD_EHANDLE ),
    DEFINE_FIELD( CIceCoating, m_frost, FIELD_FLOAT ),
    DEFINE_FIELD( CIceCoating, m_lastHit, FIELD_TIME ),
    DEFINE_FIELD( CIceCoating, m_rate, FIELD_FLOAT ),
    DEFINE_FIELD( CIceCoating, m_color, FIELD_INTEGER ),
    DEFINE_FIELD( CIceCoating, m_locked, FIELD_BOOLEAN ),
    DEFINE_FUNCTION( CIceCoating, Thaw ),
END_DATADESC()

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
    void InputOnSculptureVaporized( inputdata_t & )
    {
        if ( m_state == IDLE ) return;
        StopSculpting();
        m_state = RELEASE;
    }
    float m_probeFall;
    void UpdateOnRemove();
    bool Holster( CBaseCombatWeapon *next );
    void Beam( CBasePlayer *player, const Vector &end );
    bool AddRow( CBasePlayer *player, Vector center, const Vector &right, int &ammo, bool base );
    int IceCount() const;
    bool Surfing( CBasePlayer *player );
    int Recycle( int need );
    bool TouchRow( CBasePlayer *player, const Vector &pos, bool &overlap );
    EHANDLE m_lastGround;
    enum { IDLE, PROBE, EXTRUDE, FREEZE, MELT, RELEASE };
    EHANDLE m_target;
    CHandle<CBeam> m_beam;
    CSoundPatch *m_loop;
    bool m_growing;
    CHandle<CIceSculpture> m_page;
    int m_state, m_stroke;
    float m_lastTime, m_range;
    Vector m_point, m_direction, m_normal, m_anchor;
    bool Reload();
    int m_count, m_reserve;
    float m_nextReload, m_nextIce;
private:
    float m_nextDart;
};

LINK_ENTITY_TO_CLASS( weapon_icegun, CWeaponIcegun );
PRECACHE_WEAPON_REGISTER( weapon_icegun );
IMPLEMENT_SERVERCLASS_ST( CWeaponIcegun, DT_WeaponIcegun )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponIcegun )
    DEFINE_INPUTFUNC( CWeaponIcegun, FIELD_VOID, "OnSculptureVaporized", InputOnSculptureVaporized ),
    DEFINE_FIELD( CWeaponIcegun, m_probeFall, FIELD_FLOAT ),
    DEFINE_FIELD( CWeaponIcegun, m_lastGround, FIELD_EHANDLE ),
    DEFINE_FIELD( CWeaponIcegun, m_count, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponIcegun, m_reserve, FIELD_INTEGER ),
    DEFINE_FIELD( CWeaponIcegun, m_nextReload, FIELD_TIME ),
    DEFINE_FIELD( CWeaponIcegun, m_nextIce, FIELD_TIME ),
    DEFINE_FIELD( CWeaponIcegun, m_page, FIELD_EHANDLE ),
    DEFINE_FIELD( CWeaponIcegun, m_target, FIELD_EHANDLE ),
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
    PrecacheScriptSound( "Glass.Break" );
    PrecacheModel( "models/crossbow_bolt.mdl" );
    PrecacheModel( EP3_DART_MODEL );
    PrecacheModel( EP3_DART_TRAIL );
    PrecacheScriptSound( "Weapon_IceGun.CryoDartShoot" );
    PrecacheScriptSound( "Weapon_IceGun.Active" );
    PrecacheScriptSound( "Weapon_IceGun.Deactivate" );
    PrecacheScriptSound( "Weapon_IceGun.CryoDartHitBody" );
    PrecacheScriptSound( "Weapon_IceGun.CryoDartHitWorld" );
    PrecacheScriptSound( "Weapon_IceGun.SculpturePreShatter" );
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

bool CWeaponIcegun::Reload()
{
    if ( gpGlobals->curtime < m_nextReload || icegun_regen_ice.GetBool() )
        return false;
    CIceSculpture *oldest = NULL;
    for ( CIceSculpture *p = CIceSculpture::Next(NULL); p; p = CIceSculpture::Next(p) )
    {
        if ( p->m_gun.Get() == this && !p->m_dying && p->m_live &&
             (!oldest || p->m_stroke < oldest->m_stroke) )
            oldest = p;
    }
    if ( !oldest ) return false;
    if ( oldest->m_stroke == m_stroke && m_state == EXTRUDE )
    {
        StopSculpting();
        m_state = RELEASE;
    }
    oldest->Dissolve( vec3_origin, false, 0, GetOwner() );
    m_nextReload = gpGlobals->curtime + 1.f;
    WeaponSound( RELOAD );
    SendWeaponAnim( ACT_VM_RELOAD );
    return true;
}

void CWeaponIcegun::ItemPostFrame()
{
    CBasePlayer *player = ToBasePlayer( GetOwner() );
    if ( !player )
        return;
    if ( (player->m_nButtons & IN_RELOAD) && Reload() ) return;
    if ( icegun_regen_ice.GetBool() && m_reserve > 0 && gpGlobals->curtime >= m_nextIce && icegun_ice_regen_rate.GetFloat() > 0 )
    {
        --m_reserve;
        m_nextIce = gpGlobals->curtime + icegun_ice_regen_rate.GetFloat();
    }
    if ( player->m_nButtons & IN_ATTACK )
        PrimaryAttack();
    else if ( m_state != IDLE )
        StopSculpting();
    int capacity = IceCapacity();
    m_iClip1 = clamp( 100 - 100 * (icegun_regen_ice.GetBool() ? m_reserve : IceCount()) / capacity, 0, 100 );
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
    CSoundEnvelopeController &sound = CSoundEnvelopeController::GetController();
    if ( !m_loop )
    {
        CPASAttenuationFilter filter(this);
        m_loop = sound.SoundCreate( filter, entindex(), "Weapon_IceGun.Active" );
        if ( m_loop ) sound.Play( m_loop, 0.8f, 90 );
        m_growing = false;
    }
    bool growing = m_beam && (end - m_beam->GetAbsStartPos()).LengthSqr() > 1;
    if ( m_loop && m_growing != growing )
    {
        m_growing = growing;
        sound.SoundChangePitch( m_loop, growing ? 100 : 90, growing ? 0.1f : 1.5f );
        sound.SoundChangeVolume( m_loop, growing ? 1.0f : 0.9f, growing ? 0.1f : 1.5f );
    }
    if ( !m_beam && player->GetViewModel() )
    {
        CBeam *beam = CBeam::BeamCreate( "sprites/physbeam.vmt", 8.f );
        if ( !beam ) return;
        beam->PointEntInit( end, player->GetViewModel() );
        beam->SetEndAttachment( 1 );
        beam->SetEndWidth( 3.f );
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
    if ( m_loop )
    {
        CSoundEnvelopeController::GetController().SoundDestroy( m_loop );
        m_loop = NULL;
        if ( GetOwner() && !IsMarkedForDeletion() ) EmitSound( "Weapon_IceGun.Deactivate" );
    }
    if ( m_beam ) UTIL_Remove( m_beam );
    m_beam = NULL;
    m_target = NULL;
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

bool CWeaponIcegun::Surfing( CBasePlayer *player )
{
    CBaseEntity *ground = player->GetGroundEntity();
    if ( ground ) m_lastGround = ground;
    CIceSculpture *ice = dynamic_cast<CIceSculpture *>(m_lastGround.Get());
    return ice && ice->m_live && !ice->m_dying && ice->m_gun.Get() == this &&
        ( ice->m_stroke == m_stroke || (!ground && m_state == EXTRUDE) );
}

// Keep a tenth of the reservoir free by feeding the oldest end of the
// bridge back into the gun. Do not recall the entire bridge under the player.
int CWeaponIcegun::Recycle( int need )
{
    int freed = 0;
    while ( freed < need )
    {
        CIceSculpture *old = NULL;
        for ( CIceSculpture *p = CIceSculpture::Next(NULL); p; p = CIceSculpture::Next(p) )
        {
            if ( p->m_gun.Get() != this || !p->m_live || p->m_dying ) continue;
            if ( !old || p->m_stroke < old->m_stroke ||
                ( p->m_stroke == old->m_stroke && p->m_first < old->m_first ) )
                old = p;
        }
        if ( !old ) break;
        for ( int i = 0; i < old->m_used && freed < need; ++i )
        {
            if ( !(old->m_live & (1<<i)) ) continue;
            old->m_live = old->m_live & ~(1<<i);
            ++freed;
        }
        old->SyncBodies();
        if ( !old->m_live )
        {
            old->SetSolid( SOLID_NONE );
            UTIL_Remove( old );
        }
    }
    if ( freed && icegun_debug.GetBool() ) Msg( "IceGun recycled %d cells\n", freed );
    return freed;
}

static void TraceBrush( const Vector &start, const Vector &end, trace_t &tr )
{
    Ray_t ray;
    ray.Init( start, end );
    CTraceFilterWorldAndPropsOnly filter;
    enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &filter, &tr );
}

// Redirect an existing sculpture as a unit. Keep its page-local points
// and collision objects intact and prepend its indices in recall order.
bool CWeaponIcegun::TouchRow( CBasePlayer *player, const Vector &pos, bool &overlap )
{
    const Vector extent(ICE_RADIUS,ICE_RADIUS,ICE_RADIUS);
    CBaseEntity *list[50];
    int count = UTIL_EntitiesInBox( list, ARRAYSIZE(list), pos-extent, pos+extent, 0 );
    const Vector velocity = player->GetAbsVelocity();
    bool ram = velocity.Length() > icegun_ramming_speed.GetFloat() && Surfing(player);
    float spacing = clamp(icegun_mindistsq.GetFloat(),0.f,196.f);
    overlap = false;
    for ( int i = 0; i < count; ++i )
    {
        CBaseEntity *e = list[i];
        if ( e == player || !e->IsSolid() || e->IsMarkedForDeletion() ) continue;
        CIceSculpture *ice = dynamic_cast<CIceSculpture *>(e);
        if ( ice )
        {
            if ( ice->m_gun.Get() != this || !ice->m_live || ice->m_dying ) continue;
            float best = FLT_MAX;
            for ( int j = 0; j < ice->m_used; ++j )
            {
                if ( !(ice->m_live & (1<<j)) ) continue;
                float dist = (ice->Point(j)-pos).LengthSqr();
                if ( dist < best ) best = dist;
            }
            if ( ice->m_stroke != m_stroke && best <= 4*ICE_RADIUS*ICE_RADIUS )
            {
                int old = ice->m_stroke;
                int length = 0;
                for ( CIceSculpture *p = CIceSculpture::Next(NULL); p; p = CIceSculpture::Next(p) )
                    if ( p->m_gun.Get() == this && p->m_stroke == old )
                        length = max(length,p->m_first+p->m_used);
                for ( CIceSculpture *p = CIceSculpture::Next(NULL); p; p = CIceSculpture::Next(p) )
                {
                    if ( p->m_gun.Get() != this || p->m_dying ) continue;
                    if ( p->m_stroke == m_stroke ) p->m_first += length;
                    else if ( p->m_stroke == old ) p->m_stroke = m_stroke;
                }
                m_count += length;
                if ( icegun_debug.GetBool() ) Msg( "IceGun joined stroke %d to %d\n", old, m_stroke );
            }
            // Allow for sub-unit rounding at large map coordinates.
            if ( best < spacing - 0.1f ) overlap = true;
            continue;
        }
        CAI_BaseNPC *npc = e->MyNPCPointer();
        if ( npc && npc->Classify() != CLASS_BULLSEYE )
        {
            if ( !npc->IsAlive() || player->IRelationType(npc) == D_LI || npc->IRelationType(player) == D_LI )
                return false;
            if ( ram && npc->VPhysicsGetObject() )
            {
                Vector force = velocity * icegun_ramming_force.GetFloat() * npc->VPhysicsGetObject()->GetMass();
                npc->TakeDamage( CTakeDamageInfo(player,player,force,pos,npc->GetHealth(),DMG_VEHICLE) );
            }
            else
            {
                m_target = npc;
                m_state = FREEZE;
                return false;
            }
        }
        else if ( ram && FClassnameIs(e,"func_breakable") )
        {
            CBreakable *b = dynamic_cast<CBreakable *>(e);
            if ( b ) b->Break(player);
        }
        else if ( e->GetMoveType() == MOVETYPE_VPHYSICS && e->VPhysicsGetObject() && e->VPhysicsGetObject()->IsMoveable() )
        {
            CBaseAnimating *prop = dynamic_cast<CBaseAnimating *>(e);
            if ( prop ) CIceCoating::Apply(prop,player,1.f);
        }
    }
    return true;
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
        bool overlap;
        if ( !TouchRow( player, pos, overlap ) ) return false;
        if ( overlap && m_page ) { added = true; continue; }
        if ( !m_page || !m_page->m_live || m_page->m_dying || m_page->m_used == ICE_PAGE )
        {
            if ( gEntList.NumberOfEntities() >= MAX_EDICTS - 64 ) return added;
            CIceSculpture *p = static_cast<CIceSculpture *>( CreateEntityByName("ice_sculpture") );
            if ( !p ) return added;
            p->m_stroke = m_stroke;
            p->m_first = m_count;
            p->m_gun = this;
            UTIL_SetOrigin( p, pos );
            p->Spawn();
            m_page = p;
        }
        // A bridge can be supported at both ends, including a second
        // attachment to world geometry reached during extrusion.
        const Vector pad(ICE_RADIUS,ICE_RADIUS,ICE_RADIUS);
        Ray_t hull;
        hull.Init( pos, pos, -pad, pad );
        CTraceFilterWorldAndPropsOnly filter;
        enginetrace->TraceRay( hull, MASK_SOLID_BRUSHONLY, &filter, &tr );
        if ( base || tr.startsolid ) m_page->m_roots |= 1 << m_page->m_used;
        m_page->Add( pos );
        ++m_count;
        if ( icegun_regen_ice.GetBool() )
        {
            ++m_reserve;
            m_nextIce = gpGlobals->curtime + icegun_ice_regen_rate.GetFloat();
        }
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
        m_lastGround = player->GetGroundEntity();
        m_point = start;
        m_direction = forward;
        m_probeFall = 0;
        m_lastTime = gpGlobals->curtime;
        m_range = 0;
        m_state = PROBE;
        WeaponSound( SINGLE );
        SendWeaponAnim( ACT_VM_PRIMARYATTACK );
        return;
    }
    int capacity = IceCapacity();
    if ( HasWeaponIdleTimeElapsed() ) SendWeaponAnim( ACT_VM_PRIMARYATTACK );
    if ( m_state == FREEZE )
    {
        trace_t tr;
        if ( m_target ) reach = (m_target->GetAbsOrigin()-start).Length() + 128.f;
        Vector ext(5,5,5);
        CNPC_Blob *blob = dynamic_cast<CNPC_Blob *>(m_target.Get());
        UTIL_TraceHull( start, start + forward * reach, -ext, ext, blob ? MASK_SHOT : MASK_NPCSOLID, player, COLLISION_GROUP_NONE, &tr );
        float amount = icegun_sphere_freeze_amount.GetFloat();
        if ( !m_target || tr.m_pEnt != m_target.Get() ||
             !(blob ? blob->Chill(amount) : CIceCoating::Apply(static_cast<CBaseAnimating *>(m_target.Get()), player, amount)) )
        {
            StopSculpting();
            m_state = RELEASE;
            return;
        }
        Beam( player, tr.endpos );
        return;
    }
    if ( m_state == MELT )
    {
        Beam( player, m_point );
        if ( gpGlobals->curtime >= m_lastTime )
        {
            if ( m_page ) m_page->Dissolve( m_point, true, 0, player );
            StopSculpting();
            m_state = RELEASE;
        }
        return;
    }
    int cells = IceCount();
    int ammo = min( 3000 - cells, capacity - (icegun_regen_ice.GetBool() ? m_reserve : cells) );
    float step = clamp( icegun_sphere_spacing.GetFloat(), 3.f, 7.f );
    if ( m_state == PROBE )
    {
        float dt = max(0.f,gpGlobals->curtime - m_lastTime);
        float speed = clamp(ice_probe_velocity.GetFloat(),1.f,64000.f);
        Vector stepDelta = m_direction * min(4096.f,speed*dt);
        float gravity = ice_probe_gravity.GetFloat() * sv_gravity.GetFloat();
        stepDelta.z -= (m_probeFall + 0.5f * gravity * dt) * dt;
        m_probeFall += gravity * dt;
        m_lastTime = gpGlobals->curtime;
        trace_t tr;
        UTIL_TraceLine( m_point, m_point + stepDelta, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
        m_point = tr.endpos;
        m_range += stepDelta.Length() * tr.fraction;
        Beam( player, m_point );
        if ( tr.fraction == 1 && m_range < max( reach, icegun_max_melt_dist.GetFloat() ) ) return;
        CIceSculpture *ice = dynamic_cast<CIceSculpture *>( tr.m_pEnt );
        if ( ice && !ice->m_falling && icegun_melt_sculptures.GetBool() && m_range <= icegun_max_melt_dist.GetFloat() )
        {
            m_page = ice;
            m_lastTime = gpGlobals->curtime + icegun_melt_delay.GetFloat();
            EmitSound( "Weapon_IceGun.SculpturePreShatter" );
            m_state = MELT;
            return;
        }
        if ( tr.fraction == 1 || tr.startsolid || (tr.surface.flags & SURF_SKY) || m_range > reach )
        {
            StopSculpting();
            m_state = RELEASE;
            return;
        }
        CNPC_Blob *blob = dynamic_cast<CNPC_Blob *>(tr.m_pEnt);
        if ( blob && blob->m_limit>1 )
        {
            m_target = blob;
            m_state = FREEZE;
            return;
        }
        CBaseAnimating *target = dynamic_cast<CBaseAnimating *>( tr.m_pEnt );
        if ( target && (target->MyNPCPointer() ||
             (target->GetMoveType() == MOVETYPE_VPHYSICS && target->VPhysicsGetObject() && target->VPhysicsGetObject()->IsMoveable())) )
        {
            m_target = target;
            m_state = FREEZE;
            return;
        }
        m_normal = tr.plane.normal;
        m_point += m_normal * 2;
        m_anchor = m_point;
        m_range = (m_point - start).Length();
        ++m_stroke;
        m_count = 0;
        m_state = EXTRUDE;
        if ( ammo <= 0 )
        {
            if ( !icegun_auto_reload.GetBool() || !Reload() ) WeaponSound(EMPTY);
            StopSculpting();
            m_state = RELEASE;
            return;
        }
        if ( !AddRow( player, m_point, right, ammo, true ) && m_state != FREEZE )
        {
            StopSculpting();
            m_state = RELEASE;
        }
        if ( icegun_debug.GetBool() )
            Msg( "IceGun probe hit %s state=%d range=%.1f cells=%d\n", tr.m_pEnt ? tr.m_pEnt->GetClassname() : "world", m_state, m_range, IceCount() );
        return;
    }
    if ( m_state != EXTRUDE ) return;
    if ( !m_page || !m_page->m_live || m_page->m_dying )
    {
        StopSculpting();
        m_state = RELEASE;
        return;
    }
    bool surfing = Surfing( player );
    if ( !icegun_regen_ice.GetBool() && ammo < capacity * 0.1f )
    {
        if ( surfing && icegun_recycle_ice.GetBool() )
            ammo += Recycle( max(1,capacity/10) - ammo );
        else if ( icegun_auto_reload.GetBool() && Reload() )
        {
            m_state = RELEASE;
            return;
        }
    }
    if ( ammo <= 0 )
    {
        if ( !icegun_regen_ice.GetBool() && icegun_auto_reload.GetBool() && Reload() ) m_state = RELEASE;
        return;
    }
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
        if ( icegun_autoramp.GetBool() && (player->m_nButtons & IN_FORWARD) && m_normal.z > 0.8f )
        {
            Vector delta = target - m_point;
            float distance = VectorNormalize(delta);
            delta += forward;
            delta.z = 0;
            VectorNormalize(delta);
            delta.z = 0.3f;
            target = m_point + distance * delta;
        }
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
