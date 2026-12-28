//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: Alyx, the female sidekick and love interest that's taking the world by storm!
//
//			Try the new Alyx Brite toothpaste!
//			Alyx lederhosen!
//
//			FIXME: need a better comment block
//
//=============================================================================

#include	"cbase.h"
#include	"NPCevent.h"
#include	"AI_BaseNPC.h"
#include	"ai_hull.h"
#include	"ai_basehumanoid.h"
#include	"npc_alyx.h"


LINK_ENTITY_TO_CLASS( npc_alyx, CNPC_Alyx );

BEGIN_DATADESC( CNPC_Alyx )

//	DEFINE_FIELD( CNPC_Citizen, m_FollowBehavior, FIELD_EMBEDDED ),

END_DATADESC()

//=========================================================
// Classify - indicates this NPC's place in the 
// relationship table.
//=========================================================
Class_T	CNPC_Alyx :: Classify ( void )
{
	return	CLASS_PLAYER_ALLY_VITAL;
}


//=========================================================
// HandleAnimEvent - catches the NPC-specific messages
// that occur when tagged animation frames are played.
//=========================================================
void CNPC_Alyx :: HandleAnimEvent( animevent_t *pEvent )
{
	switch( pEvent->event )
	{
	case 1:
	default:
		BaseClass::HandleAnimEvent( pEvent );
		break;
	}
}

//=========================================================
// GetSoundInterests - generic NPC can't hear.
//=========================================================
int CNPC_Alyx :: GetSoundInterests ( void )
{
	return	NULL;
}

//=========================================================
// 
//=========================================================
bool CNPC_Alyx :: CreateBehaviors()
{
	AddBehavior( &m_FollowBehavior );
	AddBehavior( &m_LeadBehavior );
	
	return BaseClass::CreateBehaviors();
}


//=========================================================
// Spawn
//=========================================================
static const int ALYX_HEALTH = 80;

void CNPC_Alyx::OnRestore()
{
	BaseClass::OnRestore();
	CapabilitiesAdd( bits_CAP_FRIENDLY_DMG_IMMUNE );

	// Carry the remaining health fraction across saves made with the old spawn value.
	if ( IsAlive() && GetMaxHealth() == 30 )
	{
		SetHealth( ( GetHealth() * ALYX_HEALTH + 15 ) / 30 );
		SetMaxHealth( ALYX_HEALTH );
	}
}

void CNPC_Alyx::SetupAlyxWithoutParent()
{
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_DOORS_GROUP | bits_CAP_DUCK | bits_CAP_SQUAD );
	CapabilitiesAdd( bits_CAP_ANIMATEDFACE | bits_CAP_TURN_HEAD | bits_CAP_USE_WEAPONS );
	CapabilitiesAdd( bits_CAP_AIM_GUN | bits_CAP_MOVE_SHOOT );
	CapabilitiesAdd( bits_CAP_FRIENDLY_DMG_IMMUNE );
}

void CNPC_Alyx::PrescheduleThink()
{
	BaseClass::PrescheduleThink();

	// SetParentAttachment suspends movement while the pod animates.
	// ClearParent also reaches this path in saves made after her release.
	if ( IsAlive() && GetMoveType() == MOVETYPE_NONE && !GetMoveParent() )
	{
		SetupAlyxWithoutParent();
		SetupVPhysicsHull();
	}
}

void CNPC_Alyx :: Spawn()
{
	Precache();

	BaseClass::Spawn();

	SetModel( "models/alyx.mdl" );

	SetHullType(HULL_HUMAN);
	SetHullSizeNormal();

	SetBloodColor( BLOOD_COLOR_RED );
	m_iHealth			= ALYX_HEALTH;
	m_flFieldOfView		= 0.5;// indicates the width of this NPC's forward view cone ( as a dotproduct result )
	m_NPCState			= NPC_STATE_NONE;
	
	if ( GetMoveParent() )
	{
		SetMoveType( MOVETYPE_NONE );
		CapabilitiesClear();
		CapabilitiesAdd( bits_CAP_ANIMATEDFACE | bits_CAP_TURN_HEAD | bits_CAP_FRIENDLY_DMG_IMMUNE );
	}
	else
	{
		SetupAlyxWithoutParent();
	}
	NPCInit();

	Relink();
}

//=========================================================
// Precache - precaches all resources this NPC needs
//=========================================================
void CNPC_Alyx :: Precache()
{
	// The behavior host also rebuilds Alyx's follow group after loading.
	BaseClass::Precache();
	engine->PrecacheModel( "models/alyx.mdl" );
}	


//=========================================================
//=========================================================
int CNPC_Alyx :: SelectSchedule ( void )
{
	if ( !BehaviorSelectSchedule() )
	{
	}

	return BaseClass::SelectSchedule();
}
//=========================================================
// AI Schedules Specific to this NPC
//=========================================================

AI_BEGIN_CUSTOM_NPC( npc_alyx, CNPC_Alyx )
	DECLARE_USES_SCHEDULE_PROVIDER( CAI_FollowBehavior )
	DECLARE_USES_SCHEDULE_PROVIDER( CAI_LeadBehavior )
AI_END_CUSTOM_NPC()

