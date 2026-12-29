#pragma once

#include "AI_BaseNPC.h"
#include "ai_debug.h"
#include "beam_shared.h"
#include "soundent.h"

// Shared by the police and Combine schedules, as in CAI_RappelBehavior.
// The NPC owns the saved wait/descent state, beam handle and touchdown output.
namespace Rappel
{
	inline void WarnBelow( CAI_BaseNPC *npc )
	{
		trace_t tr;
		UTIL_TraceEntity( npc, npc->GetAbsOrigin(), npc->GetAbsOrigin() - Vector( 0, 0, 4096 ), MASK_SHOT, &tr );
		if ( tr.m_pEnt && tr.m_pEnt->MyNPCPointer() )
		{
			Vector forward;
			npc->GetVectors( &forward, NULL, NULL );
			CSoundEnt::InsertSound( SOUND_DANGER, tr.m_pEnt->EarPosition() - forward * 12, 32, 0.2f, npc );
		}
	}

	inline CBeam *CreateLine( CAI_BaseNPC *npc )
	{
		CBeam *line = CBeam::BeamCreate( "cable/cable.vmt", 1 );
		if ( line )
		{
			line->SetColor( 150, 150, 150 );
			line->SetWidth( 0.3f );
			line->SetEndWidth( 0.3f );
			line->PointEntInit( npc->GetAbsOrigin() + Vector( 0, 0, 80 ), npc );
			int attachment = npc->LookupAttachment( "zipline" );
			if ( attachment > 0 )
				line->SetEndAttachment( attachment );
		}
		return line;
	}

	inline void UpdateSpeed( CAI_BaseNPC *npc )
	{
		trace_t tr;
		const Vector &origin = npc->GetAbsOrigin();
		AI_TraceLine( origin, origin - Vector( 0, 0, 8192 ), MASK_SHOT, npc, COLLISION_GROUP_NONE, &tr );
		// Slow down over the last twenty feet.
		float speed = clamp( ( origin.z - tr.endpos.z ) * ( 600.0f / 240.0f ), 60.0f, 600.0f );
		npc->SetAbsVelocity( Vector( 0, 0, -speed ) );
	}

	inline bool HasLanded( CAI_BaseNPC *npc )
	{
		if ( !( npc->GetFlags() & FL_ONGROUND ) )
		{
			UpdateSpeed( npc );
			return false;
		}
		CBaseEntity *ground = npc->GetGroundEntity();
		if ( ground && ground->IsPlayer() )
		{
			Vector forward;
			ground->GetVectors( &forward, NULL, NULL );
			ground->SetAbsVelocity( forward * -500 );
			return false;
		}
		npc->SetAbsVelocity( vec3_origin );
		return true;
	}
}
