//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: An entity that creates NPCs in the game. There are two types of NPC
//			makers -- one which creates NPCs using a template NPC, and one which
//			creates an NPC via a classname.
//
//=============================================================================

#include "cbase.h"
#include "entityapi.h"
#include "entityoutput.h"
#include "ai_basenpc.h"
#include "monstermaker.h"
#include "TemplateEntities.h"
#include "ndebugoverlay.h"
#include "mapentities.h"
#include "entitymapdata.h"

class CNPCSpawnDestination : public CPointEntity
{
public:
	DECLARE_CLASS( CNPCSpawnDestination, CPointEntity );
	DECLARE_DATADESC();

	void Spawned( CAI_BaseNPC *npc )
	{
		if ( m_RenameNPC != NULL_STRING )
			npc->SetName( m_RenameNPC );
		m_TimeNextAvailable = gpGlobals->curtime + m_ReuseDelay;
		m_OnSpawnNPC.FireOutput( npc, this );
	}

	bool IsAvailable() const { return m_TimeNextAvailable <= gpGlobals->curtime; }

private:
	string_t m_RenameNPC;
	float m_ReuseDelay;
	float m_TimeNextAvailable;
	COutputEvent m_OnSpawnNPC;
};

LINK_ENTITY_TO_CLASS( info_npc_spawn_destination, CNPCSpawnDestination );

BEGIN_DATADESC( CNPCSpawnDestination )
	DEFINE_KEYFIELD( CNPCSpawnDestination, m_RenameNPC, FIELD_STRING, "RenameNPC" ),
	DEFINE_KEYFIELD( CNPCSpawnDestination, m_ReuseDelay, FIELD_FLOAT, "ReuseDelay" ),
	DEFINE_FIELD( CNPCSpawnDestination, m_TimeNextAvailable, FIELD_TIME ),
	DEFINE_OUTPUT( CNPCSpawnDestination, m_OnSpawnNPC, "OnSpawnNPC" ),
END_DATADESC()


BEGIN_DATADESC( CBaseNPCMaker )

	DEFINE_KEYFIELD( CBaseNPCMaker, m_nMaxNumNPCs,			FIELD_INTEGER,	"MaxNPCCount" ),
	DEFINE_KEYFIELD( CBaseNPCMaker, m_nMaxLiveChildren,		FIELD_INTEGER,	"MaxLiveChildren" ),
	DEFINE_KEYFIELD( CBaseNPCMaker, m_flSpawnFrequency,		FIELD_FLOAT,	"SpawnFrequency" ),
	DEFINE_KEYFIELD( CBaseNPCMaker, m_bDisabled,			FIELD_BOOLEAN,	"StartDisabled" ),

	DEFINE_FIELD(	CBaseNPCMaker,	m_nLiveChildren,		FIELD_INTEGER ),

	// Inputs
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_VOID,	"Spawn",	InputSpawnNPC ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_VOID,	"Enable",	InputEnable ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_VOID,	"Disable",	InputDisable ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_VOID,	"Toggle",	InputToggle ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_INTEGER, "SetMaxChildren", InputSetMaxChildren ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_INTEGER, "AddMaxChildren", InputAddMaxChildren ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_INTEGER, "SetMaxLiveChildren", InputSetMaxLiveChildren ),
	DEFINE_INPUTFUNC( CBaseNPCMaker, FIELD_FLOAT, "SetSpawnFrequency", InputSetSpawnFrequency ),

	// Outputs
	DEFINE_OUTPUT( CBaseNPCMaker, m_OnAllSpawned,		"OnAllSpawned" ),
	DEFINE_OUTPUT( CBaseNPCMaker, m_OnAllSpawnedDead,	"OnAllSpawnedDead" ),
	DEFINE_OUTPUT( CBaseNPCMaker, m_OnSpawnNPC,			"OnSpawnNPC" ),

	// Function Pointers
	DEFINE_THINKFUNC( CBaseNPCMaker, MakerThink ),

END_DATADESC()


//-----------------------------------------------------------------------------
// Purpose: Spawn
//-----------------------------------------------------------------------------
void CBaseNPCMaker::Spawn( void )
{
	SetSolid( SOLID_NONE );
	m_nLiveChildren		= 0;
	Precache();

	// If I can make an infinite number of NPC, force them to fade
	if ( m_spawnflags & SF_NPCMAKER_INF_CHILD )
	{
		m_spawnflags |= SF_NPCMAKER_FADE;
	}

	//Start on?
	if ( m_bDisabled == false )
	{
		SetThink ( &CBaseNPCMaker::MakerThink );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	else
	{
		//wait to be activated.
		SetThink ( &CBaseNPCMaker::SUB_DoNothing );
	}

	// Make sure absorigin is set
	Relink();
}

//-----------------------------------------------------------------------------
// Purpose: Returns whether or not it is OK to make an NPC at this instant.
//-----------------------------------------------------------------------------
bool CBaseNPCMaker::CanMakeNPC( bool atDestination )
{
	if ( m_nMaxLiveChildren > 0 && m_nLiveChildren >= m_nMaxLiveChildren )
	{// not allowed to make a new one yet. Too many live ones out right now.
		return false;
	}

	// A destination has its own occupancy check, independent of the maker.
	if ( atDestination )
		return true;

	// Check the spawn plane in the current coordinate system. A saved
	// absolute ground height is invalid after a landmark translation.
	const Vector extent( 34, 34, 0 );
	const Vector mins = GetAbsOrigin() - extent;
	const Vector maxs = GetAbsOrigin() + extent;

	CBaseEntity *pList[128];
	
	int count = UTIL_EntitiesInBox( pList, 128, mins, maxs, FL_CLIENT|FL_NPC );
	if ( count )
	{
		//Iterate through the list and check the results
		for ( int i = 0; i < count; i++ )
		{
			//Don't build on top of another entity
			if ( pList[i] == NULL )
				continue;

			if ( pList[i]->GetSolidFlags() & FSOLID_NOT_SOLID )
				continue;

			// The broad phase can also pick up nearby NPCs or large bounds.
			// Like Orange Box, check the actual standing space on the floor.
			const Vector &hullMins = NAI_Hull::Mins( HULL_HUMAN );
			const Vector &hullMaxs = NAI_Hull::Maxs( HULL_HUMAN );
			trace_t tr;
			UTIL_TraceHull( GetAbsOrigin() + Vector( 0, 0, 2 ),
				GetAbsOrigin() - Vector( 0, 0, 8192 ), hullMins, hullMaxs,
				MASK_NPCSOLID, NULL, COLLISION_GROUP_NONE, &tr );
			const Vector floor = tr.endpos + Vector( 0, 0, 1 );
			UTIL_TraceHull( floor, floor + Vector( 0, 0, 1 ), hullMins, hullMaxs,
				MASK_NPCSOLID, NULL, COLLISION_GROUP_NONE, &tr );
			return tr.fraction == 1.0f;
		}
	}

	return true;
}


//-----------------------------------------------------------------------------
// Purpose: If this had a finite number of children, return true if they've all
//			been created.
//-----------------------------------------------------------------------------
bool CBaseNPCMaker::IsDepleted()
{
	if ( (m_spawnflags & SF_NPCMAKER_INF_CHILD) || m_nMaxNumNPCs > 0 )
		return false;

	return true;
}


//-----------------------------------------------------------------------------
// Purpose: Toggle the spawner's state
//-----------------------------------------------------------------------------
void CBaseNPCMaker::Toggle( void )
{
	if ( m_bDisabled )
	{
		Enable();
	}
	else
	{
		Disable();
	}
}


//-----------------------------------------------------------------------------
// Purpose: Start the spawner
//-----------------------------------------------------------------------------
void CBaseNPCMaker::Enable( void )
{
	// can't be enabled once depleted
	if ( IsDepleted() )
		return;

	m_bDisabled = false;
	SetThink ( &CBaseNPCMaker::MakerThink );
	SetNextThink( gpGlobals->curtime );
}


//-----------------------------------------------------------------------------
// Purpose: Stop the spawner
//-----------------------------------------------------------------------------
void CBaseNPCMaker::Disable( void )
{
	m_bDisabled = true;
	SetThink ( NULL );
}


//-----------------------------------------------------------------------------
// Purpose: Input handler that spawns an NPC.
//-----------------------------------------------------------------------------
void CBaseNPCMaker::InputSpawnNPC( inputdata_t &inputdata )
{
	if( !IsDepleted() )
	{
		MakeNPC();
	}
}


//-----------------------------------------------------------------------------
// Purpose: Input hander that starts the spawner
//-----------------------------------------------------------------------------
void CBaseNPCMaker::InputEnable( inputdata_t &inputdata )
{
	Enable();
}


//-----------------------------------------------------------------------------
// Purpose: Input hander that stops the spawner
//-----------------------------------------------------------------------------
void CBaseNPCMaker::InputDisable( inputdata_t &inputdata )
{
	Disable();
}


//-----------------------------------------------------------------------------
// Purpose: Input hander that toggles the spawner
//-----------------------------------------------------------------------------
void CBaseNPCMaker::InputToggle( inputdata_t &inputdata )
{
	Toggle();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &inputdata - 
//-----------------------------------------------------------------------------
void CBaseNPCMaker::InputSetMaxChildren( inputdata_t &inputdata )
{
	m_nMaxNumNPCs = inputdata.value.Int();

	// Turn us back on, if we were dormant
	SetThink ( &CBaseNPCMaker::MakerThink );
	SetNextThink( gpGlobals->curtime );
}

void CBaseNPCMaker::InputAddMaxChildren( inputdata_t &inputdata )
{
	m_nMaxNumNPCs += inputdata.value.Int();
}

void CBaseNPCMaker::InputSetMaxLiveChildren( inputdata_t &inputdata )
{
	m_nMaxLiveChildren = inputdata.value.Int();
}

void CBaseNPCMaker::InputSetSpawnFrequency( inputdata_t &inputdata )
{
	m_flSpawnFrequency = inputdata.value.Float();
}

LINK_ENTITY_TO_CLASS( npc_maker, CNPCMaker );

BEGIN_DATADESC( CNPCMaker )

	DEFINE_KEYFIELD( CNPCMaker, m_iszNPCClassname,		FIELD_STRING,	"NPCType" ),
	DEFINE_KEYFIELD( CNPCMaker, m_ChildTargetName,		FIELD_STRING,	"NPCTargetname" ),
	DEFINE_KEYFIELD( CNPCMaker, m_SquadName,			FIELD_STRING,	"NPCSquadName" ),
	DEFINE_KEYFIELD( CNPCMaker, m_spawnEquipment,		FIELD_STRING,	"additionalequipment" ),
	DEFINE_KEYFIELD( CNPCMaker, m_strHintGroup,			FIELD_STRING,	"NPCHintGroup" ),
	DEFINE_KEYFIELD( CNPCMaker, m_RelationshipString,	FIELD_STRING,	"Relationship" ),

END_DATADESC()


//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CNPCMaker::CNPCMaker( void )
{
	m_spawnEquipment = NULL_STRING;
}


//-----------------------------------------------------------------------------
// Purpose: Precache the target NPC
//-----------------------------------------------------------------------------
void CNPCMaker::Precache( void )
{
	BaseClass::Precache();
	UTIL_PrecacheOther( STRING( m_iszNPCClassname ) );
}


//-----------------------------------------------------------------------------
// Purpose: Creates the NPC.
//-----------------------------------------------------------------------------
void CNPCMaker::MakeNPC( void )
{
	if (!CanMakeNPC())
	{
		return;
	}

	CAI_BaseNPC	*pent = (CAI_BaseNPC*)CreateEntityByName( STRING(m_iszNPCClassname) );

	if ( !pent )
	{
		Warning("NULL Ent in NPCMaker!\n" );
		return;
	}
	
	// ------------------------------------------------
	//  Intialize spawned NPC's relationships
	// ------------------------------------------------
	pent->SetRelationshipString( m_RelationshipString );

	m_OnSpawnNPC.FireOutput( this, this );

	pent->SetLocalOrigin( GetAbsOrigin() );
	pent->SetLocalAngles( GetAbsAngles() );

	pent->AddSpawnFlags( SF_NPC_FALL_TO_GROUND );

	if ( m_spawnflags & SF_NPCMAKER_FADE )
	{
		pent->AddSpawnFlags( SF_NPC_FADE_CORPSE );
	}

	pent->m_spawnEquipment	= m_spawnEquipment;
	pent->SetSquadName( m_SquadName );
	pent->SetHintGroup( m_strHintGroup );

	ChildPreSpawn( pent );

	DispatchSpawn( pent );
	pent->SetOwnerEntity( this );

	if ( m_ChildTargetName != NULL_STRING )
	{
		// if I have a netname (overloaded), give the child NPC that name as a targetname
		pent->SetName( m_ChildTargetName );
	}

	ChildPostSpawn( pent );

	m_nLiveChildren++;// count this NPC

	if (!(m_spawnflags & SF_NPCMAKER_INF_CHILD))
	{
		m_nMaxNumNPCs--;

		if ( IsDepleted() )
		{
			m_OnAllSpawned.FireOutput( this, this );

			// Disable this forever.  Don't kill it because it still gets death notices
			SetThink( NULL );
			SetUse( NULL );
		}
	}
}


//-----------------------------------------------------------------------------
// Purpose: Creates a new NPC every so often.
//-----------------------------------------------------------------------------
// Older saves can contain a negative count after a duplicate death notice.
void CBaseNPCMaker::OnRestore( void )
{
	BaseClass::OnRestore();
	if ( m_nLiveChildren < 0 )
		m_nLiveChildren = 0;
}

void CBaseNPCMaker::MakerThink ( void )
{
	SetNextThink( gpGlobals->curtime + m_flSpawnFrequency );

	MakeNPC();
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pVictim - 
//-----------------------------------------------------------------------------
void CBaseNPCMaker::DeathNotice( CBaseEntity *pVictim )
{
	// ok, we've gotten the deathnotice from our child, now clear out its owner if we don't want it to fade.
	m_nLiveChildren--;

	// If we're here, we're getting erroneous death messages from children we haven't created
	assert( m_nLiveChildren >= 0 );

	if ( m_nLiveChildren <= 0 )
	{
		// See if we've exhausted our supply of NPCs
		if ( ( (m_spawnflags & SF_NPCMAKER_INF_CHILD) == false ) && IsDepleted() )
		{
			// Signal that all our children have been spawned and are now dead
			m_OnAllSpawnedDead.FireOutput( this, this );
		}
	}
}


//-----------------------------------------------------------------------------
// Purpose: Creates new NPCs from a template NPC. The template NPC must be marked
//			as a template (spawnflag) and does not spawn.
//-----------------------------------------------------------------------------

LINK_ENTITY_TO_CLASS( npc_template_maker, CTemplateNPCMaker );

BEGIN_DATADESC( CTemplateNPCMaker )
	DEFINE_KEYFIELD( CTemplateNPCMaker, m_iszDestinationGroup, FIELD_STRING, "DestinationGroup" ),
	DEFINE_KEYFIELD( CTemplateNPCMaker, m_CriterionVisibility, FIELD_INTEGER, "CriterionVisibility" ),
	DEFINE_KEYFIELD( CTemplateNPCMaker, m_CriterionDistance, FIELD_INTEGER, "CriterionDistance" ),
	DEFINE_KEYFIELD( CTemplateNPCMaker, m_iMinSpawnDistance, FIELD_INTEGER, "MinSpawnDistance" ),
	DEFINE_FIELD( CTemplateNPCMaker, m_bDestinationsLoaded, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CTemplateNPCMaker, FIELD_STRING, "ChangeDestinationGroup", InputChangeDestinationGroup ),
	DEFINE_INPUTFUNC( CTemplateNPCMaker, FIELD_INTEGER, "SetMinimumSpawnDistance", InputSetMinimumSpawnDistance ),

	DEFINE_KEYFIELD( CTemplateNPCMaker, m_iszTemplateName, FIELD_STRING, "TemplateName" ),
	DEFINE_KEYFIELD( CTemplateNPCMaker, m_flRadius, FIELD_FLOAT, "radius" ),
	DEFINE_FIELD( CTemplateNPCMaker, m_iszTemplateData, FIELD_STRING ),

	DEFINE_INPUTFUNC( CTemplateNPCMaker, FIELD_VOID, "SpawnNPCInRadius", InputSpawnInRadius ),
	DEFINE_INPUTFUNC( CTemplateNPCMaker, FIELD_VOID, "SpawnNPCInLine", InputSpawnInLine ),

END_DATADESC()


//-----------------------------------------------------------------------------
// Purpose: Called after spawning on map load or on a load from save game.
//-----------------------------------------------------------------------------
void CTemplateNPCMaker::Activate( void )
{
	// Let the base class activate
	BaseClass::Activate();

	if ( m_iszTemplateData != NULL_STRING && !m_bDestinationsLoaded && GetEntityName() != NULL_STRING )
		RestoreDestinations();
	m_bDestinationsLoaded = true;

	if (!m_iszTemplateData)
	{
		//
		// This must be the first time we're activated, not a load from save game.
		// Look up the template in the template database.
		//
		if (!m_iszTemplateName)
		{
			Warning( "npc_template_maker %s has no template NPC!\n", GetEntityName() );
			UTIL_Remove( this );
			return;
		}
		else
		{
			m_iszTemplateData = Templates_FindByTargetName(STRING(m_iszTemplateName));
			if ( m_iszTemplateData == NULL_STRING )
			{
				Warning( "npc_template_maker %s: template NPC %s not found!\n", GetEntityName(), STRING(m_iszTemplateName) );
				UTIL_Remove( this );
				return;
			}
		}
	}
}


// Legacy saves have the makers but neither the destination keys nor the
// point entities. Read only the missing bindings, preserving live child counts,
// timers and map outputs that have already fired.
void CTemplateNPCMaker::RestoreDestinations()
{
	const char *data = engine->GetMapEntitiesString();
	char token[MAPKEY_MAXLENGTH];
	CUtlVector<const char *> points;
	while ( data && (data = engine->COM_ParseFile( const_cast<char *>(data), token )) && token[0] == '{' )
	{
		CEntityMapData block( const_cast<char *>(data) );
		char classname[MAPKEY_MAXLENGTH] = "", name[MAPKEY_MAXLENGTH] = "";
		block.ExtractValue( "classname", classname );
		if ( !Q_stricmp( classname, "info_npc_spawn_destination" ) )
			points.AddToTail( data );
		else if ( ClassMatches( classname ) && block.ExtractValue( "targetname", name ) &&
			!Q_stricmp( name, STRING(GetEntityName()) ) )
		{
			char key[MAPKEY_MAXLENGTH], value[MAPKEY_MAXLENGTH];
			for ( bool ok = block.GetFirstKey( key, value ); ok; ok = block.GetNextKey( key, value ) )
			{
				if ( !Q_stricmp( key, "DestinationGroup" ) || !Q_stricmp( key, "CriterionVisibility" ) ||
					!Q_stricmp( key, "CriterionDistance" ) || !Q_stricmp( key, "MinSpawnDistance" ) )
					KeyValue( key, value );
			}
		}
		data = MapEntity_SkipToNextEntity( data );
	}

	if ( !m_iszDestinationGroup || gEntList.FindEntityByName( NULL, m_iszDestinationGroup, NULL ) )
		return;

	for ( int i = 0; i < points.Count(); ++i )
	{
		CEntityMapData block( const_cast<char *>(points[i]) );
		char name[MAPKEY_MAXLENGTH] = "";
		if ( block.ExtractValue( "targetname", name ) && !Q_stricmp( name, STRING(m_iszDestinationGroup) ) )
		{
			CBaseEntity *point = NULL;
			MapEntity_ParseEntity( point, points[i], NULL );
			// ServerActivate is already walking the entity list.
			if ( point )
				DispatchSpawn( point );
		}
	}
}

CNPCSpawnDestination *CTemplateNPCMaker::FindSpawnDestination()
{
	enum { VISIBLE_YES, VISIBLE_NO, VISIBLE_ANY };
	enum { DIST_NEAREST, DIST_FARTHEST, DIST_ANY };
	CBasePlayer *player = UTIL_PlayerByIndex( 1 );
	if ( !player )
		return NULL;

	CNPCSpawnDestination *chosen = NULL;
	float bestDistance = 0;
	int count = 0;
	CBaseEntity *ent = NULL;
	while ( (ent = gEntList.FindEntityByName( ent, m_iszDestinationGroup, NULL )) != NULL )
	{
		CNPCSpawnDestination *point = dynamic_cast<CNPCSpawnDestination *>( ent );
		if ( !point || !point->IsAvailable() )
			continue;

		const Vector &pos = point->GetAbsOrigin();
		float distance = (pos - player->GetAbsOrigin()).Length();
		if ( distance < m_iMinSpawnDistance )
			continue;

		if ( m_CriterionVisibility != VISIBLE_ANY )
		{
			Vector top = pos + Vector( 0, 0, NAI_Hull::Maxs( HULL_HUMAN ).z );
			bool visible = player->FVisible( pos ) || player->FVisible( top );
			if ( (m_CriterionVisibility == VISIBLE_YES && !visible) ||
				(m_CriterionVisibility == VISIBLE_NO && visible && !(player->GetFlags() & FL_NOTARGET)) )
				continue;
		}

		trace_t tr;
		UTIL_TraceHull( pos, pos + Vector( 0, 0, 1 ), NAI_Hull::Mins( HULL_HUMAN ),
			NAI_Hull::Maxs( HULL_HUMAN ), MASK_NPCSOLID, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 1.0f )
			continue;

		// Reservoir sampling gives every usable point the same probability.
		++count;
		if ( !chosen || (m_CriterionDistance == DIST_NEAREST && distance < bestDistance) ||
			(m_CriterionDistance == DIST_FARTHEST && distance > bestDistance) ||
			(m_CriterionDistance == DIST_ANY && random->RandomInt( 1, count ) == 1) )
		{
			chosen = point;
			bestDistance = distance;
		}
	}
	return chosen;
}

void CTemplateNPCMaker::MakeNPC( void )
{
	if ( !CanMakeNPC( m_iszDestinationGroup != NULL_STRING ) )
		return;

	CNPCSpawnDestination *destination = NULL;
	if ( m_iszDestinationGroup != NULL_STRING )
	{
		destination = FindSpawnDestination();
		if ( !destination )
			return;
	}

	CAI_BaseNPC	*pent = NULL;
	CBaseEntity *pEntity = NULL;
	MapEntity_ParseEntity( pEntity, STRING(m_iszTemplateData), NULL );
	if ( pEntity != NULL )
	{
		pent = (CAI_BaseNPC *)pEntity;
	}

	if ( !pent )
	{
		Warning("NULL Ent in NPCMaker!\n" );
		return;
	}
	
	if ( destination )
	{
		pent->SetAbsOrigin( destination->GetAbsOrigin() );
		pent->SetAbsAngles( QAngle( 0, destination->GetAbsAngles().y, 0 ) );
		destination->Spawned( pent );
	}
	else
	{
		pent->SetLocalOrigin( GetAbsOrigin() );
		pent->SetLocalAngles( GetAbsAngles() );
	}
	m_OnSpawnNPC.FireOutput( pent, this );

	// Template children are live NPCs. NO_DROP leaves the template's
	// own fall setting untouched instead of forcing an airborne start.
	pent->RemoveSpawnFlags( SF_NPC_TEMPLATE );
	if ( !( m_spawnflags & SF_NPCMAKER_NO_DROP ) )
		pent->RemoveSpawnFlags( SF_NPC_FALL_TO_GROUND );

	if ( m_spawnflags & SF_NPCMAKER_FADE )
	{
		pent->AddSpawnFlags( SF_NPC_FADE_CORPSE );
	}

	ChildPreSpawn( pent );

	DispatchSpawn( pent );
	pent->SetOwnerEntity( this );
	pent->Activate();

	ChildPostSpawn( pent );

	m_nLiveChildren++;// count this NPC

	if (!(m_spawnflags & SF_NPCMAKER_INF_CHILD))
	{
		m_nMaxNumNPCs--;

		if ( IsDepleted() )
		{
			m_OnAllSpawned.FireOutput( this, this );

			// Disable this forever.  Don't kill it because it still gets death notices
			SetThink( NULL );
			SetUse( NULL );
		}
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void CTemplateNPCMaker::MakeNPCInLine( void )
{
	if (!CanMakeNPC())
	{
		return;
	}

	CAI_BaseNPC	*pent = NULL;
	CBaseEntity *pEntity = NULL;
	MapEntity_ParseEntity( pEntity, STRING(m_iszTemplateData), NULL );
	if ( pEntity != NULL )
	{
		pent = (CAI_BaseNPC *)pEntity;
	}

	if ( !pent )
	{
		Warning("NULL Ent in NPCMaker!\n" );
		return;
	}
	
	m_OnSpawnNPC.FireOutput( this, this );

	PlaceNPCInLine( pent );

	pent->RemoveSpawnFlags( SF_NPC_TEMPLATE );
	pent->AddSpawnFlags( SF_NPC_FALL_TO_GROUND );

	ChildPreSpawn( pent );

	DispatchSpawn( pent );
	pent->SetOwnerEntity( this );
	pent->Activate();

	ChildPostSpawn( pent );

	m_nLiveChildren++;// count this NPC

	if (!(m_spawnflags & SF_NPCMAKER_INF_CHILD))
	{
		m_nMaxNumNPCs--;

		if ( IsDepleted() )
		{
			m_OnAllSpawned.FireOutput( this, this );

			// Disable this forever.  Don't kill it because it still gets death notices
			SetThink( NULL );
			SetUse( NULL );
		}
	}
}

//-----------------------------------------------------------------------------
bool CTemplateNPCMaker::PlaceNPCInLine( CAI_BaseNPC *pNPC )
{
	Vector vecPlace;
	Vector vecLine;

	GetVectors( &vecLine, NULL, NULL );

	// invert this, line up NPC's BEHIND the maker.
	vecLine *= -1;

	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() - Vector( 0, 0, 8192 ), MASK_SHOT, pNPC, COLLISION_GROUP_NONE, &tr );
	vecPlace = tr.endpos;
	float flStepSize = pNPC->GetHullWidth();

	// Try 10 times to place this npc.
	for( int i = 0 ; i < 10 ; i++ )
	{
		UTIL_TraceHull( vecPlace,
						vecPlace + Vector( 0, 0, 10 ),
						pNPC->GetHullMins(),
						pNPC->GetHullMaxs(),
						MASK_SHOT,
						pNPC,
						COLLISION_GROUP_NONE,
						&tr );

		if( tr.fraction == 1.0 )
		{
			pNPC->SetAbsOrigin( tr.endpos );
			return true;
		}

		vecPlace += vecLine * flStepSize;
	}

	Msg("**Failed to place NPC in line! TELL WEDGE!\n");
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Place NPC somewhere on the perimeter of my radius.
//-----------------------------------------------------------------------------
void CTemplateNPCMaker::MakeNPCInRadius( void )
{
	if (!CanMakeNPC())
	{
		return;
	}

	CAI_BaseNPC	*pent = NULL;
	CBaseEntity *pEntity = NULL;
	MapEntity_ParseEntity( pEntity, STRING(m_iszTemplateData), NULL );
	if ( pEntity != NULL )
	{
		pent = (CAI_BaseNPC *)pEntity;
	}

	if ( !pent )
	{
		Warning("NULL Ent in NPCMaker!\n" );
		return;
	}
	
	m_OnSpawnNPC.FireOutput( this, this );

	PlaceNPCInRadius( pent );

	pent->RemoveSpawnFlags( SF_NPC_TEMPLATE );
	pent->AddSpawnFlags( SF_NPC_FALL_TO_GROUND );

	ChildPreSpawn( pent );

	DispatchSpawn( pent );
	pent->SetOwnerEntity( this );
	pent->Activate();

	ChildPostSpawn( pent );

	m_nLiveChildren++;// count this NPC

	if (!(m_spawnflags & SF_NPCMAKER_INF_CHILD))
	{
		m_nMaxNumNPCs--;

		if ( IsDepleted() )
		{
			m_OnAllSpawned.FireOutput( this, this );

			// Disable this forever.  Don't kill it because it still gets death notices
			SetThink( NULL );
			SetUse( NULL );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Find a place to spawn an npc within my radius.
//			Right now this function tries to place them on the perimeter of radius.
// Output : false if we couldn't find a spot!
//-----------------------------------------------------------------------------
bool CTemplateNPCMaker::PlaceNPCInRadius( CAI_BaseNPC *pNPC )
{
	QAngle fan;

	fan.x = 0;
	fan.z = 0;

	for( fan.y = 0 ; fan.y < 360 ; fan.y += 18.0 )
	{
		Vector vecTest = GetAbsOrigin();
		Vector vecDir;

		AngleVectors( fan, &vecDir );

		vecTest = vecTest + vecDir * m_flRadius;

		trace_t tr;

		UTIL_TraceLine( vecTest, vecTest - Vector( 0, 0, 8192 ), MASK_SHOT, pNPC, COLLISION_GROUP_NONE, &tr );
		if( tr.fraction == 1.0 )
		{
			continue;
		}

		UTIL_TraceHull( tr.endpos,
						tr.endpos + Vector( 0, 0, 10 ),
						pNPC->GetHullMins(),
						pNPC->GetHullMaxs(),
						MASK_SHOT,
						pNPC,
						COLLISION_GROUP_NONE,
						&tr );

		if( tr.fraction == 1.0 )
		{
			pNPC->SetAbsOrigin( tr.endpos );
			return true;
		}
	}

	Msg("**Failed to place NPC in radius! TELL WEDGE!\n");
	return false;
}

