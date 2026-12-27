#pragma once
#include "SpriteTrail.h"

#define EP3_DART_MODEL "models/weapons/hunter_flechette.mdl"
#define EP3_DART_TRAIL "sprites/bluelaser1.vmt"

// The 2003 client has no general PCF attachment operator. Follow the
// projectile with a short additive ribbon using the EP3 laser sprite.
inline void AttachDartTrail( CBaseEntity *dart, bool cold )
{
    CSpriteTrail *trail = CSpriteTrail::SpriteTrailCreate( EP3_DART_TRAIL, dart->GetAbsOrigin(), true );
    if ( !trail ) return;
    trail->SetAttachment( dart, 0 );
    trail->SetTransparency( kRenderTransAdd, cold ? 90 : 185, 225, 255, 195, kRenderFxNone );
    trail->SetScale( cold ? 1.8f : 2.4f );
    trail->SetLifeTime( cold ? 0.045f : 0.13f );
}
