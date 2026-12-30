// Airboat SMG sweeps adapted from the Orange Box metropolice AI.
// The legacy server has no shared burst regulator. Count actual weapon
// events so restoring mid-animation cannot grant extra shots or hits.

static ConVar ai_debug_airboat_bursts( "ai_debug_airboat_bursts", "0", FCVAR_CHEAT );
ConVar	sk_metropolice_stitch_reaction( "sk_metropolice_stitch_reaction","1.0");
ConVar	sk_metropolice_stitch_tight_hitcount( "sk_metropolice_stitch_tight_hitcount","2");
ConVar	sk_metropolice_stitch_at_hitcount( "sk_metropolice_stitch_at_hitcount","1");
ConVar	sk_metropolice_stitch_along_hitcount( "sk_metropolice_stitch_along_hitcount","2");
#define SF_METROPOLICE_NO_FAR_STITCH		0x00400000
#define AIM_ALONG_SIDE_LINE_OF_DEATH_DISTANCE		300.0f
#define AIM_ALONG_SIDE_STEER_DISTANCE				200.0f
#define AIM_ALONG_SIDE_LINE_OF_DEATH_LEAD_TIME		0.0f
#define AIM_IN_FRONT_OF_DEFAULT_STITCH_LENGTH		1000.0f

bool CNPC_MetroPolice::IsEnemyInAnAirboat() const
{
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy || !enemy->IsPlayer() )
		return false;

	CBaseEntity *boat = static_cast<CBasePlayer *>( enemy )->GetVehicleEntity();
	return boat && FClassnameIs( boat, "prop_vehicle_airboat" );
}

// SE2007 uses POOR pistol and VERY_GOOD SMG proficiency. The legacy
// proficiency table has different scales, so apply the OB values here.
Vector CNPC_MetroPolice::GetWeaponSpread( CBaseCombatWeapon *weapon, CBaseEntity *target )
{
	if ( weapon && target == GetEnemy() && IsEnemyInAnAirboat() )
	{
		if ( FClassnameIs( weapon, "weapon_pistol" ) )
			return VECTOR_CONE_5DEGREES * 2.5f;
		if ( FClassnameIs( weapon, "weapon_smg1" ) )
			return VECTOR_CONE_5DEGREES * ( 5.0f / 3.0f );
	}
	return BaseClass::GetWeaponSpread( weapon, target );
}

float CNPC_MetroPolice::GetWeaponBias( CBaseCombatWeapon *weapon )
{
	if ( weapon && FClassnameIs( weapon, "weapon_smg1" ) && IsEnemyInAnAirboat() )
		return 0.75f;
	return BaseClass::GetWeaponBias( weapon );
}

// Require the boat to start a sweep, but keep the remaining rounds and
// hit budget when the driver dismounts during an attack animation.
bool CNPC_MetroPolice::HasBurstTarget() const
{
	return GetActiveWeapon() && FClassnameIs( GetActiveWeapon(), "weapon_smg1" ) &&
		GetEnemy() && GetEnemy()->IsPlayer() && GetEnemy()->IsAlive();
}

bool CNPC_MetroPolice::CanStitchAirboat() const
{
	return HasBurstTarget() && IsEnemyInAnAirboat();
}

CBaseEntity *CNPC_MetroPolice::GetShootTarget()
{
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy || !enemy->IsPlayer() )
		return enemy;

	CBaseEntity *vehicle = static_cast<CBasePlayer *>( enemy )->GetVehicleEntity();
	return vehicle ? vehicle : enemy;
}

static Vector StitchPoint( CBaseEntity *target, const Vector &fraction )
{
	bool local = target->IsBoundsDefinedInEntitySpace();
	Vector lo = local ? target->EntitySpaceMins() : target->WorldAlignMins();
	Vector hi = local ? target->EntitySpaceMaxs() : target->WorldAlignMaxs();
	Vector point;
	for ( int i = 0; i < 3; ++i )
		point[i] = lo[i] + fraction[i] * ( hi[i] - lo[i] );

	if ( !local )
		return point + target->GetAbsOrigin();
	Vector result;
	target->EntityToWorldSpace( point, &result );
	return result;
}

Vector CNPC_MetroPolice::StitchAimTarget( bool noisy )
{
	Vector point( 0.5f, 0.5f, 0.08f );
	if ( noisy )
	{
		point.x = random->RandomFloat( 0.25f, 0.75f );
		point.y = random->RandomFloat( 0.25f, 0.75f );
	}
	return StitchPoint( GetShootTarget(), point );
}

int CNPC_MetroPolice::CountShotsInTime( float seconds )
{
	return clamp( int( seconds / GetActiveWeapon()->GetFireRate() + 0.5f ), 2, GetActiveWeapon()->GetMaxClip1() );
}

int CNPC_MetroPolice::SetupBurstShotRegulator( float seconds )
{
	m_nBurstShots = min( CountShotsInTime( seconds ), GetActiveWeapon()->Clip1() );
	m_nBurstHits = 0;
	return m_nBurstShots;
}

void CNPC_MetroPolice::PredictShootTargetPosition( float flDeltaTime, float flMinLeadDist, float flAddVelocity, Vector *pVecTarget, Vector *pVecTargetVelocity )
{
	CBaseEntity *pShootTarget = GetShootTarget();
	*pVecTarget = StitchAimTarget( true );

	Vector vecSmoothedVel = pShootTarget->GetSmoothedVelocity();

	if( (pShootTarget->GetFlags() & FL_ONGROUND) == 0 )
	{
		vecSmoothedVel.z = 0.0f;
	}

	Vector vecVelocity;
	AngularImpulse angImpulse;
	QAngle angularVelocity;
	pShootTarget->GetVelocity( &vecVelocity, &angularVelocity );
	QAngleToAngularImpulse( angularVelocity, angImpulse );

	Vector vecLeadVector;
	VMatrix rotationMatrix;
	float flAngVel = VectorNormalize( angImpulse );
	flAngVel -= 30.0f;
	if ( flAngVel > 0.0f )
	{
		MatrixBuildRotationAboutAxis( rotationMatrix, angImpulse, flAngVel * flDeltaTime * 0.333f );
		Vector3DMultiply( rotationMatrix, vecSmoothedVel, vecLeadVector );
	}
	else
	{
		vecLeadVector = vecSmoothedVel;
	}

	if ( flAddVelocity != 0.0f )
	{
		Vector vecForward;
		pShootTarget->GetVectors( &vecForward, NULL, NULL );
		VectorMA( vecLeadVector, flAddVelocity, vecForward,	vecLeadVector );
	}

	*pVecTargetVelocity = vecLeadVector;

	if ( (vecLeadVector.LengthSqr() * flDeltaTime * flDeltaTime) < flMinLeadDist * flMinLeadDist )
	{
		VectorNormalize( vecLeadVector );
		vecLeadVector *= flMinLeadDist;
	}
	else
	{
		vecLeadVector *= flDeltaTime;
	}

	*pVecTarget += vecLeadVector;
}

#define AIM_AT_NEAR_DISTANCE_MIN		400.0f
#define AIM_AT_NEAR_DISTANCE_MAX		1000.0f
#define AIM_AT_NEAR_DISTANCE_DELTA		(AIM_AT_NEAR_DISTANCE_MAX - AIM_AT_NEAR_DISTANCE_MIN)
#define AIM_AT_NEAR_DISTANCE_BONUS  	-200.0f

#define AIM_AT_FAR_DISTANCE_MIN			2000.0f
#define AIM_AT_FAR_DISTANCE_BONUS_DISTANCE	500.0f
#define AIM_AT_FAR_DISTANCE_BONUS  		200.0f	// Add this much bonus after each BONUS_DISTANCE

float CNPC_MetroPolice::ComputeDistanceStitchModifier( float flDistanceToTarget ) const
{
	if ( flDistanceToTarget < AIM_AT_NEAR_DISTANCE_MIN )
	{
		return AIM_AT_NEAR_DISTANCE_BONUS;
	}

	if ( flDistanceToTarget < AIM_AT_NEAR_DISTANCE_MAX )
	{
		float flFraction = 1.0f - ((flDistanceToTarget - AIM_AT_NEAR_DISTANCE_MIN) / AIM_AT_NEAR_DISTANCE_DELTA);
		return flFraction * AIM_AT_NEAR_DISTANCE_BONUS;
	}

	if ( flDistanceToTarget > AIM_AT_FAR_DISTANCE_MIN )
	{
		float flFactor = (flDistanceToTarget - AIM_AT_FAR_DISTANCE_MIN) / AIM_AT_FAR_DISTANCE_BONUS_DISTANCE;
		return flFactor * AIM_AT_FAR_DISTANCE_BONUS;
	}

	return 0.0f;
}

#define TIGHT_GROUP_MIN_DIST 750.0f
#define TIGHT_GROUP_MIN_SPEED 400.0f

void CNPC_MetroPolice::AimBurstTightGrouping( float flShotTime )
{
	SetupBurstShotRegulator( flShotTime );

	float flDistToTargetSqr = GetShootTarget()->WorldSpaceCenter().DistToSqr( Weapon_ShootPosition() );

	int nHitCount = sk_metropolice_stitch_tight_hitcount.GetInt();

	Vector vecTargetVel;
	GetShootTarget()->GetVelocity( &vecTargetVel, NULL );
	if (( flDistToTargetSqr > TIGHT_GROUP_MIN_DIST*TIGHT_GROUP_MIN_DIST ) ||
		( vecTargetVel.LengthSqr() > TIGHT_GROUP_MIN_SPEED * TIGHT_GROUP_MIN_SPEED ))
	{
		m_nMaxBurstHits = random->RandomInt( nHitCount, nHitCount + 1 );
	}
	else
	{
		m_nMaxBurstHits = random->RandomInt( 2 * nHitCount - 1, 2 * nHitCount + 1 );
	}

	m_nBurstMode = BURST_TIGHT_GROUPING;

	m_vecBurstTargetPos = GetEnemy()->WorldSpaceCenter();
}

#define AIM_AT_TIME_DELTA_SPEED 100.0f
#define AIM_AT_TIME_DELTA_DIST 500.0f
#define AIM_AT_TIME_SPEED_COUNT 6
#define AIM_AT_TIME_DIST_COUNT 7

// Bilinear lookup by speed and distance, using the SE2007 tuning.
static const float s_pReactionFraction[AIM_AT_TIME_DIST_COUNT][AIM_AT_TIME_SPEED_COUNT] =
{
	{  0.5f, 0.5f,  0.5f,  0.5f,  0.5f, 1.0f },
	{  0.5f, 0.5f,  0.5f,  0.5f, 0.75f, 1.0f },
	{  0.5f, 0.5f,  0.5f, 0.65f,  0.8f, 1.0f },
	{  0.5f, 0.5f,  0.5f, 0.75f,  1.0f, 1.0f },
	{  0.5f, 0.5f, 0.75f,  1.0f,  1.0f, 1.0f },
	{ 0.75f, 1.0f,  1.0f,  1.0f,  1.0f, 1.0f },
	{  1.0f, 1.0f,  1.0f,  1.0f,  1.0f, 1.0f },
};

float CNPC_MetroPolice::AimBurstAtReactionTime( float flReactionTime, float flDistToTarget, float flCurrentSpeed )
{
	flReactionTime *= max( 0.1f, sk_metropolice_stitch_reaction.GetFloat() );

	if ( IsEnemyInAnAirboat() )
	{
		float u = flCurrentSpeed / AIM_AT_TIME_DELTA_SPEED;
		float v = flDistToTarget / AIM_AT_TIME_DELTA_DIST;
		int nu = (int)u;
		int nv = (int)v;
		if (( nu < AIM_AT_TIME_SPEED_COUNT - 1 ) && ( nv < AIM_AT_TIME_DIST_COUNT - 1 ))
		{
			float fu = u - nu;
			float fv = v - nv;
			float flReactionFactor = s_pReactionFraction[nv][nu] * (1.0f - fu) * (1.0f - fv);
			flReactionFactor += s_pReactionFraction[nv+1][nu] * (1.0f - fu) * fv;
			flReactionFactor += s_pReactionFraction[nv][nu+1] * fu * (1.0f - fv);
			flReactionFactor += s_pReactionFraction[nv+1][nu+1] * fu * fv;

			flReactionTime *= flReactionFactor;
		}
	}

	return flReactionTime;
}

#define AIM_AT_SHOT_DELTA_SPEED 100.0f
#define AIM_AT_SHOT_DELTA_DIST 500.0f
#define AIM_AT_SHOT_SPEED_COUNT 6
#define AIM_AT_SHOT_DIST_COUNT 6

// Extra hits allowed for slow boats at short range.
static const float s_pShotCountFraction[AIM_AT_SHOT_DIST_COUNT][AIM_AT_SHOT_SPEED_COUNT] =
{
	{  3.0f, 3.0f,  2.5f,  1.5f,  1.0f, 0.0f },
	{  3.0f, 3.0f,  2.5f,  1.25f, 0.5f, 0.0f },
	{  2.5f, 2.5f,  2.0f,  1.0f,  0.0f, 0.0f },
	{  2.0f, 2.0f,  1.5f,  0.5f,  0.0f, 0.0f },
	{  1.0f, 1.0f,  1.0f,  0.5f,  0.0f, 0.0f },
	{  0.0f, 0.0f,  0.0f,  0.0f,  0.0f, 0.0f },
};

int CNPC_MetroPolice::AimBurstAtSetupHitCount( float flDistToTarget, float flCurrentSpeed )
{
	int nHitCount = sk_metropolice_stitch_at_hitcount.GetInt();
	m_nMaxBurstHits = random->RandomInt( nHitCount, nHitCount + 1 );

	if ( IsEnemyInAnAirboat() )
	{
		float u = flCurrentSpeed / AIM_AT_SHOT_DELTA_SPEED;
		float v = flDistToTarget / AIM_AT_SHOT_DELTA_DIST;
		int nu = (int)u;
		int nv = (int)v;
		if (( nu < AIM_AT_SHOT_SPEED_COUNT - 1 ) && ( nv < AIM_AT_SHOT_DIST_COUNT - 1 ))
		{
			float fu = u - nu;
			float fv = v - nv;
			float flShotFactor = s_pShotCountFraction[nv][nu] * (1.0f - fu) * (1.0f - fv);
			flShotFactor += s_pShotCountFraction[nv+1][nu] * (1.0f - fu) * fv;
			flShotFactor += s_pShotCountFraction[nv][nu+1] * fu * (1.0f - fv);
			flShotFactor += s_pShotCountFraction[nv+1][nu+1] * fu * fv;

			int nExtraShots = nHitCount * flShotFactor;
			m_nMaxBurstHits += random->RandomInt( nExtraShots, nExtraShots + 1 );
			return nExtraShots;
		}
	}

	return 0;
}

#define AIM_AT_DEFAULT_STITCH_SHOT_DIST	40.0f
#define AIM_AT_SPEED_BONUS				200.0f
#define AIM_AT_REACTION_TIME_FRACTION	0.8f
#define AIM_AT_NEAR_REACTION_TIME_FRACTION	0.3f
#define AIM_AT_STEER_DISTANCE			125.0f

void CNPC_MetroPolice::AimBurstAtEnemy( float flReactionTime )
{
	Vector vecVelocity;
	GetShootTarget()->GetVelocity( &vecVelocity, NULL );
	float flCurrentSpeed = vecVelocity.Length();
	float flDistToTarget = ( GetShootTarget()->WorldSpaceCenter() - Weapon_ShootPosition() ).Length2D();

	flReactionTime = AimBurstAtReactionTime( flReactionTime, flDistToTarget, flCurrentSpeed );

	int nShotCount = SetupBurstShotRegulator( flReactionTime );

	bool bIsInVehicle = IsEnemyInAnAirboat();
	if ( bIsInVehicle )
	{
		m_nBurstMode = BURST_LOCK_ON_AFTER_HIT;
		m_flBurstSteerDistance = AIM_AT_STEER_DISTANCE;
	}
	else
	{
		m_nBurstMode = BURST_ACTIVE;
		m_flBurstSteerDistance = 0;
	}

	int nExtraShots = AimBurstAtSetupHitCount( flDistToTarget, flCurrentSpeed );
	float flExtraTime = ( nExtraShots * GetActiveWeapon()->GetFireRate() ) + (1.0f - AIM_AT_REACTION_TIME_FRACTION) * flReactionTime;
	float flReactionFraction = 1.0f - flExtraTime / flReactionTime;
	if ( flReactionFraction < 0.5f )
	{
		flReactionFraction = 0.5f;
	}

	float flFirstHitTime = flReactionTime * flReactionFraction;
	Vector vecShootAt, vecShootAtVel;
	PredictShootTargetPosition( flFirstHitTime, 0.0f, 0.0f, &vecShootAt, &vecShootAtVel );

	Vector vecDelta;
	VectorSubtract( vecShootAt, Weapon_ShootPosition(), vecDelta );
	float flDistanceToTarget = vecDelta.Length();

	vecDelta.z = 0.0f;

	float flMaxStitchDistance = VectorNormalize( vecDelta );
	flMaxStitchDistance -= 50.0f;
	if ( flMaxStitchDistance < 0 )
	{
		flMaxStitchDistance = 0.0f;
	}

	float flStitchLength = nShotCount * AIM_AT_DEFAULT_STITCH_SHOT_DIST;

	flStitchLength += ComputeDistanceStitchModifier( flDistanceToTarget );

	if ( bIsInVehicle )
	{
		Vector vecEnemyVelocity = GetShootTarget()->GetSmoothedVelocity();
		if( (GetShootTarget()->GetFlags() & FL_ONGROUND) == 0 )
		{
			vecEnemyVelocity.z = 0.0f;
		}

		float flEnemySpeed = VectorNormalize( vecEnemyVelocity );
		flStitchLength += AIM_AT_SPEED_BONUS * ( flEnemySpeed / 100.0f );

		Vector vecAcross;
		CrossProduct( vecEnemyVelocity, Vector( 0, 0, 1 ), vecAcross );
		VectorNormalize( vecAcross );

		Vector eyeForward;
		AngleVectors( GetEnemy()->EyeAngles(), &eyeForward );
		if ( DotProduct( vecAcross, eyeForward ) < 0.0f )
		{
			vecAcross *= -1.0f;
		}

		float flMinAdd = RemapVal( flEnemySpeed, 0.0f, 200.0f, 70.0f, 30.0f );
		VectorMA( vecShootAt, random->RandomFloat( flMinAdd, 100.0f ), vecAcross, vecShootAt );
	}

	Vector vecStitchStart, vecStitchEnd;
	VectorMA( vecShootAt, -min( flStitchLength * flReactionFraction, flMaxStitchDistance ), vecDelta, vecStitchStart );
	VectorMA( vecShootAt, flStitchLength * (1.0f - flReactionFraction), vecDelta, vecStitchEnd );

	trace_t	trace;
	UTIL_TraceLine( vecStitchStart, vecStitchStart + Vector( 0, 0, -512 ), (MASK_SOLID_BRUSHONLY | MASK_WATER), NULL, COLLISION_GROUP_NONE, &trace );
	m_vecBurstTargetPos = trace.endpos;
	VectorSubtract( vecStitchEnd, m_vecBurstTargetPos, m_vecBurstDelta );

	m_vecBurstLineOfDeathOrigin = m_vecBurstTargetPos;
	m_vecBurstLineOfDeathDelta = m_vecBurstDelta;

	m_vecBurstDelta /= (nShotCount - 1);
}

void CNPC_MetroPolice::AimBurstAlongSideOfEnemy( float flFollowTime )
{
	flFollowTime *= sk_metropolice_stitch_reaction.GetFloat();

	int nShotCount = SetupBurstShotRegulator( flFollowTime );

	int nHitCount = sk_metropolice_stitch_along_hitcount.GetInt();
	m_nMaxBurstHits = random->RandomInt( nHitCount, nHitCount + 1 );
	m_nBurstMode = BURST_LOCK_ON_AFTER_HIT;

	Vector vecShootAt, vecShootAtVel, vecAcross;
	PredictShootTargetPosition( AIM_ALONG_SIDE_LINE_OF_DEATH_LEAD_TIME, 225.0f, 0.0f, &vecShootAt, &vecShootAtVel );
	CrossProduct( vecShootAtVel, Vector( 0, 0, 1 ), vecAcross );
	VectorNormalize( vecAcross );

	Vector vecSidePoint;
	Vector vecTargetToGun;
	VectorSubtract( Weapon_ShootPosition(), vecShootAt, vecTargetToGun );
	float flSign = ( DotProduct( vecTargetToGun, vecAcross ) > 0.0f ) ? 1.0f : -1.0f;
	float flDist = AIM_ALONG_SIDE_LINE_OF_DEATH_DISTANCE + random->RandomFloat( 0.0f, 50.0f );
	VectorMA( vecShootAt, flSign * flDist, vecAcross, vecSidePoint );

	vecShootAtVel.z = 0.0f;
	float flTargetSpeed = VectorNormalize( vecShootAtVel );
	float flStitchLength = max( AIM_IN_FRONT_OF_DEFAULT_STITCH_LENGTH, flTargetSpeed * flFollowTime * 0.9f );

	m_vecBurstLineOfDeathOrigin = vecSidePoint;
	VectorMultiply( vecShootAtVel, flStitchLength, m_vecBurstLineOfDeathDelta );

	float flExtraDist = random->RandomFloat( 25.0f, 50.0f );
	VectorNormalize( vecTargetToGun );
	if ( flSign * DotProduct( vecTargetToGun, vecShootAtVel ) < 0.1f )
	{
		flExtraDist += 100.0f;
	}
	VectorMA( m_vecBurstLineOfDeathDelta, flSign * flExtraDist, vecAcross, m_vecBurstLineOfDeathDelta );

	m_flBurstSteerDistance = AIM_ALONG_SIDE_STEER_DISTANCE;
	m_vecBurstDelta = m_vecBurstLineOfDeathDelta;
	m_vecBurstTargetPos = m_vecBurstLineOfDeathOrigin;

	VectorMA( m_vecBurstTargetPos, -flSign * AIM_ALONG_SIDE_STEER_DISTANCE, vecAcross, m_vecBurstTargetPos );
	m_vecBurstDelta /= (nShotCount - 1);
}

#define STEER_LINE_OF_DEATH_MAX_DISTANCE 250.0f

void CNPC_MetroPolice::SteerBurstWithinLineOfDeath( )
{
	Vector vecShootAt;
	vecShootAt = StitchAimTarget( false );

	Vector vecPointOnLineOfDeath;
	CalcClosestPointOnLine( m_vecBurstTargetPos, m_vecBurstLineOfDeathOrigin, m_vecBurstLineOfDeathOrigin + m_vecBurstLineOfDeathDelta, vecPointOnLineOfDeath );

	Vector vecDelta;
	VectorSubtract( vecShootAt, vecPointOnLineOfDeath, vecDelta );
	if ( vecDelta.LengthSqr( ) <= m_flBurstSteerDistance * m_flBurstSteerDistance )
	{
		VectorSubtract( vecShootAt, m_vecBurstTargetPos, m_vecBurstDelta );
		if ( m_vecBurstDelta.LengthSqr() > (STEER_LINE_OF_DEATH_MAX_DISTANCE * STEER_LINE_OF_DEATH_MAX_DISTANCE) )
		{
			VectorNormalize( m_vecBurstDelta );
			m_vecBurstDelta *= STEER_LINE_OF_DEATH_MAX_DISTANCE;
		}
	}
	else
	{
		Vector vecNext = m_vecBurstTargetPos + m_vecBurstDelta;

		float t;
		CalcClosestPointOnLine( vecNext, m_vecBurstLineOfDeathOrigin, m_vecBurstLineOfDeathOrigin + m_vecBurstLineOfDeathDelta, vecPointOnLineOfDeath, &t );
		if (( t < -0.1f ) || ( t > 1.1f ))
		{
			m_vecBurstDelta *= -1.0f;

			Vector vecBurstDir = m_vecBurstDelta;
			float flLength = VectorNormalize( vecBurstDir );
			vecBurstDir *= random->RandomFloat( -flLength * 0.5f, flLength * 0.5f );

			m_vecBurstTargetPos += vecBurstDir;
		}
	}
}

Vector CNPC_MetroPolice::ComputeBurstLockOnTrajectory( const Vector &shootOrigin )
{
	Vector vecTrajectory;
	VectorSubtract( GetEnemy()->WorldSpaceCenter(), shootOrigin, vecTrajectory );
	VectorNormalize( vecTrajectory );
	return vecTrajectory;
}

Vector CNPC_MetroPolice::ComputeBurstDeliberatelyMissTrajectory( const Vector &shootOrigin )
{
	m_vecBurstTargetPos.z += 8.0f;

	Vector vecTrajectory;
	VectorSubtract( m_vecBurstTargetPos, shootOrigin, vecTrajectory );
	VectorNormalize( vecTrajectory );
	return vecTrajectory;
}

Vector CNPC_MetroPolice::ComputeBurstTrajectory( const Vector &shootOrigin )
{
	Vector noise;
	CrossProduct( m_vecBurstDelta, Vector( 0, 0, 1 ), noise );
	VectorNormalize( noise );
	Vector aim = m_vecBurstTargetPos;
	float spread = 32.0f;
	if ( !IsEnemyInAnAirboat() )
	{
		// In Orange Box a sweep passing under a jumping player tracks torso height.
		CBaseEntity *enemy = GetEnemy();
		Vector pos = aim - enemy->GetAbsOrigin() - enemy->WorldAlignMins();
		for ( int i = 0; i < 3; ++i )
			pos[i] /= max( 1.0f, enemy->WorldAlignSize()[i] );
		if ( IsPointInBox( pos, Vector( -0.1f, -0.1f, -0.7f ), Vector( 1.1f, 1.1f, 1.1f ) ) )
			aim.z = enemy->WorldSpaceCenter().z;
		spread = 16.0f;
	}
	Vector direction = aim - shootOrigin + noise * random->RandomFloat( -spread, spread );
	VectorNormalize( direction );
	SteerBurstWithinLineOfDeath();
	m_vecBurstTargetPos += m_vecBurstDelta;
	return direction;
}

Vector CNPC_MetroPolice::AimCloseToTargetButMiss( CBaseEntity *pTarget, const Vector &shootOrigin )
{
	Vector vecNormalizedSpace;
	Vector offset = shootOrigin - pTarget->GetAbsOrigin() - pTarget->WorldAlignMins();
	for ( int i = 0; i < 3; ++i )
		vecNormalizedSpace[i] = offset[i] / max( 1.0f, pTarget->WorldAlignSize()[i] );
	vecNormalizedSpace -= Vector( 0.5f, 0.5f, 0.5f );
	float flDist = VectorNormalize( vecNormalizedSpace );
	float flMinRadius = flDist * sqrtf( 3.0f / max( 0.01f, flDist * flDist - 3.0f ) );

	Vector vecRandomDir;
	vecRandomDir.Random( -1.0f, 1.0f );
	VectorMA( vecRandomDir, -DotProduct( vecNormalizedSpace, vecRandomDir ), vecNormalizedSpace, vecRandomDir );
	VectorNormalize( vecRandomDir );
	vecRandomDir *= flMinRadius;

	vecRandomDir *= 0.5f;
	vecRandomDir += Vector( 0.5f, 0.5f, 0.5f );

	Vector vecBodyTarget;
	vecBodyTarget = StitchPoint( pTarget, vecRandomDir );
	vecBodyTarget -= shootOrigin;
	VectorNormalize( vecBodyTarget );
	return vecBodyTarget;
}

#define MIN_TIGHT_BURST_DIST 1000.0f
#define MAX_TIGHT_BURST_DIST 2000.0f
Vector CNPC_MetroPolice::ComputeTightBurstTrajectory( const Vector &shootOrigin )
{
	CBaseEntity *pEnemy = GetEnemy();
	if ( !pEnemy )
	{
		return BaseClass::GetActualShootTrajectory( shootOrigin );
	}

	if ( m_nBurstHits >= m_nMaxBurstHits )
	{
		return AimCloseToTargetButMiss( pEnemy, shootOrigin );
	}

	float flDist = shootOrigin.DistTo( pEnemy->WorldSpaceCenter() );
	float flMin = -0.2f;
	float flMax = 1.2f;
	if ( flDist > MIN_TIGHT_BURST_DIST )
	{
		flDist = clamp( flDist, MIN_TIGHT_BURST_DIST, MAX_TIGHT_BURST_DIST );
		flMin = SimpleSplineRemapVal( flDist, MIN_TIGHT_BURST_DIST, MAX_TIGHT_BURST_DIST, -0.2f, -0.7f );
		flMax = SimpleSplineRemapVal( flDist, MIN_TIGHT_BURST_DIST, MAX_TIGHT_BURST_DIST, 1.2f, 1.7f );
	}

	Vector vecBodyTarget;
	Vector fraction;
	fraction.Random( flMin, flMax );
	fraction.z = random->RandomFloat( flMin, flMax * 0.75f );
	vecBodyTarget = StitchPoint( pEnemy, fraction );
	vecBodyTarget -= shootOrigin;
	VectorNormalize( vecBodyTarget );
	return vecBodyTarget;
}

Vector CNPC_MetroPolice::GetActualShootTrajectory( const Vector &shootOrigin )
{
	if ( !HasBurstTarget() )
		return BaseClass::GetActualShootTrajectory( shootOrigin );

	switch ( m_nBurstMode )
	{
	case BURST_NOT_ACTIVE:
		return BaseClass::GetActualShootTrajectory( shootOrigin );

	case BURST_LOCKED_ON:
		if ( m_nBurstHits < m_nMaxBurstHits )
		{
			return ComputeBurstLockOnTrajectory( shootOrigin );
		}

		m_vecBurstTargetPos = StitchPoint( GetShootTarget(), Vector( 0.5f, 0.5f, 1.0f ) );
		m_nBurstMode = BURST_DELIBERATELY_MISS;

	case BURST_DELIBERATELY_MISS:
		return ComputeBurstDeliberatelyMissTrajectory( shootOrigin );

	case BURST_LOCK_ON_AFTER_HIT:
		{
			CBaseEntity *target = GetShootTarget();
			if ( target->IsBoundsDefinedInEntitySpace() )
			{
				Vector pos;
				target->WorldToEntitySpace( m_vecBurstTargetPos, &pos );
				if ( !IsPointInBox( pos, target->EntitySpaceMins(), target->EntitySpaceMaxs() ) )
					return ComputeBurstTrajectory( shootOrigin );
			}
			else if ( !IsPointInBox( m_vecBurstTargetPos - target->GetAbsOrigin(),
				target->WorldAlignMins(), target->WorldAlignMaxs() ) )
			{
				return ComputeBurstTrajectory( shootOrigin );
			}
		}
		{
			trace_t tr;
			CTraceFilterWorldOnly traceFilter;
			UTIL_TraceLine( Weapon_ShootPosition(), m_vecBurstTargetPos, MASK_SOLID, &traceFilter, &tr );
			if ( tr.fraction == 1.0f )
			{
				m_nBurstMode = BURST_LOCKED_ON;
			}
		}

	case BURST_ACTIVE:
		return ComputeBurstTrajectory( shootOrigin );

	case BURST_TIGHT_GROUPING:
		return ComputeTightBurstTrajectory( shootOrigin );
	}

	Assert(0);
	return vec3_origin;
}

bool CNPC_MetroPolice::CanEnemySeeMe( )
{
	if ( GetEnemy()->IsPlayer() )
	{
		if ( static_cast<CBasePlayer*>(GetEnemy())->FInViewCone( this ) )
		{
			return true;
		}
	}
	return false;
}

#define STITCH_MIN_DISTANCE 1000.0f
#define STITCH_MIN_DISTANCE_SLOW 1250.0f

#define STITCH_AT_CONE	0.866f	// cos(30)
#define STITCH_AT_CONE_WHEN_VISIBLE_MAX	0.3f	// cos(?)
#define STITCH_AT_CONE_WHEN_VISIBLE_MIN	0.707f	// cos(45)
#define STITCH_AT_COS_MIN_SPIN_ANGLE	0.2f

float CNPC_MetroPolice::StitchAtWeight( float flDist, float flSpeed, float flDot, float flReactionTime, const Vector &vecTargetToGun )
{
	if ( m_flValidStitchTime > gpGlobals->curtime )
		return 0.0f;

	if( IsStrategySlotRangeOccupied( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) )
		return 0.0f;

	if ( flDist < STITCH_MIN_DISTANCE )
		return 0.0f;

	if ( ( flDist < STITCH_MIN_DISTANCE_SLOW ) && ( flSpeed < 150.0f ) )
		return 0.0f;

	Vector vecGunToPredictedTarget, vecShootAtVel;
	PredictShootTargetPosition( flReactionTime, 0.0f, 0.0f, &vecGunToPredictedTarget, &vecShootAtVel );
	vecGunToPredictedTarget -= Weapon_ShootPosition();
	vecGunToPredictedTarget.z = 0.0f;
	VectorNormalize( vecGunToPredictedTarget );

	Vector2D vecGunToTarget;
	Vector2DMultiply( vecTargetToGun.AsVector2D(), -1.0f, vecGunToTarget );
	Vector2DNormalize( vecGunToTarget );
	if ( DotProduct2D( vecGunToTarget, vecGunToPredictedTarget.AsVector2D() ) <= STITCH_AT_COS_MIN_SPIN_ANGLE )
		return 0.0f;

	float flConeAngle = STITCH_AT_CONE;
	if ( CanEnemySeeMe() )
	{
		flDist = clamp( flDist, 1500.0f, 2500.0f );
		flConeAngle = RemapVal( flDist, 1500.0f, 2500.0f, STITCH_AT_CONE_WHEN_VISIBLE_MIN, STITCH_AT_CONE_WHEN_VISIBLE_MAX );
	}

	flDot = clamp( flDot, -1.0f, flConeAngle );
	return RemapVal( flDot, -1.0f, flConeAngle, 0.5f, 1.0f );
}
#define STITCH_ALONG_MIN_CONE	0.866f	// cos(30)
#define STITCH_ALONG_MIN_CONE_WHEN_VISIBLE	0.707f	// cos(45)
#define STITCH_ALONG_MAX_CONE	-0.4f	//
#define STITCH_ALONG_MIN_SPEED	300.0f

float CNPC_MetroPolice::StitchAlongSideWeight( float flDist, float flSpeed, float flDot )
{
	if( IsStrategySlotRangeOccupied( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) &&
		IsStrategySlotRangeOccupied( SQUAD_SLOT_POLICE_COVERING_FIRE1, SQUAD_SLOT_POLICE_COVERING_FIRE2 ) )
		return 0.0f;

	if ( flDist < (AIM_ALONG_SIDE_LINE_OF_DEATH_DISTANCE + AIM_ALONG_SIDE_STEER_DISTANCE + 100.0f) )
		return 0.0f;

	if ( flSpeed < STITCH_ALONG_MIN_SPEED )
		return 0.0f;

	float flMinConeAngle = STITCH_ALONG_MIN_CONE;
	bool bCanEnemySeeMe = CanEnemySeeMe( );
	if ( bCanEnemySeeMe )
	{
		flMinConeAngle = STITCH_ALONG_MIN_CONE_WHEN_VISIBLE;
	}

	if (( flDot > flMinConeAngle ) || ( flDot < STITCH_ALONG_MAX_CONE ))
		return 0.0f;

	return bCanEnemySeeMe ? 1.0f : 2.0f;
}
float CNPC_MetroPolice::StitchTightWeight( float flDist, float flSpeed, const Vector &vecTargetToGun, const Vector &vecVelocity )
{
	if( IsStrategySlotRangeOccupied( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) &&
		IsStrategySlotRangeOccupied( SQUAD_SLOT_POLICE_COVERING_FIRE1, SQUAD_SLOT_POLICE_COVERING_FIRE2 ) )
		return 0.0f;

	if ( flDist > STITCH_MIN_DISTANCE )
	{
		if ( flDist > 2000.0f )
			return 0.0f;

		return 0.0001f;
	}

	Vector vecTargetToGunDir = vecTargetToGun;
	Vector vecVelocityDir = vecVelocity;
	VectorNormalize( vecTargetToGunDir );
	VectorNormalize( vecVelocityDir );

	if ( DotProduct( vecTargetToGunDir, vecVelocityDir ) > 0.95f )
		return 8.0f;

	if ( ( fabs(vecTargetToGun.z) < 50.0f ) && ( flDist < STITCH_MIN_DISTANCE ) )
		return 1.0f;

	flSpeed = clamp( flSpeed, 300.0f, 450.0f );
	float flWeight = RemapVal( flSpeed, 300.0f, 450.0f, 1.0f, 0.0f );
	return flWeight;
}

bool CNPC_MetroPolice::IsStrategySlotRangeOccupied( int first, int last )
{
	if ( !GetSquad() )
		return false;
	for ( int i = first; i <= last; ++i )
	{
		AISquadIter_t it;
		CAI_BaseNPC *member = GetSquad()->GetFirstMember( &it );
		while ( member && !member->HasStrategySlot( i ) )
			member = GetSquad()->GetNextMember( &it );
		if ( !member )
			return false;
	}
	return true;
}

int CNPC_MetroPolice::SelectStitchSchedule()
{
	if ( m_flNextBurst > gpGlobals->curtime )
		return SCHED_COMBAT_FACE;

	Vector toGun = Weapon_ShootPosition() - StitchAimTarget( false );
	Vector velocity = GetShootTarget()->GetSmoothedVelocity();
	Vector horizontal = toGun;
	horizontal.z = 0;
	float distance = VectorNormalize( horizontal );
	if ( ( m_spawnflags & SF_METROPOLICE_NO_FAR_STITCH ) && distance > 6000.0f )
		return SCHED_ESTABLISH_LINE_OF_FIRE;

	Vector travel = velocity;
	travel.z = 0;
	float speed = VectorNormalize( travel );
	float dot = DotProduct( horizontal, travel );
	float reaction = 2.0f * max( 0.1f, sk_metropolice_stitch_reaction.GetFloat() );
	float direct = StitchAtWeight( distance, speed, dot, reaction, toGun );
	float tight = direct + StitchTightWeight( distance, speed, toGun, velocity );
	float total = tight + StitchAlongSideWeight( distance, speed, dot );
	if ( total <= 0.0f )
		return SCHED_ESTABLISH_LINE_OF_FIRE;

	float roll = random->RandomFloat( 0, total );
	bool cover = roll >= tight;
	if ( cover && OccupyStrategySlotRange( SQUAD_SLOT_POLICE_COVERING_FIRE1, SQUAD_SLOT_POLICE_COVERING_FIRE2 ) )
		return SCHED_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT;

	if ( !OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) )
		return SCHED_COMBAT_FACE;
	if ( cover )
		return SCHED_METROPOLICE_AIM_STITCH_ALONG_SIDE_OF_AIRBOAT;
	if ( roll >= direct )
		return SCHED_METROPOLICE_AIM_STITCH_TIGHTLY;

	if ( GetSquad() )
	{
		AISquadIter_t it;
		for ( CAI_BaseNPC *member = GetSquad()->GetFirstMember( &it ); member; member = GetSquad()->GetNextMember( &it ) )
		{
			CNPC_MetroPolice *cop = dynamic_cast<CNPC_MetroPolice *>( member );
			if ( cop && cop != this )
				cop->m_flValidStitchTime = gpGlobals->curtime + random->RandomFloat( 1.0f, 1.2f );
		}
	}
	return SCHED_METROPOLICE_AIM_STITCH_AT_AIRBOAT;
}

bool CNPC_MetroPolice::TryToEnterPistolSlot( int slot )
{
	if ( m_LastShootSlot == slot && m_TimeYieldShootSlot.Expired() )
		return false;
	if ( !OccupyStrategySlot( slot ) )
		return false;
	if ( m_LastShootSlot != slot )
		m_TimeYieldShootSlot.Reset();
	m_LastShootSlot = slot;
	return true;
}

bool CNPC_MetroPolice::ShouldMoveAndShoot()
{
	return !IsEnemyInAnAirboat() && BaseClass::ShouldMoveAndShoot();
}

void CNPC_MetroPolice::OnScheduleChange()
{
	m_bYieldToShooter = false;
	m_nBurstMode = BURST_NOT_ACTIVE;
	BaseClass::OnScheduleChange();
}

void CNPC_MetroPolice::FireBullets( int shots, const Vector &src, const Vector &dir,
	const Vector &spread, float distance, int ammo, int tracer, int firingEntity,
	int attachment, int damage, CBaseEntity *attacker, bool accurate )
{
	if ( m_nBurstMode == BURST_NOT_ACTIVE || !HasBurstTarget() )
	{
		BaseClass::FireBullets( shots, src, dir, spread, distance, ammo, tracer,
			firingEntity, attachment, damage, attacker, accurate );
		return;
	}

	CBasePlayer *player = static_cast<CBasePlayer *>( GetEnemy() );
	int health = player->GetHealth();
	int armor = player->ArmorValue();
	bool capped = m_nBurstHits >= m_nMaxBurstHits;
	FireBulletsWithPlayerDamage( 0, shots, src, dir, spread, distance, ammo, tracer,
		firingEntity, attachment, damage, attacker, accurate, capped ? player : NULL );
	if ( player->GetHealth() < health || player->ArmorValue() < armor )
		++m_nBurstHits;
	m_nBurstShots = max( 0, m_nBurstShots - shots );
	if ( ai_debug_airboat_bursts.GetBool() )
		DevMsg( "Airboat burst %s: mode %d, %d shots left, %d/%d hits, driver %d HP\n",
			GetDebugName(), m_nBurstMode, m_nBurstShots, m_nBurstHits, m_nMaxBurstHits, player->GetHealth() );
	if ( m_nBurstShots <= 0 )
		m_flNextBurst = gpGlobals->curtime + random->RandomFloat( 0.7f, 0.9f );
}
