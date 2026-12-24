// Orange Box weapon-launched combine ball, adapted to the local trace and damage APIs.
#include "cbase.h"
#include "ai_basenpc.h"
#include "player.h"
#include "IEffects.h"
#include "prop_combine_ball.h"
#include "tier0/memdbgon.h"

static ConVar sk_combineball_seek_angle( "sk_combineball_seek_angle", "15" );
static ConVar sk_combine_ball_search_radius( "sk_combine_ball_search_radius", "512" );
static ConVar sk_npc_dmg_combineball( "sk_npc_dmg_combineball", "15" );

class CPropCombineBall : public CBaseAnimating
{
	DECLARE_CLASS( CPropCombineBall, CBaseAnimating );
	DECLARE_DATADESC();
public:
	DECLARE_SERVERCLASS();
	void Precache();
	void Spawn();
	void FlyThink();
	void Explode();
	void Deflect( const Vector &origin );
	void InputExplode( inputdata_t &data ) { Explode(); }
	CNetworkVar( float, m_flRadius );
	Vector m_velocity;
	float m_mass, m_expire, m_lastMove, m_lastBounce;
	EHANDLE m_previousHit;
	bool m_struck;
};

LINK_ENTITY_TO_CLASS( prop_combine_ball, CPropCombineBall );
IMPLEMENT_SERVERCLASS_ST( CPropCombineBall, DT_PropCombineBall )
	SendPropFloat( SENDINFO( m_flRadius ), 0, SPROP_NOSCALE ),
END_SEND_TABLE()

BEGIN_DATADESC( CPropCombineBall )
	DEFINE_FIELD( CPropCombineBall, m_flRadius, FIELD_FLOAT ),
	DEFINE_FIELD( CPropCombineBall, m_mass, FIELD_FLOAT ),
	DEFINE_FIELD( CPropCombineBall, m_velocity, FIELD_VECTOR ),
	DEFINE_FIELD( CPropCombineBall, m_expire, FIELD_TIME ),
	DEFINE_FIELD( CPropCombineBall, m_lastMove, FIELD_TIME ),
	DEFINE_FIELD( CPropCombineBall, m_lastBounce, FIELD_TIME ),
	DEFINE_FIELD( CPropCombineBall, m_previousHit, FIELD_EHANDLE ),
	DEFINE_FIELD( CPropCombineBall, m_struck, FIELD_BOOLEAN ),
	DEFINE_THINKFUNC( CPropCombineBall, FlyThink ),
	DEFINE_INPUTFUNC( CPropCombineBall, FIELD_VOID, "Explode", InputExplode ),
END_DATADESC()

void CPropCombineBall::Precache()
{
	PrecacheModel( "models/effects/combineball.mdl" );
	PrecacheScriptSound( "NPC_CombineBall.Launch" );
	PrecacheScriptSound( "NPC_CombineBall.KillImpact" );
	PrecacheScriptSound( "NPC_CombineBall.Impact" );
	PrecacheScriptSound( "NPC_CombineBall.Explosion" );
}

void CPropCombineBall::Spawn()
{
	Precache();
	SetModel( "models/effects/combineball.mdl" );
	SetMoveType( MOVETYPE_NONE );
	SetSolid( SOLID_NONE );
	if ( m_flRadius <= 0 ) m_flRadius = 10;
	if ( m_expire <= 0 ) m_expire = gpGlobals->curtime + 2;
	const Vector extent( m_flRadius, m_flRadius, m_flRadius );
	UTIL_SetSize( this, -extent, extent );
	m_lastMove = gpGlobals->curtime;
	m_lastBounce = m_lastMove - 1;
	SetThink( &CPropCombineBall::FlyThink );
	SetNextThink( gpGlobals->curtime );
}

CBaseEntity *CreateCombineBall( const Vector &origin, const Vector &velocity,
	float radius, float mass, float lifetime, CBaseEntity *owner )
{
	CPropCombineBall *ball = static_cast<CPropCombineBall *>( CreateEntityByName( "prop_combine_ball" ) );
	if ( !ball ) return NULL;
	ball->SetAbsOrigin( origin );
	ball->SetOwnerEntity( owner );
	ball->m_flRadius = clamp( radius, 1.0f, 64.0f );
	ball->m_mass = mass;
	ball->m_velocity = velocity;
	ball->m_expire = gpGlobals->curtime + lifetime;
	ball->Spawn();
	ball->EmitSound( "NPC_CombineBall.Launch" );
	DevMsg( 2, "AR2 launched ball at %.2f (speed %.0f)\n", gpGlobals->curtime, velocity.Length() );
	return ball;
}

void CPropCombineBall::Explode()
{
	EmitSound( "NPC_CombineBall.Explosion" );
	g_pEffects->Sparks( GetAbsOrigin(), 3, 3 );
	UTIL_ScreenShake( GetAbsOrigin(), 20, 150, 1, 200, SHAKE_START );
	DevMsg( 2, "AR2 ball expired at %.2f\n", gpGlobals->curtime );
	UTIL_Remove( this );
}

void CPropCombineBall::Deflect( const Vector &origin )
{
	CBaseEntity *owner = GetOwnerEntity();
	if ( !owner || !owner->IsPlayer() ) return;
	Vector direction = m_velocity;
	float speed = VectorNormalize( direction );
	float cosine = cosf( DEG2RAD( sk_combineball_seek_angle.GetFloat() ) );
	float best = sk_combine_ball_search_radius.GetFloat();
	CBaseEntity *target = NULL;
	while ( (target = gEntList.FindEntityInSphere( target, origin, best )) != NULL )
	{
		CAI_BaseNPC *npc = target->MyNPCPointer();
		if ( !npc || !npc->IsAlive() || npc->IRelationType( owner ) != D_HT ) continue;
		Vector to = target->WorldSpaceCenter() - origin;
		float distance = VectorNormalize( to );
		if ( distance <= 0 || distance >= best || DotProduct( direction, to ) < (m_struck ? 0.0f : cosine) ) continue;
		trace_t tr;
		UTIL_TraceLine( origin, target->WorldSpaceCenter(), MASK_SHOT, owner, COLLISION_GROUP_NONE, &tr );
		if ( tr.m_pEnt == target || tr.fraction == 1 )
		{
			best = distance;
			m_velocity = to * speed;
		}
	}
}

// Sweep the entire distance each tick. Continue through NPCs and consume the
// remainder of the same step after a rebound, even at a low server tick rate.
void CPropCombineBall::FlyThink()
{
	if ( gpGlobals->curtime >= m_expire ) { Explode(); return; }
	float remaining = gpGlobals->curtime - m_lastMove;
	m_lastMove = gpGlobals->curtime;
	Vector pos = GetAbsOrigin();
	const Vector extent( m_flRadius, m_flRadius, m_flRadius );
	CBaseEntity *owner = GetOwnerEntity();
	CTraceFilterSimpleList filter( COLLISION_GROUP_NONE );
	filter.AddEntityToIgnore( this );
	if ( owner ) filter.AddEntityToIgnore( owner );
	if ( m_previousHit ) filter.AddEntityToIgnore( m_previousHit.Get() );
	for ( int i = 0; i < 8 && remaining > 0; ++i )
	{
		trace_t tr;
		UTIL_TraceHull( pos, pos + remaining * m_velocity, -extent, extent, MASK_SHOT, &filter, &tr );
		pos = tr.endpos;
		if ( tr.fraction == 1.0f ) break;
		remaining *= 1.0f - tr.fraction;
		CBaseEntity *hit = tr.m_pEnt;
		if ( tr.surface.flags & SURF_SKY ) { UTIL_Remove( this ); return; }
		if ( hit && (FClassnameIs( hit, "npc_strider" ) ||
			(hit->GetOwnerEntity() && FClassnameIs( hit->GetOwnerEntity(), "npc_strider" ))) )
		{
			SetAbsOrigin( pos );
			Explode();
			return;
		}
		// Dropped weapons can be created inside the sweep as their owner dies.
		if ( hit && dynamic_cast<CBaseCombatWeapon *>( hit ) )
		{
			filter.AddEntityToIgnore( hit );
			continue;
		}
		CBaseCombatCharacter *actor = hit ? hit->MyCombatCharacterPointer() : NULL;
		if ( actor )
		{
			filter.AddEntityToIgnore( hit );
			m_previousHit = hit;
			if ( !owner || !actor->IsAlive() || actor->IRelationType( owner ) == D_LI ||
				actor->Classify() == CLASS_PLAYER_ALLY_VITAL ) continue;
			const bool guard = FClassnameIs( hit, "npc_antlionguard" );
			const bool dissolve = owner->IsPlayer() && hit->MyNPCPointer() != NULL && !guard;
			CTakeDamageInfo info( this, owner, dissolve ? float(actor->GetHealth() + 1) :
				sk_npc_dmg_combineball.GetFloat(), DMG_ENERGYBEAM | (dissolve ? DMG_DISSOLVE : 0) );
			info.SetDamagePosition( pos );
			info.SetDamageForce( dissolve ? m_velocity : m_velocity * m_mass );
			Vector center = hit->WorldSpaceCenter();
			int health = hit->GetHealth();
			hit->TakeDamage( info );
			if ( hit->GetHealth() < health )
			{
				m_struck = true;
				EmitSound( "NPC_CombineBall.KillImpact" );
				if ( !dissolve || hit->IsAlive() ) g_pEffects->Sparks( center, 3, 3 );
				DevMsg( 2, "AR2 ball hit %s hp %d\n", hit->GetClassname(), hit->GetHealth() );
			}
			continue;
		}
		if ( tr.startsolid || tr.allsolid || tr.plane.normal.LengthSqr() < 0.5f )
		{
			DevMsg( 2, "AR2 ball blocked by %s\n", hit ? hit->GetClassname() : "world" );
			SetAbsOrigin( pos );
			Explode();
			return;
		}
		if ( hit && hit->VPhysicsGetObject() && hit->VPhysicsGetObject()->IsMoveable() )
			hit->VPhysicsGetObject()->ApplyForceOffset( m_velocity * m_mass, pos );
		pos += 0.5f * tr.plane.normal;
		m_velocity -= 2.0f * DotProduct( m_velocity, tr.plane.normal ) * tr.plane.normal;
		m_previousHit = NULL;
		g_pEffects->Sparks( pos );
		if ( gpGlobals->curtime - m_lastBounce >= 0.25f )
		{
			m_lastBounce = gpGlobals->curtime;
			SetAbsOrigin( pos );
			EmitSound( "NPC_CombineBall.Impact" );
			Deflect( pos );
			DevMsg( 2, "AR2 ball rebound at %.2f\n", gpGlobals->curtime );
		}
	}
	SetAbsOrigin( pos );
	SetNextThink( gpGlobals->curtime );
}
