// Orange Box APC missile guidance adapted to the legacy missile and vehicle APIs.
static ConVar sk_apc_missile_damage( "sk_apc_missile_damage", "15" );

class CInfoAPCMissileHint : public CBaseEntity
{
	DECLARE_CLASS( CInfoAPCMissileHint, CBaseEntity );
public:
	void Spawn()
	{
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		AddSolidFlags( FSOLID_NOT_SOLID );
		m_fEffects |= EF_NODRAW;
	}

	CBaseEntity *AimPoint( const Vector &source, const Vector &position, const Vector &velocity )
	{
		CBaseEntity *point = gEntList.FindEntityByName( NULL, m_target, this );
		if ( !point )
			return NULL;
		Vector toPoint = point->WorldSpaceCenter() - source;
		Vector toEnemy = position - source;
		float distance = VectorNormalize( toPoint );
		VectorNormalize( toEnemy );
		if ( DotProduct( toPoint, toEnemy ) < 0.866f )
			return NULL;

		// Intersect the next three seconds of travel with the hint in local space.
		Vector start, delta;
		VectorITransform( position, EntityToWorldTransform(), start );
		VectorIRotate( velocity * 3.0f, EntityToWorldTransform(), delta );
		float enter = 0, leave = 1;
		for ( int i = 0; i < 3; ++i )
		{
			if ( fabs( delta[i] ) < 0.001f )
			{
				if ( start[i] < EntitySpaceMins()[i] || start[i] > EntitySpaceMaxs()[i] )
					return NULL;
				continue;
			}
			float a = ( EntitySpaceMins()[i] - start[i] ) / delta[i];
			float b = ( EntitySpaceMaxs()[i] - start[i] ) / delta[i];
			enter = max( enter, min( a, b ) );
			leave = min( leave, max( a, b ) );
			if ( enter > leave )
				return NULL;
		}
		float arrival = distance / ( 800.0f * 3.0f );
		return arrival >= enter * enter && arrival <= leave * leave ? point : NULL;
	}
};
LINK_ENTITY_TO_CLASS( info_apc_missile_hint, CInfoAPCMissileHint );

class CAPCMissile;
static CUtlVector<CAPCMissile *> s_APCMissiles;

class CAPCMissile : public CMissile
{
	DECLARE_CLASS( CAPCMissile, CMissile );
	DECLARE_DATADESC();
public:
	// Registration also runs for missiles reconstructed from a save.
	CAPCMissile() { s_APCMissiles.AddToTail( this ); }
	~CAPCMissile() { s_APCMissiles.FindAndRemove( this ); }
	virtual int AugerHealth() const { return m_iMaxHealth - 25; }
	virtual void DoExplosion();
	void Launch( CBaseEntity *enemy, string_t hint, const Vector &velocity );
	void LaunchDying( const Vector &velocity );
	void EndFlight();
	void Guide();
	void Impact( CBaseEntity *other );
private:
	EHANDLE m_hEnemyTarget;
	EHANDLE m_hHintTarget;
	string_t m_iszHint;
	float m_flIgnition;
};
LINK_ENTITY_TO_CLASS( apc_missile, CAPCMissile );
BEGIN_DATADESC( CAPCMissile )
	DEFINE_FIELD( CAPCMissile, m_hEnemyTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( CAPCMissile, m_hHintTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( CAPCMissile, m_iszHint, FIELD_STRING ),
	DEFINE_FIELD( CAPCMissile, m_flIgnition, FIELD_TIME ),
	DEFINE_FUNCTION( CAPCMissile, EndFlight ),
	DEFINE_FUNCTION( CAPCMissile, Guide ),
	DEFINE_FUNCTION( CAPCMissile, Impact ),
END_DATADESC()

CMissile *FindAPCMissileInCone( const Vector &origin, const Vector &direction, float degrees )
{
	float limit = cosf( DEG2RAD( degrees ) );
	for ( int i = s_APCMissiles.Count() - 1; i >= 0; --i )
	{
		CAPCMissile *missile = s_APCMissiles[i];
		if ( !missile->IsSolid() || missile->IsMarkedForDeletion() )
			continue;
		Vector delta = missile->GetAbsOrigin() - origin;
		VectorNormalize( delta );
		if ( DotProduct( delta, direction ) > limit )
			return missile;
	}
	return NULL;
}

void CAPCMissile::Launch( CBaseEntity *enemy, string_t hint, const Vector &velocity )
{
	m_hEnemyTarget = enemy;
	m_iszHint = hint;
	m_flIgnition = gpGlobals->curtime + 0.3f;
	DumbFire( sk_apc_missile_damage.GetFloat() );
	AddFlag( FL_NOTARGET );
	m_fEffects |= EF_NOSHADOW;
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetAbsVelocity( velocity );
	SetTouch( &CAPCMissile::Impact );
	SetThink( &CAPCMissile::Guide );
	SetNextThink( m_flIgnition );
}

// Rockets from a destroyed launcher never acquire a new target.
void CAPCMissile::LaunchDying( const Vector &velocity )
{
	Launch( NULL, NULL_STRING, velocity );
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	SetThink( &CAPCMissile::EndFlight );
	SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.3f, 0.5f ) );
}

void CAPCMissile::EndFlight()
{
	if ( random->RandomFloat( 0, 1 ) < 0.3f )
	{
		StingerExplode();
		return;
	}
	if ( m_pRocketTrail )
		m_pRocketTrail->m_bDamaged = true;
	m_flAugerTime = gpGlobals->curtime + random->RandomFloat( 1, 2 );
	SetThink( &CMissile::AugerThink );
	SetNextThink( gpGlobals->curtime );
}

void CAPCMissile::Guide()
{
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	CBaseEntity *enemy = m_hEnemyTarget;
	float elapsed = gpGlobals->curtime - m_flIgnition;
	if ( elapsed > 15.0f )
	{
		UTIL_Remove( this );
		return;
	}
	SetNextThink( gpGlobals->curtime + 0.05f );
	if ( !enemy || !GetOwnerEntity() )
		return;

	const Vector &source = GetAbsOrigin();
	Vector target = enemy->BodyTarget( source, false );
	Vector velocity = enemy->GetSmoothedVelocity();
	velocity.z = 0;
	if ( !m_hHintTarget && m_iszHint != NULL_STRING )
	{
		CBaseEntity *it = NULL;
		while ( ( it = gEntList.FindEntityByName( it, m_iszHint, this ) ) != NULL )
		{
			CInfoAPCMissileHint *hint = dynamic_cast<CInfoAPCMissileHint *>( it );
			if ( hint )
				m_hHintTarget = hint->AimPoint( source, target, velocity );
			if ( m_hHintTarget )
				break;
		}
	}

	float blend = 0.125f;
	if ( m_hHintTarget )
		target = m_hHintTarget->WorldSpaceCenter();
	else if ( enemy->Classify() != CLASS_BULLSEYE )
	{
		Vector fromTarget = source - target;
		Vector fromLauncher = GetOwnerEntity()->GetAbsOrigin() - target;
		if ( DotProduct2D( fromTarget.AsVector2D(), fromLauncher.AsVector2D() ) < 0 )
			return;

		float a = velocity.LengthSqr() - 800.0f * 800.0f;
		float b = -2 * DotProduct( fromTarget, velocity );
		float discriminant = b * b - 4 * a * fromTarget.LengthSqr();
		if ( discriminant >= 0 && fabs( a ) > 0.001f )
		{
			float root = sqrt( discriminant );
			float t = max( ( -b + root ) / ( 2 * a ), ( -b - root ) / ( 2 * a ) );
			if ( t > 0 )
				target += velocity * t;
		}
		blend = elapsed < 0.6f ? 0.1f :
			RemapVal( clamp( fromTarget.Length(), 1250.0f, 2250.0f ), 1250.0f, 2250.0f, 0.01f, 0.025f );
	}

	Vector desired = target - source;
	VectorNormalize( desired );
	Vector heading = GetAbsVelocity();
	VectorNormalize( heading );
	heading += ( desired - heading ) * blend;
	VectorNormalize( heading );
	QAngle angles;
	VectorAngles( heading, angles );
	SetAbsAngles( angles );
	SetAbsVelocity( heading * 800.0f );
}

void CAPCMissile::Impact( CBaseEntity *other )
{
	if ( !other || ( !other->IsSolid() && !other->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS ) ) )
		return;
	SetTouch( NULL );
	StingerExplode();
}

void CAPCMissile::DoExplosion()
{
	if ( GetWaterLevel() )
	{
		CEffectData data;
		data.m_vOrigin = WorldSpaceCenter();
		data.m_flMagnitude = data.m_flScale = 128;
		DispatchEffect( "WaterSurfaceExplosion", data );
	}
	else
		ExplosionCreate( GetAbsOrigin(), GetAbsAngles(), GetOwnerEntity(), m_flDamage, 100, true );
}
