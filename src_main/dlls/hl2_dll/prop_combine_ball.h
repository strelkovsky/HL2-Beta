#pragma once
class CBaseEntity;
CBaseEntity *CreateCombineBall( const Vector &origin, const Vector &velocity, float radius,
	float mass, float lifetime, CBaseEntity *owner );
