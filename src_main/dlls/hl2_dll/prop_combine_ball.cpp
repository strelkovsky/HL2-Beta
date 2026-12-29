// Orange Box weapon-launched combine ball, adapted to the local trace and damage APIs.
#include "cbase.h"
#include "ai_basenpc.h"
#include "player.h"
#include "IEffects.h"
#include "prop_combine_ball.h"
#include "props.h"
#include "physics.h"
#include "collisionutils.h"
#include "mapentities.h"
#include "entitymapdata.h"
#include "saverestore_utlvector.h"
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
	virtual Vector GetSmoothedVelocity()
	{
		// Released balls are advanced by FlyThink, not by a VPhysics body.
		if ( !m_spawner && GetMoveType() == MOVETYPE_NONE )
			return m_velocity;
		return BaseClass::GetSmoothedVelocity();
	}
	void FieldThink();
	// The visual model's hitboxes do not describe the field's pickup volume.
	virtual bool TestHitboxes( const Ray_t &, unsigned int, trace_t & ) { return false; }
	void ReleaseThink();
	void LeaveField( CBasePlayer *player );
	virtual void OnPhysGunPickup( CBasePlayer *player );
	virtual void OnPhysGunDrop( CBasePlayer *player, bool launched );
	EHANDLE m_spawner;
	float m_fieldSpeed;
	void Explode();
	void Deflect( const Vector &origin );
	void InputExplode( inputdata_t &data ) { Explode(); }
	CNetworkVar( float, m_flRadius );
	Vector m_velocity;
	float m_mass, m_expire, m_lastMove, m_lastBounce;
	EHANDLE m_previousHit;
	bool m_struck;
	bool m_fromField;
	float m_captureAfter;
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
	DEFINE_FIELD( CPropCombineBall, m_fromField, FIELD_BOOLEAN ),
	DEFINE_FIELD( CPropCombineBall, m_captureAfter, FIELD_TIME ),
	DEFINE_FIELD( CPropCombineBall, m_spawner, FIELD_EHANDLE ),
	DEFINE_FIELD( CPropCombineBall, m_fieldSpeed, FIELD_FLOAT ),
	DEFINE_THINKFUNC( CPropCombineBall, FieldThink ),
	DEFINE_THINKFUNC( CPropCombineBall, ReleaseThink ),
	DEFINE_THINKFUNC( CPropCombineBall, FlyThink ),
	DEFINE_INPUTFUNC( CPropCombineBall, FIELD_VOID, "Explode", InputExplode ),
END_DATADESC()


// The field moves balls along its local Z axis. Only a ball picked up by
// the physcannon needs a rigid body for the grab controller.
class CFuncCombineBallSpawner : public CBaseEntity
{
	DECLARE_CLASS( CFuncCombineBallSpawner, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { START_DISABLED = 0x1000, POWER_SUPPLY = 0x2000 };
	void Spawn();
	void Precache() { UTIL_PrecacheOther( "prop_combine_ball" ); }
	void InputEnable( inputdata_t &data );
	void InputDisable( inputdata_t &data );
	void BallThink();
	void MoveBall( CPropCombineBall *ball, float dt );
	void BallGrabbed( CPropCombineBall *ball );
	virtual void OnRestore();
	static bool TryCapture( CPropCombineBall *ball, const Vector &start, const Vector &end );
private:
	void SpawnBall();
	void QueueBall( float delay );
	int m_count, m_remaining;
	float m_minSpeed, m_maxSpeed, m_radius, m_respawn, m_disabledAt;
	bool m_enabled;
	CUtlVector<float> m_times;
	COutputEvent m_onGrab, m_onLast, m_onTop, m_onBottom;
	COutputEvent m_onReturn, m_onFirstReturn;
	bool m_hasReturnOutputs;
};

LINK_ENTITY_TO_CLASS( func_combine_ball_spawner, CFuncCombineBallSpawner );
BEGIN_DATADESC( CFuncCombineBallSpawner )
	DEFINE_KEYFIELD( CFuncCombineBallSpawner, m_count, FIELD_INTEGER, "ballcount" ),
	DEFINE_KEYFIELD( CFuncCombineBallSpawner, m_minSpeed, FIELD_FLOAT, "minspeed" ),
	DEFINE_KEYFIELD( CFuncCombineBallSpawner, m_maxSpeed, FIELD_FLOAT, "maxspeed" ),
	DEFINE_KEYFIELD( CFuncCombineBallSpawner, m_radius, FIELD_FLOAT, "ballradius" ),
	DEFINE_KEYFIELD( CFuncCombineBallSpawner, m_respawn, FIELD_FLOAT, "ballrespawntime" ),
	DEFINE_FIELD( CFuncCombineBallSpawner, m_remaining, FIELD_INTEGER ),
	DEFINE_FIELD( CFuncCombineBallSpawner, m_enabled, FIELD_BOOLEAN ),
	DEFINE_FIELD( CFuncCombineBallSpawner, m_disabledAt, FIELD_TIME ),
	DEFINE_UTLVECTOR( CFuncCombineBallSpawner, m_times, FIELD_TIME ),
	DEFINE_INPUTFUNC( CFuncCombineBallSpawner, FIELD_VOID, "Enable", InputEnable ),
	DEFINE_INPUTFUNC( CFuncCombineBallSpawner, FIELD_VOID, "Disable", InputDisable ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onGrab, "OnBallGrabbed" ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onReturn, "OnBallReinserted" ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onFirstReturn, "OnFirstBallReinserted" ),
	DEFINE_FIELD( CFuncCombineBallSpawner, m_hasReturnOutputs, FIELD_BOOLEAN ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onLast, "OnLastBallGrabbed" ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onTop, "OnBallHitTopSide" ),
	DEFINE_OUTPUT( CFuncCombineBallSpawner, m_onBottom, "OnBallHitBottomSide" ),
	DEFINE_THINKFUNC( CFuncCombineBallSpawner, BallThink ),
END_DATADESC()

void RestoreLegacyBallSpawners()
{
	const char *data = engine->GetMapEntitiesString();
	if ( !data || !Q_stristr( data, "func_combine_ball_spawner" ) ||
		gEntList.FindEntityByClassname( NULL, "func_combine_ball_spawner" ) )
		return;

	char token[MAPKEY_MAXLENGTH];
	while ( data && (data = engine->COM_ParseFile( const_cast<char *>(data), token )) && token[0] == '{' )
	{
		CEntityMapData block( const_cast<char *>(data) );
		char classname[MAPKEY_MAXLENGTH];
		if ( block.ExtractValue( "classname", classname ) && !Q_stricmp( classname, "func_combine_ball_spawner" ) )
		{
			CBaseEntity *field = NULL;
			MapEntity_ParseEntity( field, data, NULL );
			if ( field && DispatchSpawn( field ) >= 0 )
				DevMsg( 1, "Restored combine ball spawner %s from map\n", field->GetDebugName() );
		}
		data = MapEntity_SkipToNextEntity( data );
	}
}

void CFuncCombineBallSpawner::OnRestore()
{
	BaseClass::OnRestore();
	if ( m_hasReturnOutputs || !HasSpawnFlags( POWER_SUPPLY ) || !GetModelName() )
		return;

	// Old saves lack the reinsertion outputs. Match the BSP brush once,
	// preserving any one-shot actions already consumed in newer saves.
	const char *data = engine->GetMapEntitiesString();
	char key[MAPKEY_MAXLENGTH], value[MAPKEY_MAXLENGTH];
	while ( data && (data = engine->COM_ParseFile( const_cast<char *>(data), key )) && key[0] == '{' )
	{
		CEntityMapData block( const_cast<char *>(data) );
		if ( block.ExtractValue( "model", value ) && !Q_stricmp( value, STRING( GetModelName() ) ) &&
			 block.ExtractValue( "classname", value ) && !Q_stricmp( value, GetClassname() ) )
		{
			for ( bool more = block.GetFirstKey( key, value ); more; more = block.GetNextKey( key, value ) )
			{
				if ( !Q_stricmp( key, "OnBallReinserted" ) )
					m_onReturn.ParseEventAction( value );
				else if ( !Q_stricmp( key, "OnFirstBallReinserted" ) )
					m_onFirstReturn.ParseEventAction( value );
			}
			m_hasReturnOutputs = true;
			break;
		}
		data = MapEntity_SkipToNextEntity( data );
	}
}

void CFuncCombineBallSpawner::Spawn()
{
	m_hasReturnOutputs = true;
	Precache();
	SetModel( STRING( GetModelName() ) );
	SetSolid( SOLID_BSP );
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_fEffects |= EF_NODRAW;
	const Vector size = EntitySpaceSize();
	if ( size.x <= 0 || size.y <= 0 || size.z <= 0 || m_count <= 0 || m_count > MAX_EDICTS )
	{
		Warning( "Invalid combine ball spawner %s\n", GetDebugName() );
		UTIL_Remove( this );
		return;
	}

	// Orange Box caps the physical radius at 12 even for 20-unit map keys.
	if ( m_radius <= 0 ) m_radius = 20;
	m_minSpeed = max( 0.0f, m_minSpeed );
	m_maxSpeed = max( m_minSpeed, m_maxSpeed );
	float speed = (m_minSpeed + m_maxSpeed) * 0.5f;
	float interval = speed > 0 ? max( 0.0f, size.z - 2 * m_radius ) / (speed * m_count) : 1.0f;
	m_disabledAt = gpGlobals->curtime;
	m_enabled = !HasSpawnFlags( START_DISABLED );
	SetThink( &CFuncCombineBallSpawner::BallThink );
	for ( int i = 0; i < m_count; ++i )
		QueueBall( i * interval );
}

void CFuncCombineBallSpawner::QueueBall( float delay )
{
	m_times.AddToTail( (m_enabled ? gpGlobals->curtime : m_disabledAt) + delay );
	if ( m_enabled )
		SetNextThink( gpGlobals->curtime + 0.1f );
}

void CFuncCombineBallSpawner::InputEnable( inputdata_t &data )
{
	if ( m_enabled ) return;
	m_enabled = true;
	for ( int i = 0; i < m_times.Count(); ++i )
		m_times[i] += gpGlobals->curtime - m_disabledAt;
	if ( m_times.Count() )
		SetNextThink( gpGlobals->curtime + 0.1f );
}

void CFuncCombineBallSpawner::InputDisable( inputdata_t &data )
{
	if ( !m_enabled ) return;
	m_enabled = false;
	m_disabledAt = gpGlobals->curtime;
	SetNextThink( TICK_NEVER_THINK );
}

void CFuncCombineBallSpawner::BallThink()
{
	for ( int i = m_times.Count() - 1; i >= 0; --i )
	{
		if ( m_times[i] > gpGlobals->curtime ) continue;
		m_times.FastRemove( i );
		if ( m_remaining < m_count )
			SpawnBall();
	}
	if ( m_times.Count() )
		SetNextThink( gpGlobals->curtime + 0.1f );
}

void CFuncCombineBallSpawner::SpawnBall()
{
	CPropCombineBall *ball = static_cast<CPropCombineBall *>( CreateEntityByName( "prop_combine_ball" ) );
	if ( !ball ) return;
	Vector local = (EntitySpaceMins() + EntitySpaceMaxs()) * 0.5f;
	for ( int i = 0; i < 2; ++i )
		if ( EntitySpaceSize()[i] > 2 * m_radius )
			local[i] = random->RandomFloat( EntitySpaceMins()[i] + m_radius, EntitySpaceMaxs()[i] - m_radius );
	local.z = min( local.z, EntitySpaceMins().z + m_radius );
	Vector pos;
	EntityToWorldSpace( local, &pos );
	ball->SetAbsOrigin( pos );
	ball->m_flRadius = clamp( m_radius, 1.0f, 12.0f );
	ball->m_spawner = this;
	ball->m_fieldSpeed = random->RandomFloat( m_minSpeed, m_maxSpeed );
	ball->Spawn();
	++m_remaining;
}

void CFuncCombineBallSpawner::MoveBall( CPropCombineBall *ball, float dt )
{
	Vector local, pos;
	WorldToEntitySpace( ball->GetAbsOrigin(), &local );
	float radius = min( ball->m_flRadius.Get(), EntitySpaceSize().z * 0.5f );
	float bottom = EntitySpaceMins().z + radius, top = EntitySpaceMaxs().z - radius;
	local.z += dt * ball->m_fieldSpeed;
	if ( local.z > top || local.z < bottom )
	{
		bool up = local.z > top;
		(up ? m_onTop : m_onBottom).FireOutput( ball, this );
		if ( !HasSpawnFlags( POWER_SUPPLY ) )
		{
			--m_remaining;
			QueueBall( 0.1f );
			UTIL_Remove( ball );
			return;
		}
		local.z = clamp( 2 * (up ? top : bottom) - local.z, bottom, top );
		ball->m_fieldSpeed *= -1.0f;
	}
	EntityToWorldSpace( local, &pos );
	ball->SetAbsOrigin( pos );
	// MOVETYPE_NONE has no physics step to refresh the spatial partition.
	ball->Relink();
}

void CFuncCombineBallSpawner::BallGrabbed( CPropCombineBall *ball )
{
	m_onGrab.FireOutput( ball, this );
	if ( --m_remaining == 0 )
		m_onLast.FireOutput( ball, this );
	if ( m_respawn >= 0 )
		QueueBall( m_respawn > 0 ? m_respawn : 4.0f );
}

// Flying balls are swept by FlyThink rather than the VPhysics trigger
// system. Test each unobstructed segment so a fast ball cannot skip a socket.
bool CFuncCombineBallSpawner::TryCapture( CPropCombineBall *ball, const Vector &start, const Vector &end )
{
	Vector mins, maxs;
	const Vector extent( ball->m_flRadius, ball->m_flRadius, ball->m_flRadius );
	for ( int i = 0; i < 3; ++i )
	{
		mins[i] = min( start[i], end[i] ) - extent[i];
		maxs[i] = max( start[i], end[i] ) + extent[i];
	}
	CBaseEntity *nearby[128];
	int count = UTIL_EntitiesInBox( nearby, ARRAYSIZE( nearby ), mins, maxs, 0 );
	CFuncCombineBallSpawner *socket = NULL;
	float nearest = 2.0f;
	for ( int i = 0; i < count; ++i )
	{
		CFuncCombineBallSpawner *field = dynamic_cast<CFuncCombineBallSpawner *>( nearby[i] );
		if ( !field || !field->m_enabled || !field->HasSpawnFlags( POWER_SUPPLY ) ||
			 field->m_remaining >= field->m_count || field->IsMarkedForDeletion() )
			continue;
		Vector a, b;
		field->WorldToEntitySpace( start, &a );
		field->WorldToEntitySpace( end, &b );
		float fraction;
		int side;
		bool inside;
		if ( IntersectRayWithBox( a, b - a, field->EntitySpaceMins() - extent,
			 field->EntitySpaceMaxs() + extent, 0, fraction, side, inside ) && fraction < nearest )
		{
			socket = field;
			nearest = fraction;
		}
	}
	if ( !socket )
		return false;

	ball->SetOwnerEntity( NULL );
	ball->m_spawner = socket;
	ball->m_previousHit = NULL;
	ball->m_struck = false;
	ball->m_velocity = vec3_origin;
	ball->m_fieldSpeed = random->RandomFloat( socket->m_minSpeed, socket->m_maxSpeed );
	ball->SetAbsOrigin( socket->WorldSpaceCenter() );
	ball->SetSolid( SOLID_BBOX );
	ball->Relink();
	ball->SetThink( &CPropCombineBall::FieldThink );
	ball->SetNextThink( gpGlobals->curtime );
	++socket->m_remaining;
	socket->m_onReturn.FireOutput( ball, socket );
	if ( socket->m_remaining == 1 )
		socket->m_onFirstReturn.FireOutput( ball, socket );
	return true;
}

bool IsAR2CombineBall( CBaseEntity *target )
{
	CPropCombineBall *ball = dynamic_cast<CPropCombineBall *>( target );
	return ball && !ball->m_fromField && !ball->m_spawner.Get();
}

bool IsCombineBallInField( CBaseEntity *target )
{
	CPropCombineBall *ball = dynamic_cast<CPropCombineBall *>( target );
	return ball && ball->m_spawner.Get();
}

void CPropCombineBall::FieldThink()
{
	CFuncCombineBallSpawner *field = static_cast<CFuncCombineBallSpawner *>( m_spawner.Get() );
	if ( !field ) { UTIL_Remove( this ); return; }
	SetNextThink( gpGlobals->curtime );
	field->MoveBall( this, gpGlobals->curtime - m_lastMove );
	m_lastMove = gpGlobals->curtime;
}

void CPropCombineBall::LeaveField( CBasePlayer *player )
{
	CFuncCombineBallSpawner *field = static_cast<CFuncCombineBallSpawner *>( m_spawner.Get() );
	m_spawner = NULL;
	SetOwnerEntity( player );
	SetThink( NULL );
	if ( field )
	{
		m_fromField = true;
		m_captureAfter = gpGlobals->curtime + 0.5f;
		field->BallGrabbed( this );
	}
}

void CPropCombineBall::OnPhysGunPickup( CBasePlayer *player )
{
	if ( !m_spawner ) return;
	objectparams_t params = g_PhysDefaultObjectParams;
	params.pGameData = this;
	IPhysicsObject *body = physenv->CreateSphereObject( m_flRadius, 0, GetAbsOrigin(), GetAbsAngles(), &params, false );
	if ( !body ) return;
	VPhysicsSetObject( body );
	SetMoveType( MOVETYPE_VPHYSICS );
	body->EnableGravity( false );
	body->EnableDrag( false );
	body->SetMass( 20.0f );
	body->Wake();
	LeaveField( player );
}

void CPropCombineBall::OnPhysGunDrop( CBasePlayer *player, bool launched )
{
	// DetachObject still uses the physics object to release the constraint.
	QAngle aim = player ? player->EyeAngles() : GetAbsAngles();
	if ( !launched )
	{
		aim[PITCH] += random->RandomInt( -55, 55 );
		aim[YAW] += random->RandomInt( -55, 55 );
	}
	AngleVectors( aim, &m_velocity );
	SetThink( &CPropCombineBall::ReleaseThink );
	SetNextThink( gpGlobals->curtime );
}

void CPropCombineBall::ReleaseThink()
{
	VPhysicsDestroyObject();
	SetMoveType( MOVETYPE_NONE );
	SetSolid( SOLID_NONE );
	m_velocity *= 1500.0f;
	m_mass = 20;
	m_lastMove = gpGlobals->curtime;
	m_expire = m_lastMove + 4.0f;
	EmitSound( "NPC_CombineBall.Launch" );
	SetThink( &CPropCombineBall::FlyThink );
	SetNextThink( gpGlobals->curtime );
}

void PuntCombineBall( CBaseEntity *target, CBasePlayer *player, const Vector &forward )
{
	CPropCombineBall *ball = static_cast<CPropCombineBall *>( target );
	ball->LeaveField( player );
	ball->m_velocity = forward;
	ball->ReleaseThink();
}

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
	SetSolid( m_spawner ? SOLID_BBOX : SOLID_NONE );
	if ( m_flRadius <= 0 ) m_flRadius = 10;
	if ( m_expire <= 0 ) m_expire = gpGlobals->curtime + 2;
	const Vector extent( m_flRadius, m_flRadius, m_flRadius );
	UTIL_SetSize( this, -extent, extent );
	m_lastMove = gpGlobals->curtime;
	m_lastBounce = m_lastMove - 1;
	SetThink( m_spawner ? &CPropCombineBall::FieldThink : &CPropCombineBall::FlyThink );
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
	// Several overlapping props can queue Explode for the same ball in one tick.
	if ( IsMarkedForDeletion() )
		return;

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
		if ( !npc || !npc->IsAlive() || npc->IRelationType( owner ) != D_HT || FClassnameIs( npc, "npc_strider" ) ) continue;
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
// Non-solid projectiles bypass SV_LinkEdict's trigger pass. Sweep only the
// part of each flight segment that was not blocked by a solid surface.
class CBallTriggerTrace : public IEntityEnumerator
{
public:
	explicit CBallTriggerTrace( const Ray_t &ray ) : m_ray( ray ) {}

	bool EnumEntity( IHandleEntity *handle )
	{
		CBaseEntity *trigger = gEntList.GetBaseEntity( handle->GetRefEHandle() );
		if ( !trigger || !trigger->IsSolidFlagSet( FSOLID_TRIGGER ) )
			return true;

		trace_t trace;
		enginetrace->ClipRayToEntity( m_ray, MASK_ALL, handle, &trace );
		if ( trace.DidHit() )
		{
			Hit &hit = m_hits[m_hits.AddToTail()];
			hit.trigger = trigger;
			hit.trace = trace;
		}
		return true;
	}

	void Touch( CBaseEntity *ball )
	{
		// Touch handlers can change the spatial partition during iteration.
		enginetrace->EnumerateEntities( m_ray, true, this );
		for ( int i = 0; i < m_hits.Count() && !ball->IsMarkedForDeletion(); ++i )
		{
			CBaseEntity *trigger = m_hits[i].trigger.Get();
			if ( trigger && !trigger->IsMarkedForDeletion() && trigger->IsSolidFlagSet( FSOLID_TRIGGER ) )
				ball->PhysicsMarkEntitiesAsTouching( trigger, m_hits[i].trace );
		}
	}

private:
	struct Hit
	{
		EHANDLE trigger;
		trace_t trace;
	};
	const Ray_t &m_ray;
	CUtlVector<Hit> m_hits;
};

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
	SetCheckUntouch( true );
	for ( int i = 0; i < 8 && remaining > 0; ++i )
	{
		trace_t tr;
		UTIL_TraceHull( pos, pos + remaining * m_velocity, -extent, extent, MASK_SHOT, &filter, &tr );
		if ( m_fromField && gpGlobals->curtime >= m_captureAfter &&
			 CFuncCombineBallSpawner::TryCapture( this, pos, tr.endpos ) )
			return;
		Ray_t segment;
		segment.Init( pos, tr.endpos, -extent, extent );
		CBallTriggerTrace triggers( segment );
		triggers.Touch( this );
		if ( IsMarkedForDeletion() )
			return;
		pos = tr.endpos;
		if ( tr.fraction == 1.0f ) break;
		remaining *= 1.0f - tr.fraction;
		CBaseEntity *hit = tr.m_pEnt;
		if ( tr.surface.flags & SURF_SKY ) { UTIL_Remove( this ); return; }
		// Swept flight bypasses VPhysicsShadowCollision. Forward the contact
		// to the strider once, even when the hull hit a leg's bone follower.
		CBaseEntity *strider = hit;
		if ( hit && !FClassnameIs( hit, "npc_strider" ) )
			strider = hit->GetOwnerEntity();
		if ( strider && FClassnameIs( strider, "npc_strider" ) )
		{
			SetAbsOrigin( pos );
			CTakeDamageInfo info( this, owner && owner->IsPlayer() ? owner : this, vec3_origin, pos,
				strider->GetMaxHealth() / 3 + 1, DMG_BLAST | DMG_PHYSGUN );
			strider->TakeDamage( info );
			Explode();
			return;
		}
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
		// Trace-driven motion bypasses the normal solid contact callback. Let
		// break-on-touch props apply their own damage filter and OnBreak outputs.
		if ( hit && hit->HasSpawnFlags( SF_PHYSPROP_TOUCH ) && dynamic_cast<CBreakableProp *>( hit ) )
		{
			SetAbsOrigin( pos );
			hit->Touch( this );
			if ( IsMarkedForDeletion() )
				return;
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
			DevMsg( 2, "AR2 ball rebound at %.2f on %s (%s) at %.1f %.1f %.1f\n",
				gpGlobals->curtime, hit ? hit->GetClassname() : "world",
				hit ? hit->GetDebugName() : "", pos.x, pos.y, pos.z );
		}
	}
	SetAbsOrigin( pos );
	SetNextThink( gpGlobals->curtime );
}
