#pragma once
class CBaseEntity;
class CBasePlayer;
void RestoreLegacyBallSpawners();
bool IsAR2CombineBall( CBaseEntity *target );
bool IsCombineBallInField( CBaseEntity *target );
void PuntCombineBall( CBaseEntity *target, CBasePlayer *player, const Vector &forward );
CBaseEntity *CreateCombineBall( const Vector &origin, const Vector &velocity, float radius,
	float mass, float lifetime, CBaseEntity *owner );
