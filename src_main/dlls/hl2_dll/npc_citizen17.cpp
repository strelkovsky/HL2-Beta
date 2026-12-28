//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: The downtrodden citizens of City 17.
//
//=============================================================================

#include "cbase.h"
#include "filesystem.h"
#include "gameinterface.h"
#include "vstdlib/icommandline.h"
#include "AI_Default.h"
#include "AI_Task.h"
#include "AI_Schedule.h"
#include "AI_Node.h"
#include "AI_Hull.h"
#include "AI_Hint.h"
#include "AI_Interactions.h"
#include "AI_Senses.h"
#include "AI_Motor.h"
#include "ai_squad.h"
#include "ai_pathfinder.h"
#include "ai_waypoint.h"
#include "npc_citizen17.h"
#include "soundent.h"
#include "game.h"
#include "NPCEvent.h"
#include "EntityList.h"
#include "activitylist.h"
#include "globalstate.h"
#include "bitstring.h"
#include "ndebugoverlay.h"
#include "vstdlib/random.h"
#include "engine/IEngineSound.h"
#include "BasePropDoor.h"
#include "player.h"
#include "ammodef.h"

static ConVar npc_citizen_auto_player_squad( "npc_citizen_auto_player_squad", "1" );
static ConVar ai_readiness_decay( "ai_readiness_decay", "120" );
static ConVar ai_debug_readiness( "ai_debug_readiness", "0" );
static ConVar sk_citizen_giveammo_player_delay( "sk_citizen_giveammo_player_delay", "10" );

#define		CIT_INSPECTED_DELAY_TIME 120  //How often I'm allowed to be inspected

static AI_StandoffParams_t AI_DEFAULT_CITIZEN_STANDOFF_PARAMS = { AIHCR_MOVE_ON_COVER, true, 1.5, 2.5, 1, 3, 25 };



ConVar	ai_debug_medic					( "ai_debug_medic",					"0");

ConVar	sk_citizen_heal_any_delay		( "sk_citizen_heal_any_delay",		"8");
ConVar	sk_citizen_heal_player			( "sk_citizen_heal_player",			"25");
ConVar	sk_citizen_heal_player_delay	( "sk_citizen_heal_player_delay",	"25");
ConVar	sk_citizen_heal_player_min_pct	( "sk_citizen_heal_player_min_pct",	"0.60");
ConVar	sk_citizen_heal_ally			( "sk_citizen_heal_ally",			"30");
ConVar	sk_citizen_heal_ally_delay		( "sk_citizen_heal_ally_delay",		"20");
ConVar	sk_citizen_heal_ally_min_pct	( "sk_citizen_heal_ally_min_pct",	"0.90");
ConVar sk_citizen_heal_player_min_forced( "sk_citizen_heal_player_min_forced", "10" );
const float HEAL_RANGE = 30*12;
const float HEAL_TARGET_RANGE = 120;

//=========================================================
// Citizen activities
//=========================================================
int ACT_CIT_HANDSUP;
int ACT_CIT_HANDSDOWN;
int ACT_CIT_HANDSUPIDLE;
int	ACT_CIT_BLINDED;
int ACT_CIT_SHOWARMBAND;
int ACT_CIT_COWERFLINCH;
int ACT_CIT_COWERIDLE;
int ACT_CIT_COWERSTAND;
int ACT_CIT_COWER;
int ACT_CIT_IDLEWALL;
int ACT_CIT_LEANONWALL;
int ACT_CIT_LEANOFFWALL;
int ACT_CIT_MANHACKFLINCH;
int ACT_CIT_HEAL;

//=========================================================
// Static Data
//=========================================================
ConVar	sk_citizen_health( "sk_citizen_health","0");


LINK_ENTITY_TO_CLASS( npc_citizen, CNPC_Citizen );

// Queue a single nearby speaker for each Orange Box citizen response.
class CCitizenResponseSystem : public CPointEntity
{
	DECLARE_CLASS( CCitizenResponseSystem, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { SHOT, KILLED, VITAL, COUNT };
	void Spawn()
	{
		BaseClass::Spawn();
		SetThink( &CCitizenResponseSystem::ResponseThink );
	}
	void Queue( int response )
	{
		m_expires[response] = gpGlobals->curtime + 4.0f;
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void InputResponseVitalNPC( inputdata_t &data ) { Queue( VITAL ); }
	void ResponseThink()
	{
		static const char *concepts[] = {
			"TLK_CITIZEN_RESPONSE_SHOT_GUNSHIP", "TLK_CITIZEN_RESPONSE_KILLED_GUNSHIP", "TLK_VITALNPC_DIED"
		};
		CBasePlayer *player = UTIL_PlayerByIndex( 1 );
		if ( !player ) return;
		for ( int i = COUNT - 1; i >= 0; --i )
		{
			if ( m_expires[i] <= gpGlobals->curtime ) continue;
			SetNextThink( gpGlobals->curtime + 0.1f );
			if ( m_next > gpGlobals->curtime ) return;
			float distance = 768.0f * 768.0f;
			CNPC_Citizen *nearest = NULL;
			CBaseEntity *npc = NULL;
			while ( (npc = gEntList.FindEntityByClassname( npc, "npc_citizen" )) != NULL )
			{
				float dist = (player->WorldSpaceCenter() - npc->WorldSpaceCenter()).LengthSqr();
				if ( dist < distance && npc->IsAlive() )
				{
					nearest = static_cast<CNPC_Citizen *>( npc );
					distance = dist;
				}
			}
			if ( nearest && nearest->RespondToPlayer( concepts[i] ) )
			{
				m_next = gpGlobals->curtime + 15.0f;
				m_expires[i] = 0;
				return;
			}
		}
	}
private:
	float m_next;
	float m_expires[COUNT];
};

LINK_ENTITY_TO_CLASS( ai_citizen_response_system, CCitizenResponseSystem );
BEGIN_DATADESC( CCitizenResponseSystem )
	DEFINE_ARRAY( CCitizenResponseSystem, m_expires, FIELD_TIME, CCitizenResponseSystem::COUNT ),
	DEFINE_FIELD( CCitizenResponseSystem, m_next, FIELD_TIME ),
	DEFINE_INPUTFUNC( CCitizenResponseSystem, FIELD_VOID, "ResponseVitalNPC", InputResponseVitalNPC ),
	DEFINE_THINKFUNC( CCitizenResponseSystem, ResponseThink ),
END_DATADESC()

void CitizenGunshipResponse( bool killed )
{
	CBaseEntity *entity = gEntList.FindEntityByClassname( NULL, "ai_citizen_response_system" );
	if ( entity )
		static_cast<CCitizenResponseSystem *>( entity )->Queue( killed ? CCitizenResponseSystem::KILLED : CCitizenResponseSystem::SHOT );
}

//---------------------------------------------------------
// Save/Restore
//---------------------------------------------------------

BEGIN_DATADESC( CNPC_Citizen )
	DEFINE_KEYFIELD( CNPC_Citizen, m_iCitizenType, FIELD_INTEGER, "citizentype" ),
	DEFINE_KEYFIELD( CNPC_Citizen, m_bDontPickupWeapons, FIELD_BOOLEAN, "DontPickupWeapons" ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "EnableWeaponPickup", InputEnableWeaponPickup ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "DisableWeaponPickup", InputDisableWeaponPickup ),
	DEFINE_FIELD( CNPC_Citizen, m_flReadiness, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_Citizen, m_flReadinessSensitivity, FIELD_FLOAT ),
	DEFINE_FIELD( CNPC_Citizen, m_flReadinessLockedUntil, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_flReadinessUpdate, FIELD_TIME ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetReadinessPanic", InputSetReadinessPanic ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetReadinessStealth", InputSetReadinessStealth ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetReadinessLow", InputSetReadinessLow ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetReadinessMedium", InputSetReadinessMedium ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetReadinessHigh", InputSetReadinessHigh ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_FLOAT, "LockReadiness", InputLockReadiness ),

	DEFINE_FIELD( CNPC_Citizen, m_nInspectActivity, FIELD_INTEGER ),
	DEFINE_FIELD( CNPC_Citizen, m_flNextFearSoundTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_flStopManhackFlinch, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_fNextInspectTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_flHealTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_flPlayerHealTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_flPlayerGiveAmmoTime, FIELD_TIME ),
	DEFINE_KEYFIELD( CNPC_Citizen, m_iszAmmoSupply, FIELD_STRING, "ammosupply" ),
	DEFINE_KEYFIELD( CNPC_Citizen, m_iAmmoAmount, FIELD_INTEGER, "ammoamount" ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetMedicOn", InputSetMedicOn ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetMedicOff", InputSetMedicOff ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetAmmoResupplierOn", InputSetAmmoResupplierOn ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetAmmoResupplierOff", InputSetAmmoResupplierOff ),
	DEFINE_FIELD( CNPC_Citizen, m_flAllyHealTime, FIELD_TIME ),
	DEFINE_FIELD( CNPC_Citizen, m_hCurLookTarget, FIELD_EHANDLE ),
//	DEFINE_FIELD( CNPC_Citizen, m_nextHead, FIELD_INTEGER ),
//	DEFINE_FIELD( CNPC_Citizen, m_AssaultBehavior, FIELD_EMBEDDED ),
//	DEFINE_FIELD( CNPC_Citizen, m_FollowBehavior, FIELD_EMBEDDED ),
//	DEFINE_FIELD( CNPC_Citizen, m_StandoffBehavior, FIELD_EMBEDDED ),

	DEFINE_OUTPUT( CNPC_Citizen, m_OnPlayerUse, "OnPlayerUse" ),
	DEFINE_OUTPUT( CNPC_Citizen, m_OnStationOrder, "OnStationOrder" ),
	DEFINE_OUTPUT( CNPC_Citizen, m_OnFollowOrder, "OnFollowOrder" ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_VOID, "SetCommandable", InputSetCommandable ),
	DEFINE_USEFUNC( CNPC_Citizen, Use ),
	DEFINE_INPUTFUNC( CNPC_Citizen, FIELD_STRING, "GiveWeapon", InputGiveWeapon ),

END_DATADESC()

//-----------------------------------------------------------------------------
// Purpose: 
//
//
//-----------------------------------------------------------------------------
// Adapted from CNPC_PlayerCompanion::InputGiveWeapon in SE2007.
void CNPC_Citizen::InputGiveWeapon( inputdata_t &inputdata )
{
	const char *name = inputdata.value.String();
	if ( !name || !*name ) return;
	CBaseCombatWeapon *weapon = Weapon_Create( name );
	if ( !weapon )
	{
		Warning( "Couldn't create weapon %s for citizen %s.\n", name, STRING(GetEntityName()) );
		return;
	}
	if ( GetActiveWeapon() ) Weapon_Drop( GetActiveWeapon() );
	if ( GetEntityName() != NULL_STRING )
		weapon->SetName( AllocPooledString( UTIL_VarArgs("%s_weapon", STRING(GetEntityName())) ) );
	Weapon_Equip( weapon );
}

static ConVar npc_citizen_dont_precache_all( "npc_citizen_dont_precache_all", "0" );

enum { CT_DEFAULT, CT_DOWNTRODDEN, CT_REFUGEE, CT_REBEL, CT_UNIQUE };

static const char *const citizenHeads[] =
{
	"male_01.mdl", "male_02.mdl", "female_01.mdl", "male_03.mdl", "female_02.mdl",
	"male_04.mdl", "female_03.mdl", "male_05.mdl", "female_04.mdl", "male_06.mdl",
	"female_06.mdl", "male_07.mdl", "female_07.mdl", "male_08.mdl", "male_09.mdl"
};

static int CitizenTypeForMap( int type )
{
	if ( type >= CT_DOWNTRODDEN && type <= CT_UNIQUE )
		return type;

	const char *map = STRING( gpGlobals->mapname );
	if ( Q_stristr( map, "canals" ) || Q_stristr( map, "town" ) || Q_stristr( map, "coast" ) )
		return CT_REFUGEE;
	return Q_stristr( map, "c17" ) ? CT_REBEL : CT_DOWNTRODDEN;
}

static const char *CitizenModel( int type, bool medic, const char *head )
{
	const char *group = type == CT_REBEL ? ( medic ? "group03m" : "group03" ) :
		( type == CT_REFUGEE ? "group02" : "group01" );
	return UTIL_VarArgs( "models/humans/%s/%s", group, head );
}

static int CitizenHeadIndex( string_t model )
{
	if ( !model )
		return -1;
	const char *name = STRING( model );
	const char *head = name;
	for ( const char *s = name; *s; ++s )
	{
		if ( *s == '/' || *s == '\\' )
			head = s + 1;
	}
	for ( int i = 0; i < ARRAYSIZE( citizenHeads ); ++i )
		if ( !Q_stricmp( head, citizenHeads[i] ) )
			return i;
	return -1;
}

void CNPC_Citizen::Precache( void )
{
	if( !GetModelName() )
	{
		// Level designer has not provided a default
		// Defaulting to Ted makes it most likely the
		// designer will correct the problem promptly.
		SetModelName( MAKE_STRING( "models/Humans/group01/male_01.mdl" ) );
	}

	// Template makers can choose a different head long after level load.
	const int type = CitizenTypeForMap( m_iCitizenType );
	if ( type != CT_UNIQUE && !npc_citizen_dont_precache_all.GetBool() )
	{
		for ( int i = 0; i < ARRAYSIZE( citizenHeads ); ++i )
		{
			engine->PrecacheModel( CitizenModel( type, false, citizenHeads[i] ) );
			if ( type == CT_REBEL )
				engine->PrecacheModel( CitizenModel( type, true, citizenHeads[i] ) );
		}
	}
	engine->PrecacheModel( STRING( GetModelName() ) );

	BaseClass::Precache();
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
string_t CNPC_Citizen::GetModelName( void ) const
{
	string_t iszModelName = BaseClass::GetModelName();

	//
	// If the model refers to an obsolete model, pretend it was blank
	// so that we pick the new default model.
	//
	if (!strnicmp(STRING(iszModelName), "models/c17_", 11) ||
		!strnicmp(STRING(iszModelName), "models/male", 11) ||
		!strnicmp(STRING(iszModelName), "models/female", 13) ||
		!strnicmp(STRING(iszModelName), "models/citizen", 14))
	{
		return NULL_STRING;
	}

	return iszModelName;
}


//-----------------------------------------------------------------------------
// Prefer the least represented faces among the citizens already in the level.
//-----------------------------------------------------------------------------
void CNPC_Citizen::SelectCitizenModel()
{
	m_iCitizenType = CitizenTypeForMap( m_iCitizenType );
	if ( m_iCitizenType == CT_UNIQUE )
		return;

	int head = CitizenHeadIndex( GetModelName() );
	const int randomFlags = SF_CITIZEN_RANDOM_HEAD | SF_CITIZEN_RANDOM_HEAD_MALE | SF_CITIZEN_RANDOM_HEAD_FEMALE;
	if ( HasSpawnFlags( randomFlags ) || !GetModelName() )
	{
		char gender = HasSpawnFlags( SF_CITIZEN_RANDOM_HEAD_MALE ) ? 'm' :
			( HasSpawnFlags( SF_CITIZEN_RANDOM_HEAD_FEMALE ) ? 'f' : 0 );
		// The Russian Orange Box male cue is only 1.36s for a 15.52s scene.
		// Cast a female rebel only for this known pair of files. A repaired
		// voice pack or an explicit gender keeps the normal casting rules.
		if ( !gender && HasSpawnFlags( SF_CITIZEN_RANDOM_HEAD ) &&
			 !Q_stricmp( STRING( gpGlobals->mapname ), "d3_c17_12" ) && NameMatches( "citizen" ) &&
			 CommandLine()->FindParm( "-russian_voice" ) &&
			 filesystem->Size( "sound/vo/Streetwar/nexus/male01/d3_c17_12_rockets.wav", "GAME" ) == 121784 &&
			 filesystem->Size( "sound/vo/Streetwar/nexus/female01/d3_c17_12_rockets.wav", "GAME" ) == 1385603 )
		{
			gender = 'f';
		}

		RemoveSpawnFlags( randomFlags );
		if ( HasSpawnFlags( SF_NPC_START_EFFICIENT ) )
		{
			SetModelName( MAKE_STRING( "models/humans/group01/male_cheaple.mdl" ) );
			return;
		}

		int counts[ARRAYSIZE( citizenHeads )] = { 0 };
		CAI_BaseNPC **ais = g_AI_Manager.AccessAIs();
		for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
		{
			if ( ais[i] != this && FClassnameIs( ais[i], "npc_citizen" ) )
			{
				int used = CitizenHeadIndex( ais[i]->GetModelName() );
				if ( used >= 0 )
					++counts[used];
			}
		}

		int candidates[ARRAYSIZE( citizenHeads )], count = 0;
		int least = g_AI_Manager.NumAIs() + 1;
		for ( int i = 0; i < ARRAYSIZE( citizenHeads ); ++i )
		{
			if ( gender && citizenHeads[i][0] != gender )
				continue;
			if ( counts[i] < least )
			{
				least = counts[i];
				count = 0;
			}
			if ( counts[i] == least )
				candidates[count++] = i;
		}
		head = candidates[random->RandomInt( 0, count - 1 )];
	}

	// Leave special models such as Odessa and the low-detail civilians intact.
	if ( head >= 0 )
		SetModelName( AllocPooledString( CitizenModel( m_iCitizenType, HasSpawnFlags( SF_CITIZEN_MEDIC ), citizenHeads[head] ) ) );
}

void CNPC_Citizen::OnRestore()
{
	BaseClass::OnRestore();
	// Older saves serialized citizens without the companion damage filter.
	CapabilitiesAdd( bits_CAP_FRIENDLY_DMG_IMMUNE );
}

void CNPC_Citizen::Spawn( void )
{
	m_flReadinessSensitivity = random->RandomFloat( 0.7f, 1.3f );
	m_flReadinessUpdate = gpGlobals->curtime;
	SelectCitizenModel();

	Precache();

	SetModel( STRING( GetModelName() ) );

	if ( HasSpawnFlags( SF_CITIZEN_AMMORESUPPLIER ) )
		m_nSkin = 2;

	SetHullType(HULL_HUMAN);
	SetHullSizeNormal();

	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	SetBloodColor( BLOOD_COLOR_RED );
	m_iHealth			= sk_citizen_health.GetFloat();
	m_flFieldOfView		= 0.02;
	m_NPCState		= NPC_STATE_NONE;

	CapabilitiesClear();
	CapabilitiesAdd( bits_CAP_SQUAD | bits_CAP_MOVE_GROUND | bits_CAP_MOVE_CLIMB );
	CapabilitiesAdd( bits_CAP_ANIMATEDFACE | bits_CAP_TURN_HEAD );
	CapabilitiesAdd( bits_CAP_USE_WEAPONS | bits_CAP_AIM_GUN | bits_CAP_MOVE_SHOOT );
	CapabilitiesAdd( bits_CAP_NO_HIT_PLAYER | bits_CAP_FRIENDLY_DMG_IMMUNE );
	CapabilitiesAdd( bits_CAP_DUCK | bits_CAP_DOORS_GROUP );

	m_flStopManhackFlinch = -1;

	m_HackedGunPos = Vector ( 0, 0, 55 );

	m_iszIdleExpression = MAKE_STRING("scenes/Expressions/CitizenIdle.vcd");
	m_iszAlertExpression = MAKE_STRING("scenes/Expressions/CitizenAlert.vcd");
	m_iszCombatExpression = MAKE_STRING("scenes/Expressions/CitizenCombat.vcd");

	NPCInit();
	SetUse( &CNPC_Citizen::Use );

	m_szFriends[0] = "npc_citizen";
	m_szFriends[1] = "npc_barney";
	m_szFriends[2] = "npc_alyx";
}

void CNPC_Citizen::PostNPCInit( void )
{
	if( m_spawnflags & SF_CITIZEN_FOLLOW )
	{
		m_FollowBehavior.SetFollowTarget( UTIL_PlayerByIndex( 1 ) );
	}

	BaseClass::PostNPCInit();
}

bool CNPC_Citizen::CreateBehaviors()
{
	AddBehavior( &m_ActBusyBehavior );
	AddBehavior( &m_AssaultBehavior );
	AddBehavior( &m_StandoffBehavior );
	AddBehavior( &m_FollowBehavior );
	
	return BaseClass::CreateBehaviors();
}


//-----------------------------------------------------------------------------
// Purpose: Overridden to switch our behavior between passive and rebel. We
//			become combative after Gordon becomes a criminal.
//-----------------------------------------------------------------------------
Class_T	CNPC_Citizen::Classify( void )
{
	if (GlobalEntity_GetState("gordon_precriminal") == GLOBAL_ON)
	{
		return CLASS_CITIZEN_PASSIVE;
	}

	return CLASS_PLAYER_ALLY;
}

//---------------------------------------------------------
//---------------------------------------------------------
bool CNPC_Citizen::FCanCheckAttacks( void )
{
	if( GetEnemy() && FClassnameIs( GetEnemy(), "proto_sniper" ) )
	{
		// Don't attack the sniper. Just know about him.
		return false;
	}

	return BaseClass::FCanCheckAttacks();
}

//---------------------------------------------------------
//---------------------------------------------------------
int CNPC_Citizen::GetSoundInterests ( void )
{
	return	SOUND_WORLD			|
			SOUND_COMBAT		|
			SOUND_PLAYER		|
			SOUND_DANGER;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNPC_Citizen::LocateEnemySound()
{
#if 0
	if ( !GetEnemy() )
		return;

	float flZDiff = GetLocalOrigin().z - GetEnemy()->GetLocalOrigin().z;

	if( flZDiff < -128 )
	{
		EmitSound( "NPC_Citizen.UpThere" );
	}
	else if( flZDiff > 128 )
	{
		EmitSound( "NPC_Citizen.DownThere" );
	}
	else
	{
		EmitSound( "NPC_Citizen.OverHere" );
	}
#endif
}

//------------------------------------------------------------------------------
// Purpose :
// Input   :
// Output  :
//------------------------------------------------------------------------------
void CNPC_Citizen::DeathSound ( void )
{
	if ( ai_debug_medic.GetBool() && ( m_spawnflags & SF_CITIZEN_MEDIC ) )
		Msg( "Medic died\n" );

	// Sentences don't play on dead NPCs
	SentenceStop();

	EmitSound( "NPC_Citizen.Die" );

	int lifeState = m_lifeState;
	m_lifeState = LIFE_ALIVE;
	m_lifeState = lifeState;
}

//------------------------------------------------------------------------------
// Purpose :
// Input   :
// Output  :
//------------------------------------------------------------------------------
void CNPC_Citizen::PainSound ( void )
{
	EmitSound( "npc_citizen.die" );
}

//------------------------------------------------------------------------------
// Purpose : 
// Input   : 
// Output  : 
//------------------------------------------------------------------------------
void CNPC_Citizen::FearSound ( void )
{
}


int CNPC_Citizen::SupplyAmmoType( CBasePlayer *player )
{
	if ( !player || !HasSpawnFlags(SF_CITIZEN_AMMORESUPPLIER) || !m_iszAmmoSupply ||
		m_iAmmoAmount <= 0 || gpGlobals->curtime < m_flPlayerGiveAmmoTime )
		return -1;
	const char *name = STRING(m_iszAmmoSupply);
	int type = GetAmmoDef()->Index( name );
	if ( type < 0 && !Q_stricmp( name, "SMG1" ) )
		type = GetAmmoDef()->Index( "MediumRound" );
	if ( type < 0 ) return -1;

	int count = player->GetAmmoCount( type );
	if ( count && GetAmmoDef()->MaxCarry( type ) - count < m_iAmmoAmount ) return -1;
	for ( int i = 0; i < player->WeaponCount(); ++i )
	{
		CBaseCombatWeapon *w = player->GetWeapon(i);
		if ( w && (w->GetPrimaryAmmoType() == type || w->GetSecondaryAmmoType() == type) )
			return type;
	}
	return -1;
}

bool CNPC_Citizen::CanHeal( void )
{ 
	if ( !( m_spawnflags & (SF_CITIZEN_MEDIC | SF_CITIZEN_AMMORESUPPLIER) ) )
		return false;

	if ( m_flHealTime > gpGlobals->curtime)
		return false;

	if ( m_NPCState == NPC_STATE_SCRIPT )
		return false;

	return true;
}

// The player can request a partially recharged kit. Automatic heals wait for a full one.
static float AvailablePlayerHeal( float fullAt )
{
	const float delay = sk_citizen_heal_player_delay.GetFloat();
	const float amount = sk_citizen_heal_player.GetFloat();
	if ( delay <= 0 || fullAt <= gpGlobals->curtime )
		return amount;
	return max( 0.0f, amount * ( 1.0f - ( fullAt - gpGlobals->curtime ) / delay ) );
}

bool CNPC_Citizen::ShouldHealTarget( CBaseEntity *pTarget, bool bActiveUse )
{
	if ( !pTarget || !pTarget->IsAlive() || IRelationType( pTarget ) != D_LI )
		return false;

	if ( pTarget->IsPlayer() && SupplyAmmoType( ToBasePlayer( pTarget ) ) >= 0 )
		return true;
	if ( !HasSpawnFlags( SF_CITIZEN_MEDIC ) || pTarget->m_iHealth >= pTarget->m_iMaxHealth )
		return false;
	if ( !bActiveUse && GetCommandGoal() != vec3_invalid &&
		 ( pTarget->GetAbsOrigin() - GetAbsOrigin() ).Length() >= HEAL_TARGET_RANGE )
		return false;

	if ( pTarget->IsPlayer() )
	{
		const int missing = pTarget->m_iMaxHealth - pTarget->m_iHealth;
		if ( bActiveUse )
			return min( float( missing ), AvailablePlayerHeal( m_flPlayerHealTime ) ) >= sk_citizen_heal_player_min_forced.GetFloat();
		return m_flPlayerHealTime <= gpGlobals->curtime && missing >= sk_citizen_heal_player.GetFloat();
	}

	// The retail citizen AI uses the 60% threshold for injured squadmates.
	return m_flAllyHealTime <= gpGlobals->curtime &&
		   pTarget->m_iHealth <= pTarget->m_iMaxHealth * sk_citizen_heal_player_min_pct.GetFloat();
}

void CNPC_Citizen::Heal( void )
{
	if ( !CanHeal() )
		  return;

	CBaseEntity *pTarget = GetTarget();
	if ( !pTarget || !pTarget->IsAlive() ) return;

	Vector target = pTarget->GetAbsOrigin() - GetAbsOrigin();
	if ( target.Length() > HEAL_TARGET_RANGE * 2 )
		return;

	m_flHealTime = gpGlobals->curtime + sk_citizen_heal_any_delay.GetFloat();
	CBasePlayer *player = ToBasePlayer( pTarget );
	int ammo = SupplyAmmoType( player );
	if ( ammo >= 0 && player->GiveAmmo( m_iAmmoAmount, ammo, false ) > 0 )
		m_flPlayerGiveAmmoTime = gpGlobals->curtime + sk_citizen_giveammo_player_delay.GetFloat();
	if ( !HasSpawnFlags( SF_CITIZEN_MEDIC ) || pTarget->m_iHealth >= pTarget->m_iMaxHealth )
		return;

	const int amount = player ? RoundFloatToInt( AvailablePlayerHeal( m_flPlayerHealTime ) ) : sk_citizen_heal_ally.GetInt();
	if ( amount <= 0 || ( player && m_flPlayerHealTime > gpGlobals->curtime &&
		 amount < sk_citizen_heal_player_min_forced.GetFloat() ) )
		return;

	float &nextHeal = player ? m_flPlayerHealTime : m_flAllyHealTime;
	nextHeal = gpGlobals->curtime + ( player ? sk_citizen_heal_player_delay.GetFloat() : sk_citizen_heal_ally_delay.GetFloat() );
	pTarget->TakeHealth( amount, DMG_GENERIC );
	pTarget->RemoveAllDecals();
	if ( ai_debug_medic.GetBool() )
		Msg( this, AIMF_IGNORE_SELECTED, "Medic healing %s for %d points at %f, next at %f\n", player ? "player" : "ally", amount, gpGlobals->curtime, nextHeal );
}


//------------------------------------------------------------------------------
// Purpose :
// Input   :
// Output  :
//------------------------------------------------------------------------------
void CNPC_Citizen::HandleAnimEvent( animevent_t *pEvent )
{
	switch( pEvent->event )
	{
	case CITIZEN_AE_HEAL:		// Heal my target (if within range)
		Heal();
		break;
	case NPC_EVENT_LEFTFOOT:
		{
			EmitSound( "NPC_Citizen.FootstepLeft" );
		}
		break;
	case NPC_EVENT_RIGHTFOOT:
		{
			EmitSound( "NPC_Citizen.FootstepRight" );
		}
		break;

	case EVENT_WEAPON_RELOAD:
		if ( GetActiveWeapon() )
		{
			GetActiveWeapon()->WeaponSound( RELOAD_NPC );
			GetActiveWeapon()->m_iClip1 = GetActiveWeapon()->GetMaxClip1(); 
			ClearCondition(COND_LOW_PRIMARY_AMMO);
			ClearCondition(COND_NO_PRIMARY_AMMO);
			ClearCondition(COND_NO_SECONDARY_AMMO);
		}
		break;

	default:
		BaseClass::HandleAnimEvent( pEvent );
		break;
	}
}

//---------------------------------------------------------
//---------------------------------------------------------
int CNPC_Citizen::SelectHealSchedule()
{
	if ( CanHeal() )
	{
		CBaseEntity *pEntity = PlayerInRange( GetLocalOrigin(), HEAL_RANGE );
		if ( pEntity && ShouldHealTarget( pEntity, HasCondition( COND_CIT_PLAYERHEALREQUEST ) ) )
		{
			SetTarget( pEntity );
			return SCHED_CITIZEN_HEAL;
		}
		
		if ( m_pSquad )
		{
			pEntity = NULL;
			float distClosestSq = HEAL_RANGE*HEAL_RANGE;
			float distCurSq;
			
			AISquadIter_t iter;
			CAI_BaseNPC *pSquadmate = m_pSquad->GetFirstMember( &iter );
			while ( pSquadmate )
			{
				if ( pSquadmate != this )
				{
					distCurSq = ( GetAbsOrigin() - pSquadmate->GetAbsOrigin() ).LengthSqr();
					if ( distCurSq < distClosestSq && ShouldHealTarget( pSquadmate ) )
					{
						distClosestSq = distCurSq;
						pEntity = pSquadmate;
					}
				}

				pSquadmate = m_pSquad->GetNextMember( &iter );
			}
			
			if ( pEntity )
			{
				SetTarget( pEntity );
				return SCHED_CITIZEN_HEAL;
			}
		}
	}
	else
	{
		if ( HasCondition( COND_CIT_PLAYERHEALREQUEST ) )
			Msg( "Would say: sorry, need to recharge\n" );
	}
	
	return SCHED_NONE;
}

//---------------------------------------------------------
//---------------------------------------------------------
int CNPC_Citizen::SelectSchedule ( void )
{
	// SE2007: passengers stay in their train pose until detached.
	CBaseEntity *parent = GetMoveParent();
	if ( parent && FClassnameIs( parent, "func_tracktrain" ) )
	{
		if ( GetMoveType() != MOVETYPE_NONE )
		{
			CapabilitiesRemove( bits_CAP_MOVE_GROUND );
			SetMoveType( MOVETYPE_NONE );
		}
		return SCHED_CITIZEN_SIT_ON_TRAIN;
	}

	if( HasCondition( COND_HEAR_DANGER ) )
	{
		CSound *pSound;
		pSound = GetBestSound();

		ASSERT( pSound != NULL );

		if ( pSound && (pSound->m_iType & SOUND_DANGER) )
		{
			Speak( TLK_DANGER );
			return SCHED_TAKE_COVER_FROM_BEST_SOUND;
		}
	}
	
	bool bHaveCommandGoal = (GetCommandGoal() != vec3_invalid);
	
	if ( HasCondition( COND_BETTER_WEAPON_AVAILABLE ) && !m_bDontPickupWeapons &&
		 !IsInAScript() && !GetActiveWeapon() && !bHaveCommandGoal )
	{
		CBaseCombatWeapon *weapon = dynamic_cast<CBaseCombatWeapon *>( Weapon_FindUsable( WEAPON_SEARCH_DELTA ) );
		if ( weapon )
		{
			m_flNextWeaponSearchTime = gpGlobals->curtime + 10;
			weapon->ReserveForNPC( this, 10 );
			SetTarget( weapon );
			return SCHED_NEW_WEAPON;
		}
	}

	int schedule = SelectHealSchedule();
	if ( schedule != SCHED_NONE )
		return schedule;

	if ( bHaveCommandGoal && VeryFarFromCommandGoal() )	
		return SCHED_MOVE_TO_COMMAND_GOAL;

	if ( !bHaveCommandGoal && 
		m_FollowBehavior.CanSelectSchedule() && m_FollowBehavior.FarFromFollowTarget() && 
		( !m_StandoffBehavior.CanSelectSchedule() || 
		  m_StandoffBehavior.IsBehindBattleLines( m_FollowBehavior.GetFollowTarget()->GetAbsOrigin() ) ) )
	{
		DeferSchedulingToBehavior( &m_FollowBehavior );
	}
	else if ( !BehaviorSelectSchedule() )
	{
		if( bHaveCommandGoal && !NearCommandGoal() )
		{
			return SCHED_MOVE_TO_COMMAND_GOAL;
		}

		switch ( m_NPCState )
		{
		case NPC_STATE_IDLE:
			break;

		case NPC_STATE_ALERT:
			break;

		case NPC_STATE_COMBAT:

			if ( HasCondition ( COND_NO_PRIMARY_AMMO ) )
			{
#if 0
				return SCHED_HIDE_AND_RELOAD;
#else
				// @TODO (toml 05-07-03): e3-03 hack. prevent SW citizens from running inside during closing scene. remove afterwards
				
				return SCHED_RELOAD;
#endif
			}

			break;
		}
	}

	return BaseClass::SelectSchedule();
}


//---------------------------------------------------------
//---------------------------------------------------------
int CNPC_Citizen::TranslateSchedule( int scheduleType ) 
{
	switch( scheduleType )
	{
	case SCHED_TAKE_COVER_FROM_BEST_SOUND:
		return SCHED_CITIZEN_TAKE_COVER_FROM_BEST_SOUND;

	case SCHED_FLEE_FROM_BEST_SOUND:
		return SCHED_CITIZEN_FLEE_FROM_BEST_SOUND;

	case SCHED_CHASE_ENEMY:
		// A scripted RPG target can be on a roof. Wait for the missile
		// instead of trying to chase the bullseye between shots.
		if ( GetEnemy() && FClassnameIs( GetEnemy(), "npc_bullseye" ) &&
			 GetActiveWeapon() && FClassnameIs( GetActiveWeapon(), "weapon_rpg" ) )
			return SCHED_STANDOFF;

		if( GetCommandGoal() != vec3_invalid )
		{
			return SCHED_STANDOFF;
		}

		if ( GetEnemy() && GetEnemy()->ClassMatches( "npc_turret_*" ) )
			return SCHED_TAKE_COVER_FROM_ENEMY;

		return SCHED_CHASE_ENEMY;

	case SCHED_RANGE_ATTACK1:
		if ( GetEnemy() && GetEnemy()->ClassMatches( "npc_turret_*" ) )
		{
			if ( GetEnemy()->ClassMatches( "npc_turret_floor" ) )
			{
				Vector dir = GetAbsOrigin() - GetEnemy()->EyePosition();
				float dist = VectorNormalize( dir );

				if ( dist > 4.0*12.0 )
				{
					Vector forward;
					GetEnemy()->GetVectors( &forward, NULL, NULL );

					if ( fabs( forward.Dot( dir ) ) < 0.42 )
						break;
				}
			}
			return SCHED_TAKE_COVER_FROM_ENEMY;
		}
	case SCHED_FAIL_TAKE_COVER:
		if ( GetEnemy() && GetEnemy()->ClassMatches( "npc_turret_*" ) )
		{
			return SCHED_CITIZEN_FAIL_TAKE_COVER_TURRET;
		}
	}

	return BaseClass::TranslateSchedule( scheduleType );
}

//---------------------------------------------------------
//---------------------------------------------------------
void CNPC_Citizen::GatherConditions( void )
{
	BaseClass::GatherConditions();

	ClearCondition( COND_BETTER_WEAPON_AVAILABLE );
	if ( m_iCitizenType == CT_REBEL && !m_bDontPickupWeapons && !IsInAScript() &&
		 GetCommandGoal() == vec3_invalid && !m_AssaultBehavior.IsRunning() &&
		 m_NPCState != NPC_STATE_SCRIPT && !IsCurSchedule( SCHED_NEW_WEAPON ) &&
		 !GetActiveWeapon() && Weapon_IsBetterAvailable() )
		SetCondition( COND_BETTER_WEAPON_AVAILABLE );

	if( gpGlobals->curtime > m_flStopManhackFlinch )
	{
		ClearCondition( COND_CIT_HURTBYMANHACK );
	}
	else
	{
		SetCondition( COND_CIT_HURTBYMANHACK );
	}

}

#if 0
//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CNPC_Citizen::ShouldStandoff( void )
{
	// Short-circuiting this for now, until we have a plan
	// for NPC-initiated behaviour selection. (sjb)
	return false;

	if( HasCondition( COND_ENEMY_UNREACHABLE ) )
	{
		return true;
	}

	return false;
}
#endif

//---------------------------------------------------------
//---------------------------------------------------------
// Orange Box player-companion readiness. Negative modes are script-controlled.
int CNPC_Citizen::ReadinessLevel() const
{
	if ( m_flReadiness < 0 ) return (int)m_flReadiness;
	return m_flReadiness <= 0.1f ? 0 : (m_flReadiness <= 0.95f ? 1 : 2);
}

void CNPC_Citizen::InputLockReadiness( inputdata_t &data )
{
	float duration = data.value.Float();
	m_flReadinessLockedUntil = duration == -1 ? FLT_MAX : gpGlobals->curtime + duration;
}

void CNPC_Citizen::SetReadiness( float value )
{
	int old = ReadinessLevel();
	m_flReadiness = value;
	if ( old == ReadinessLevel() ) return;
	// Re-translate only locomotion. A scripted scene or a reload must not restart.
	Activity act = GetIdealActivity();
	if ( m_NPCState != NPC_STATE_SCRIPT &&
		(act == ACT_IDLE || act == ACT_IDLE_ANGRY || act == ACT_WALK || act == ACT_RUN) )
		SetActivity( act );
	if ( ai_debug_readiness.GetBool() )
		DevMsg( "Readiness %s: %d -> %d\n", GetDebugName(), old, ReadinessLevel() );
}

void CNPC_Citizen::PrescheduleThink( void )
{
	BaseClass::PrescheduleThink();
	UpdatePlayerSquad();
	float dt = clamp( gpGlobals->curtime - m_flReadinessUpdate, 0.0f, 0.5f );
	m_flReadinessUpdate = gpGlobals->curtime;
	if ( m_flReadiness >= 0 && gpGlobals->curtime >= m_flReadinessLockedUntil )
	{
		float value = m_flReadiness;
		if ( HasCondition(COND_HEAR_COMBAT) || HasCondition(COND_HEAR_BULLET_IMPACT) )
			value = max( value, 0.95f );
		if ( HasCondition(COND_HEAR_DANGER) || HasCondition(COND_SEE_ENEMY) )
			value = 1;
		if ( ai_readiness_decay.GetFloat() > 0 )
		{
			float sensitivity = m_flReadinessSensitivity > 0 ? m_flReadinessSensitivity : 1;
			value = max( 0.0f, value - dt * sensitivity / ai_readiness_decay.GetFloat() );
		}
		SetReadiness( value );
	}
	
	if( HasCondition( COND_HEAR_DANGER ) )
	{
		CSound *pBestSound;
		pBestSound = GetBestSound();
		Assert( pBestSound != NULL );
		
		if( pBestSound && !FVisible( pBestSound->GetSoundOrigin() ) )
		{
			// Can't see this sound, so don't worry about it.
			ClearCondition( COND_HEAR_DANGER );
		}
	}

	if( IsSelected() )
	{
		// For now, just draw this box. Done this way so that
		// it works irrespective of how DEVELOPER is set.
		NDebugOverlay::EntityBounds(this, 255, 100, 0, 0 ,0.1);
	}

	if( GetCommandGoal() != vec3_invalid )
	{
		NDebugOverlay::Line( GetAbsOrigin() + Vector( 0, 0, 8 ), GetCommandGoal() + Vector( 0, 0, 8 ), 0,255,0, false, 0.05 );
	}

#if 0
	if( ShouldStandoff() && !m_StandoffBehavior.IsActive() )
	{
		m_StandoffBehavior.SetActive( true );
		m_StandoffBehavior.SetTestNoDamage( false );
		m_StandoffBehavior.SetParameters( AI_DEFAULT_CITIZEN_STANDOFF_PARAMS );
	}
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Override base class activiites
// Input  :
// Output :
//-----------------------------------------------------------------------------
// TranslateActivity alternates NPC and weapon remaps. Resolve both the base
// and weapon forms against the model's private Orange Box activities.
Activity CNPC_Citizen::ReadinessActivity( Activity activity )
{
	bool idle = activity == ACT_IDLE || activity == ACT_IDLE_ANGRY || activity == ACT_IDLE_SMG1 || activity == ACT_IDLE_ANGRY_SMG1;
	bool walk = activity == ACT_WALK || activity == ACT_WALK_RIFLE || activity == ACT_WALK_AIM_RIFLE;
	bool run = activity == ACT_RUN || activity == ACT_RUN_RIFLE || activity == ACT_RUN_AIM_RIFLE;
	if ( !(idle || walk || run) || m_NPCState == NPC_STATE_SCRIPT ) return activity;
	const int level = ReadinessLevel();
	const char *name = NULL;
	if ( level == -2 )
		name = run ? "ACT_RUN_PANICKED" : "ACT_CROUCH_PANICKED";
	else if ( level == -1 )
		name = idle ? "ACT_IDLE_STEALTH" : (walk ? "ACT_WALK_STEALTH" : "ACT_RUN_STEALTH");
	else if ( GetActiveWeapon() )
	{
		bool aim = activity == ACT_IDLE_ANGRY_SMG1 || activity == ACT_IDLE_ANGRY ||
			activity == ACT_WALK_AIM_RIFLE || activity == ACT_RUN_AIM_RIFLE;
		if ( idle && FClassnameIs( GetActiveWeapon(), "weapon_shotgun" ) )
			name = level == 0 ? "ACT_IDLE_SHOTGUN_RELAXED" : (level == 1 ? "ACT_IDLE_SHOTGUN_STIMULATED" : "ACT_IDLE_SHOTGUN_AGITATED");
		else if ( FClassnameIs( GetActiveWeapon(), "weapon_rpg" ) )
		{
			if ( level == 0 ) name = idle ? "ACT_IDLE_RPG_RELAXED" : (walk ? "ACT_WALK_RPG_RELAXED" : "ACT_RUN_RPG_RELAXED");
		}
		else if ( FClassnameIs( GetActiveWeapon(), "weapon_smg1" ) || FClassnameIs( GetActiveWeapon(), "weapon_ar2" ) ||
			FClassnameIs( GetActiveWeapon(), "weapon_shotgun" ) )
		{
			if ( level == 2 ) return idle ? ACT_IDLE_ANGRY_SMG1 : (walk ? ACT_WALK_AIM_RIFLE : ACT_RUN_AIM_RIFLE);
			if ( level == 0 )
				name = idle ? "ACT_IDLE_SMG1_RELAXED" : (walk ? "ACT_WALK_RIFLE_RELAXED" : "ACT_RUN_RIFLE_RELAXED");
			else if ( aim )
				name = idle ? "ACT_IDLE_AIM_RIFLE_STIMULATED" : (walk ? "ACT_WALK_AIM_RIFLE_STIMULATED" : "ACT_RUN_AIM_RIFLE_STIMULATED");
			else
				name = idle ? "ACT_IDLE_SMG1_STIMULATED" : (walk ? "ACT_WALK_RIFLE_STIMULATED" : "ACT_RUN_RIFLE_STIMULATED");
		}
	}
	if ( !name ) return activity;
	// Private MDL activities are registered lazily by LookupActivity.
	int mapped = LookupActivity( name );
	if ( mapped <= 0 ) return activity;
	if ( ai_debug_readiness.GetInt() > 1 )
		DevMsg( "Readiness pose %s: %s\n", GetDebugName(), name );
	return (Activity)mapped;
}

Activity CNPC_Citizen::NPC_TranslateActivity( Activity activity )
{
	if ( activity == ACT_RUN && ( IsCurSchedule( SCHED_TAKE_COVER_FROM_BEST_SOUND ) || IsCurSchedule( SCHED_FLEE_FROM_BEST_SOUND ) ) )
	{
		if ( random->RandomInt( 0, 1 ) && HaveSequenceForActivity( ACT_RUN_PROTECTED ) )
			activity = ACT_RUN_PROTECTED;
	}

	activity = BaseClass::NPC_TranslateActivity( activity );
	if ( activity == ACT_IDLE && (m_NPCState == NPC_STATE_COMBAT || m_NPCState == NPC_STATE_ALERT) )
	{
		if (gpGlobals->curtime - m_flLastAttackTime < 3)
		{
			activity = ACT_IDLE_ANGRY;
		}
	}

	return ReadinessActivity( activity );
}

//-----------------------------------------------------------------------------
// Purpose: Returns the activity for the given hint type.
// Input  : sHintType - 
//-----------------------------------------------------------------------------
Activity CNPC_Citizen::GetHintActivity( short sHintType )
{
	if ( sHintType == HINT_HEALTH_KIT )
	{
		// TODO: We don't have an activity for this, so just idle for a bit
		return ACT_IDLE_ANGRY;
	}

	return BaseClass::GetHintActivity( sHintType );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNPC_Citizen::SetLookTarget(CBaseEntity *pLookTarget)
{
	m_hCurLookTarget = pLookTarget;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseEntity *CNPC_Citizen::EyeLookTarget()
{
	if (m_hCurLookTarget != NULL)
	{
		return m_hCurLookTarget;
	}

	return BaseClass::EyeLookTarget();
}


//---------------------------------------------------------

bool CNPC_Citizen::gm_bFindingTurretCover;

bool CNPC_Citizen::FindCoverPos( CBaseEntity *pEntity, Vector *pResult)
{
	gm_bFindingTurretCover = pEntity->ClassMatches( "npc_turret_floor" );
	bool result = BaseClass::FindCoverPos( pEntity, pResult );
	gm_bFindingTurretCover = false;
	return result;
}

bool CNPC_Citizen::IsCoverPosition( const Vector &vecThreat, const Vector &vecPosition )
{
	if ( gm_bFindingTurretCover && GetEnemy() )
	{
		Vector dir = vecPosition - vecThreat;
		float dist = VectorNormalize( dir );

		if ( dist > 4.0*12.0 )
		{
			Vector forward;
			GetEnemy()->GetVectors( &forward, NULL, NULL );

			if ( forward.Dot( dir ) < 0.42 )
				return true;
		}
	}

	return BaseClass::IsCoverPosition( vecThreat, vecPosition );
}

bool CNPC_Citizen::ValidateNavGoal()
{
	bool result;
	if ( GetNavigator()->GetGoalType() == GOALTYPE_COVER && GetEnemy() && GetEnemy()->ClassMatches( "npc_turret_floor" ) )
		gm_bFindingTurretCover = true;
	result = BaseClass::ValidateNavGoal();
	gm_bFindingTurretCover = false;
	return result;
}


//---------------------------------------------------------
//---------------------------------------------------------
void CNPC_Citizen::StartTask( const Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_CIT_SIT_ON_TRAIN:
		SetSequenceByName( NameMatches("citizen_train_2") ? "d1_t01_TrainRide_Sit_Idle" : "d1_t01_TrainRide_Stand" );
		SetIdealActivity( ACT_DO_NOT_DISTURB );
		break;
	case TASK_CIT_LEAVE_TRAIN:
		SetSequenceByName( NameMatches("citizen_train_2") ? "d1_t01_TrainRide_Sit_Exit" : "d1_t01_TrainRide_Stand_Exit" );
		SetIdealActivity( ACT_DO_NOT_DISTURB );
		break;

	case TASK_SOUND_WAKE:
		LocateEnemySound();
		m_flWaitFinished = gpGlobals->curtime + 0.5;
		break;

	case TASK_CIT_DEFER_MANHACKFLINCH:
		{
			//m_flNextManhackFlinch = gpGlobals->curtime + pTask->flTaskData;
			TaskComplete();
			break;
		}

	case TASK_CIT_GET_LOOK_TARGET:
		{
			// In order, Citizens want to look at 
			// Player
			// Metropolice
			// Other Citizen
			AISightIter_t iter;
			CBaseEntity *pEnt;

			SetLookTarget( NULL );
			pEnt = GetSenses()->GetFirstSeenEntity( &iter );

			while( pEnt )
			{
				// Search all of the NPCs visible to me and find 
				// a metrocop.
				if ( FClassnameIs( pEnt, "NPC_metropolice" ) )
				{
					SetLookTarget(pEnt);
					break;
				}

				pEnt = GetSenses()->GetNextSeenEntity( &iter );
			}
		}
		TaskComplete();
		break;

	case TASK_CIT_TARGET_POLICE:
		{
			AISightIter_t iter;
			CBaseEntity *pEnt;
			CAI_BaseNPC *pNPC;
			CAI_BaseNPC *pNPCLook = NULL;

			pEnt = GetSenses()->GetFirstSeenEntity( &iter );

			while( pEnt )
			{
				// Search all of the NPCs visible to me and find 
				// a metrocop.
				if( FClassnameIs( pEnt, "NPC_metropolice" ) )
				{
					pNPC = pEnt->MyNPCPointer();

					if( pNPC )
					{
						// Now, if this metrocop can't see me, make him my target!
						// Later, target the nearest cop.
						if( !pNPC->FInViewCone( this ) )
						{
							// This officer can't see me. Target him.
							pNPCLook = pNPC;
							break;
						}
						else
						{
							// Oops! This officer can see me. Don't target any
							// officers for taunts/attacks, or I'll be caught.
							break;
						}
					}
				}

				pEnt = GetSenses()->GetNextSeenEntity( &iter );
			}

			SetLookTarget(pNPCLook);

			if (pNPCLook)
			{
				TaskComplete();
			}
			else
			{
				TaskFail(FAIL_NO_TARGET);
			}

			break;
		}

	case TASK_CIT_FACE_GROUP:
		TaskComplete();
		break;

	case TASK_CIT_HEAL:
		Speak( "TLK_HEAL" );
		SetIdealActivity( (Activity)ACT_CIT_HEAL );
		break;
	
	default:
		BaseClass::StartTask( pTask );
		break;
	}
}


//---------------------------------------------------------
//---------------------------------------------------------
void CNPC_Citizen::TaskFail( AI_TaskFailureCode_t code )
{
	// Let the squad move out of the way before attempting the same approach again.
	if ( IsCurSchedule( SCHED_CITIZEN_HEAL ) && GetTarget() && HasSpawnFlags( SF_CITIZEN_MEDIC ) )
	{
		float &nextHeal = GetTarget()->IsPlayer() ? m_flPlayerHealTime : m_flAllyHealTime;
		nextHeal = max( nextHeal, gpGlobals->curtime + sk_citizen_heal_ally_delay.GetFloat() );
	}
	BaseClass::TaskFail( code );
}

void CNPC_Citizen::RunTask( const Task_t *pTask )
{
	const bool bMovingToHeal = pTask->iTask == TASK_MOVE_TO_TARGET_RANGE && IsCurSchedule( SCHED_CITIZEN_HEAL );
	if ( ( bMovingToHeal || pTask->iTask == TASK_CIT_HEAL ) && ( !GetTarget() || !GetTarget()->IsAlive() ) )
	{
		TaskFail( FAIL_NO_TARGET );
		return;
	}

	switch( pTask->iTask )
	{
		case TASK_CIT_SIT_ON_TRAIN:
			if ( !GetMoveParent() )
			{
				SetMoveType( MOVETYPE_STEP );
				CapabilitiesAdd( bits_CAP_MOVE_GROUND );
				TaskComplete();
			}
			break;
		case TASK_CIT_LEAVE_TRAIN:
			if ( IsSequenceFinished() )
			{
				SetupVPhysicsHull();
				TaskComplete();
			}
			break;

		case TASK_SOUND_WAKE:
			if( gpGlobals->curtime > m_flWaitFinished )
			{
				TaskComplete();
			}
			break;

		case TASK_CIT_HEAL:
			if ( IsSequenceFinished() )
			{
				TaskComplete();
			}
			else
			{
				if ( ( GetTarget()->GetAbsOrigin() - GetAbsOrigin() ).Length2D() > HEAL_RANGE/2 )
					TaskComplete();

				GetMotor()->SetIdealYawToTargetAndUpdate( GetTarget()->GetAbsOrigin() );
			}
			break;
		default:
			BaseClass::RunTask( pTask );
			break;
	}
}

//---------------------------------------------------------
//---------------------------------------------------------
bool CNPC_Citizen :: FValidateHintType ( CAI_Hint *pHint )
{
	switch( pHint->HintType() )
	{
	case HINT_URBAN_SHELTER:
		return true;
		break;

	case HINT_FOLLOW_WAIT_POINT:
		return true;
		break;

	case HINT_HEALTH_KIT:
		return true;
		break;

	default:
		return false;
		break;
	}

	return FALSE;
}


//---------------------------------------------------------
//---------------------------------------------------------
int CNPC_Citizen::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
	if( info.GetAttacker() )
	{
		if( FClassnameIs( info.GetAttacker(), "npc_manhack" ) )
		{
				m_flStopManhackFlinch = gpGlobals->curtime + 1.5;
				SetCondition( COND_CIT_HURTBYMANHACK );
		}
	}

	return BaseClass::OnTakeDamage_Alive( info );
}

//-----------------------------------------------------------------------------
bool CNPC_Citizen::PassesDamageFilter( const CTakeDamageInfo &info )
{
#ifdef IMPERVIOUS_TO_PLAYER
	if ( info.GetAttacker() && info.GetAttacker()->IsPlayer() )
	{
		m_fNoDamageDecal = true;
		return false;
	}
#endif

	return BaseClass::PassesDamageFilter( info );
}


//-----------------------------------------------------------------------------
// Purpose: Allows for modification of the interrupt mask for the current schedule.
//			In the most cases the base implementation should be called first.
//-----------------------------------------------------------------------------
void CNPC_Citizen::BuildScheduleTestBits( void )
{
	BaseClass::BuildScheduleTestBits();

	if ( !IsInAScript() && !IsCurSchedule( SCHED_NEW_WEAPON ) && !GetActiveWeapon() )
		SetCustomInterruptCondition( COND_BETTER_WEAPON_AVAILABLE );

	if ( IsCurSchedule(SCHED_RANGE_ATTACK1) )
	{
		// Interrupt any schedule except for manhack flinch
		SetCustomInterruptCondition( COND_PLAYER_PUSHING );
	}

	if ( !IsInAScript() && !IsCurSchedule( SCHED_RELOAD, false ) &&
		 ( ConditionInterruptsCurSchedule( COND_GIVE_WAY ) || IsCurSchedule( SCHED_TALKER_IDLE_SPEAK_WAIT ) ) )
	{
		SetCustomInterruptCondition( COND_CIT_PLAYERHEALREQUEST );
	}

	SetCustomInterruptCondition( COND_RECEIVED_ORDERS );
}


//-----------------------------------------------------------------------------
// Purpose: Draw any debug text overlays
// Output : Current text offset from the top
//-----------------------------------------------------------------------------
int CNPC_Citizen::DrawDebugTextOverlays(void) 
{
	int text_offset = BaseClass::DrawDebugTextOverlays();

#if 0
	if (m_debugOverlays & OVERLAY_TEXT_BIT) 
	{
		// Print state
		char tempstr[512];
		NDebugOverlay::EntityText(entindex(),text_offset,tempstr,0);
		text_offset++;
	}
#endif
	return text_offset;
}

//-----------------------------------------------------------------------------
// Purpose:  This is a generic function (to be implemented by sub-classes) to
//			 handle specific interactions between different types of characters
//			 (For example the barnacle grabbing an NPC)
// Input  :  Constant for the type of interaction
// Output :	 true  - if sub-class has a response for the interaction
//			 false - if sub-class has no response
//-----------------------------------------------------------------------------
bool CNPC_Citizen::HandleInteraction(int interactionType, void *data, CBaseCombatCharacter* sourceEnt)
{
	// TODO:  As citizen gets more complex, we will have to only allow
	//		  these interruptions to happen from certain schedules
	if (interactionType ==	g_interactionScannerInspect)
	{
		if (gpGlobals->curtime > m_fNextInspectTime)
		{
			SetLookTarget(sourceEnt);

			// Don't let anyone else pick me for a couple seconds
			m_fNextInspectTime  = gpGlobals->curtime + 5.0;
			return true;
		}
		return false;
	}
	else if (interactionType ==	g_interactionScannerInspectBegin)
	{
		// Don't inspect me again for a while
		m_fNextInspectTime  = gpGlobals->curtime + CIT_INSPECTED_DELAY_TIME;
		m_nInspectActivity = ACT_CIT_BLINDED;
		SetSchedule(SCHED_CITIZEN_PLAY_INSPECT_ACTIVITY);
		return true;
	}
	else if (interactionType ==	g_interactionScannerInspectHandsUp)
	{
		m_nInspectActivity = ACT_CIT_HANDSUP;
		SetSchedule(SCHED_CITIZEN_PLAY_INSPECT_ACTIVITY);
		return true;
	}
	else if (interactionType ==	g_interactionScannerInspectShowArmband)
	{
		m_nInspectActivity = ACT_CIT_SHOWARMBAND;
		SetSchedule(SCHED_CITIZEN_PLAY_INSPECT_ACTIVITY);
		return true;
	}
	else if (interactionType ==	g_interactionScannerInspectDone)
	{
		SetSchedule(SCHED_IDLE_WANDER);
		return true;
	}
	return BaseClass::HandleInteraction( interactionType, data, sourceEnt );
}

//---------------------------------------------------------
//---------------------------------------------------------
void CNPC_Citizen::Touch( CBaseEntity *pOther )
{
	BaseClass::Touch( pOther );

	// Did the player touch me?
	if ( pOther->IsPlayer() )
	{
		// Ignore if pissed at player
		if ( m_afMemory & bits_MEMORY_PROVOKED )
			return;

		// Stay put during speech, UNLESS I'm fighting
		if ( GetExpresser() && GetExpresser()->IsSpeaking() && m_NPCState != NPC_STATE_COMBAT )
			return;
			
		TestPlayerPushing( pOther );
	}
}

//---------------------------------------------------------
//---------------------------------------------------------
bool CNPC_Citizen::FInAimCone( const Vector &vecSpot )
{
	Vector los = ( vecSpot - GetAbsOrigin() );

	// do this in 2D
	los.z = 0;
	VectorNormalize( los );

	Vector facingDir = BodyDirection2D( );

	float flDot = DotProduct( los, facingDir );

	if ( flDot > 0.866 ) //30 degrees
		return true;

	return false;
}

//-----------------------------------------------------------------------------
// Do not recruit actors being controlled by map logic or forced movement.
//-----------------------------------------------------------------------------
bool CNPC_Citizen::CanJoinPlayerSquad()
{
	return gpGlobals->maxClients == 1 && IsAlive() && IsPlayerAlly() &&
		!HasSpawnFlags( SF_CITIZEN_NOT_COMMANDABLE ) && !IsInAScript() &&
		GetState() != NPC_STATE_SCRIPT && GetState() != NPC_STATE_PRONE &&
		!IsCurSchedule( SCHED_FORCED_GO ) && !IsCurSchedule( SCHED_FORCED_GO_RUN );
}

void CNPC_Citizen::UpdatePlayerSquad()
{
	if ( !npc_citizen_auto_player_squad.GetBool() || gpGlobals->maxClients != 1 ||
		gpGlobals->curtime < m_flNextSquadCheck )
		return;

	m_flNextSquadCheck = gpGlobals->curtime + 2.0f;
	CBasePlayer *player = UTIL_PlayerByIndex( 1 );
	if ( !player || !player->IsAlive() || (player->GetFlags() & FL_NOTARGET) ||
		!CanJoinPlayerSquad() || m_FollowBehavior.GetFollowTarget() ||
		GetCommandGoal() != vec3_invalid || m_ActBusyBehavior.IsRunning() ||
		m_AssaultBehavior.IsRunning() )
		return;

	const bool assigned = CanBeSelected();
	if ( !assigned )
	{
		const Vector delta = player->GetAbsOrigin() - GetAbsOrigin();
		const float distSq = delta.x * delta.x + delta.y * delta.y;
		if ( distSq > (36*12)*(36*12) )
			return;

		int members = 0;
		bool nearSquad = false;
		CAI_BaseNPC **ais = g_AI_Manager.AccessAIs();
		for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
		{
			CAI_BaseNPC *other = ais[i];
			if ( !other->IsAlive() || !other->CanBeSelected() || !FClassnameIs( other, "npc_citizen" ) )
				continue;
			if ( ++members >= 4 )
				return;
			if ( ( other->GetAbsOrigin() - GetAbsOrigin() ).Length2D() < 48*12 )
				nearSquad = true;
		}

		const bool close = distSq < (12*12)*(12*12) && fabsf( delta.z ) < 5*12;
		if ( !HasCondition( COND_SEE_PLAYER ) &&
			( !(close || nearSquad || HasCondition( COND_HEAR_PLAYER )) || !FVisible( player ) ) )
			return;

		// Check reachability without taking over the current navigator goal.
		int flags = bits_BUILD_GROUND | bits_BUILD_GIVEWAY | bits_BUILD_TRIANG;
		if ( CapabilitiesGet() & bits_CAP_MOVE_JUMP )
			flags |= bits_BUILD_JUMP;
		AI_Waypoint_t *route = GetPathfinder()->BuildLocalRoute( GetAbsOrigin(), player->GetAbsOrigin(),
			player, bits_WP_TO_GOAL, NO_NODE, flags, 5*12 );
		if ( !route )
			route = GetPathfinder()->BuildNodeRoute( GetAbsOrigin(), player->GetAbsOrigin(), 5*12, flags );
		if ( !route )
			return;
		// A probe must not reserve jump landing nodes for the next follower.
		GetPathfinder()->UnlockRouteNodes( route );
		DeleteAll( route );

		if ( GetSquad() )
		{
			VacateStrategySlot();
			GetSquad()->RemoveFromSquad( this, false );
		}
		SetSquadName( AllocPooledString( "player_squad" ) );
		InitSquad();
	}

	// Automatic recruitment must not fire the map's explicit order outputs.
	m_FollowBehavior.SetFollowTarget( player );
}

//-----------------------------------------------------------------------------
// Player orders apply to active followers and map-assigned squad members.
//-----------------------------------------------------------------------------
bool CNPC_Citizen::CanBeSelected()
{
	if ( HasSpawnFlags( SF_CITIZEN_NOT_COMMANDABLE ) || IsInAScript() || GetState() == NPC_STATE_SCRIPT )
		return false;

	CBaseEntity *leader = m_FollowBehavior.GetFollowTarget();
	return ( leader && leader->IsPlayer() ) || GetCommandGoal() != vec3_invalid ||
		( m_SquadName != NULL_STRING && !Q_stricmp( STRING( m_SquadName ), "player_squad" ) );
}

bool CNPC_Citizen::ShouldAlwaysThink()
{
	return BaseClass::ShouldAlwaysThink() || CanBeSelected();
}

void CNPC_Citizen::MoveOrder( const Vector &vecDest )
{
	if( m_StandoffBehavior.IsRunning() )
	{
		m_StandoffBehavior.SetStandoffGoalPosition( vecDest );
	}

	// If in assault, cancel and move.
	if( m_AssaultBehavior.HasHitRallyPoint() && !m_AssaultBehavior.HasHitAssaultPoint() )
	{
		m_AssaultBehavior.Disable();
		ClearSchedule();
	}

	if( m_FollowBehavior.GetFollowTarget() )
	{
		m_FollowBehavior.SetFollowTarget( NULL );
	}

	m_OnStationOrder.FireOutput( this, this );
	BaseClass::MoveOrder( vecDest );
	ClearSchedule();
}

//-----------------------------------------------------------------------------
// Purpose: return TRUE if the commander mode should try to give this order
//			to more people. return FALSE otherwise. For instance, we don't
//			try to send all 3 selectedcitizens to pick up the same gun.
//-----------------------------------------------------------------------------
bool CNPC_Citizen::TargetOrder( CBaseEntity *pTarget )
{
	if ( pTarget && pTarget->IsPlayer() )
	{
		if ( m_FollowBehavior.GetFollowTarget() != pTarget || GetCommandGoal() != vec3_invalid )
		{
			ClearCommandGoal();
			m_StandoffBehavior.ClearStandoffGoalPosition();
			m_AssaultBehavior.Disable();
			m_FollowBehavior.SetFollowTarget( pTarget );
			ClearSchedule();
			m_OnFollowOrder.FireOutput( this, this );
		}
		return true;
	}

	// Forget about any move orders
	SetCommandGoal( vec3_invalid );

	if( m_StandoffBehavior.IsRunning() )
	{
		m_StandoffBehavior.ClearStandoffGoalPosition();
	}

// First, try to pick up a weapon.
	CBaseCombatWeapon *pWeapon = dynamic_cast<CBaseCombatWeapon *>( pTarget );
	if( pWeapon && IsSelected() )
	{
		// Player is directing me to retrieve a weapon.

		if( GetActiveWeapon() )
		{
			Weapon_Drop( GetActiveWeapon() );
		}

		SetTarget( pWeapon );
		SetSchedule( SCHED_NEW_WEAPON );
		
		// Return false so this order isn't given to any more people.
		return false;
	}

	CBasePropDoor *pDoor = dynamic_cast<CBasePropDoor *>( pTarget );
	if( pDoor )
	{
		// Target is a door. 
		
		// Interpret as an assault go-code if I'm in assault, even if not selected.
		if( m_AssaultBehavior.HasHitRallyPoint() && !m_AssaultBehavior.HasHitAssaultPoint() )
		{
			// Send whatever cue assault wants.
			m_AssaultBehavior.ReceiveAssaultCue( CUE_COMMANDER );
			return true;
		}

		// Stack up to assault. IF I'm selected.
		// Find a free Rallypoint near the door.
		if( IsSelected() )
		{
			CRallyPoint *pRallyPoint = m_AssaultBehavior.FindBestRallyPointInRadius( pDoor->WorldSpaceCenter(), 256 );

			if( pRallyPoint )
			{
				m_AssaultBehavior.SetParameters( pRallyPoint, CUE_COMMANDER );
			}
			else
			{
				Msg("Can't find rally point near door!\n");
			}
		}

		return true;	
	}

	CAI_BaseNPC *pTargetNpc = pTarget->MyNPCPointer();
	if ( pTargetNpc && IsSelected() )
	{
		CAI_FollowBehavior *pTargetFollow;

		if ( this == pTargetNpc )
		{
			// I'm the target! Toggle follow!
			if( m_FollowBehavior.GetFollowTarget() )
			{
				// Turn follow off!
				Speak( TLK_UNUSE );
				m_FollowBehavior.SetFollowTarget( NULL );
			}
			else
			{
				// Turn follow on!
				m_AssaultBehavior.Disable();

				Speak( TLK_USE );
				m_FollowBehavior.SetFollowTarget( UTIL_PlayerByIndex( 1 ) );
			}
		}
		else if ( pTargetNpc->GetBehavior( &pTargetFollow ) )
		{
			// Target NPC is always called first, so just adopt that guys disposition
			m_FollowBehavior.SetFollowTarget( pTargetFollow->GetFollowTarget() );
		}
	}

	return true;
}

void CNPC_Citizen::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if ( pActivator && pActivator->IsPlayer() )
	{
		m_OnPlayerUse.FireOutput( pActivator, pCaller );
		if ( CanHeal() && ShouldHealTarget( pActivator, true ) )
			SetCondition( COND_CIT_PLAYERHEALREQUEST );
	}
}

//-----------------------------------------------------------------------------
//
// Schedules
//
//-----------------------------------------------------------------------------

AI_BEGIN_CUSTOM_NPC( npc_citizen, CNPC_Citizen )

	DECLARE_TASK(		TASK_CIT_TARGET_POLICE)
	DECLARE_TASK(		TASK_CIT_GET_LOOK_TARGET)
	DECLARE_TASK(		TASK_CIT_FACE_GROUP)
	DECLARE_TASK(		TASK_CIT_PLAY_INSPECT_ACT)
	DECLARE_TASK(		TASK_CIT_DEFER_MANHACKFLINCH)
	DECLARE_TASK(		TASK_CIT_HEAL)
	DECLARE_TASK( TASK_CIT_SIT_ON_TRAIN )
	DECLARE_TASK( TASK_CIT_LEAVE_TRAIN )

	DECLARE_ACTIVITY(	ACT_CIT_HANDSUP)
	DECLARE_ACTIVITY(	ACT_CIT_HANDSDOWN)
	DECLARE_ACTIVITY(	ACT_CIT_HANDSUPIDLE)
	DECLARE_ACTIVITY(	ACT_CIT_BLINDED)
	DECLARE_ACTIVITY(	ACT_CIT_SHOWARMBAND)
	DECLARE_ACTIVITY(	ACT_CIT_COWERFLINCH)
	DECLARE_ACTIVITY(	ACT_CIT_COWERIDLE)
	DECLARE_ACTIVITY(	ACT_CIT_COWERSTAND)
	DECLARE_ACTIVITY(	ACT_CIT_COWER)
	DECLARE_ACTIVITY(	ACT_CIT_IDLEWALL)
	DECLARE_ACTIVITY(	ACT_CIT_LEANONWALL)
	DECLARE_ACTIVITY(	ACT_CIT_LEANOFFWALL)
	DECLARE_ACTIVITY(	ACT_CIT_MANHACKFLINCH)
	DECLARE_ACTIVITY(	ACT_CIT_HEAL)

	DECLARE_CONDITION( COND_CIT_HURTBYMANHACK )
	DECLARE_CONDITION( COND_CIT_PLAYERHEALREQUEST )

	//=========================================================
	// > SCHED_CITIZEN_STAND_LOOK
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_STAND_LOOK,

		"	Tasks"
		"		TASK_STOP_MOVING			0"
		"		TASK_CIT_GET_LOOK_TARGET	0"
		"		TASK_SET_ACTIVITY			ACTIVITY:ACT_IDLE"
		"		TASK_WAIT					4"
		""
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_GIVE_WAY"
	)

	//=========================================================
	// > SCHED_CITIZEN_COWER
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_COWER,

		"	Tasks"
		"		TASK_STOP_MOVING			0"
		"		TASK_SET_ACTIVITY			ACTIVITY:ACT_CIT_COWERIDLE"
		"		TASK_WAIT					5"
		"		TASK_SET_ACTIVITY			ACTIVITY:ACT_CIT_HANDSUPIDLE"
		"		TASK_WAIT					5"
		""
		"	Interrupts"
	)

	//=========================================================
	// > SCHED_CITIZEN_PLAY_INSPECT_ACTIVITY
	//
	// Face target and play m_nInspectActivity
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_PLAY_INSPECT_ACTIVITY,

		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_TARGET				0"
		"		TASK_CIT_PLAY_INSPECT_ACT		0"
		"		TASK_WAIT						5"
		""
		"	Interrupts"
	)

	//=========================================================
	// > SCHED_CITIZEN_FLIP_OFF
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_FLIP_OFF,

		"	Tasks"
		"		TASK_STOP_MOVING					0"
		"		TASK_CIT_TARGET_POLICE				0"
		"		TASK_FACE_TARGET					0"
		// UNDONE: Disabled - removed hand-to-hand combat
		//"		TASK_PLAY_SEQUENCE_FACE_TARGET		ACTIVITY:ACT_HH_CLUBHEAD_BLOCK "
		"		TASK_SET_ACTIVITY					ACTIVITY:ACT_IDLE"
		"		TASK_WAIT							1"
		""
		"	Interrupts"
	)

	//=========================================================
	// > SCHED_CITIZEN_NAP
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_NAP,

		"	Tasks"
		"		TASK_FIND_LOCK_HINTNODE		0"
		"		TASK_GET_PATH_TO_HINTNODE	0"
		"		TASK_FACE_PATH				0"
		"		TASK_WALK_PATH				0"
		"		TASK_WAIT_FOR_MOVEMENT		0"
		"		TASK_FACE_HINTNODE			0"
		"		TASK_SET_ACTIVITY			ACTIVITY:ACT_CIT_IDLEWALL"
		"		TASK_WAIT					30"
		"		TASK_SET_ACTIVITY			ACTIVITY:ACT_IDLE"
		""
		"	Interrupts"
	)

	//=========================================================
	// > SCHED_CITIZEN_MANHACKFLINCH
	//=========================================================
	DEFINE_SCHEDULE 
	(
		SCHED_CITIZEN_MANHACKFLINCH,

		"	Tasks"
		"		TASK_PLAY_SEQUENCE					ACTIVITY:ACT_CIT_MANHACKFLINCH"
		""
		"	Interrupts"
	)

	//=========================================================
	// > TakeCoverFromBestSound
	//
	//			hide from the loudest sound source
	//=========================================================
	DEFINE_SCHEDULE
	(
		SCHED_CITIZEN_TAKE_COVER_FROM_BEST_SOUND,

		"	Tasks"
		"		 TASK_SET_FAIL_SCHEDULE				SCHEDULE:SCHED_FLEE_FROM_BEST_SOUND"
		"		 TASK_STOP_MOVING					0"
		"		 TASK_SET_TOLERANCE_DISTANCE		24"
		"		 TASK_FIND_COVER_FROM_BEST_SOUND	0"
		"		 TASK_RUN_PATH_TIMED				1.5"
		"		 TASK_TURN_LEFT						179"
		"		 TASK_SET_ACTIVITY					ACTIVITY:ACT_IDLE"	// Translated to cover
		""
		"	Interrupts"
		"		COND_NEW_ENEMY"
	)


	//=========================================================
	//
	//=========================================================
	DEFINE_SCHEDULE
	(
		SCHED_CITIZEN_FLEE_FROM_BEST_SOUND,

		"	Tasks"
		"		 TASK_MOVE_AWAY_PATH				600"
		"		 TASK_RUN_PATH_TIMED				1.5"
		"		 TASK_STOP_MOVING					0"
		"		 TASK_TURN_LEFT						179"
		""
		"	Interrupts"
		"		COND_NEW_ENEMY"
	)

	//=========================================================
	// > SCHED_SCI_HEAL
	//=========================================================
	DEFINE_SCHEDULE
	(
		SCHED_CITIZEN_HEAL,

		"	Tasks"
		"		TASK_GET_PATH_TO_TARGET				0"
		"		TASK_MOVE_TO_TARGET_RANGE			50"
		"		TASK_STOP_MOVING					0"
		"		TASK_FACE_IDEAL						0"
//		"		TASK_SAY_HEAL						0"
//		"		TASK_PLAY_SEQUENCE_FACE_TARGET		ACTIVITY:ACT_ARM"
		"		TASK_CIT_HEAL							0"
//		"		TASK_PLAY_SEQUENCE_FACE_TARGET		ACTIVITY:ACT_DISARM"
		"	"
		"	Interrupts"
	)

	//=========================================================
	DEFINE_SCHEDULE
	(
		SCHED_CITIZEN_FAIL_TAKE_COVER_TURRET,

		"	Tasks"
		"		 TASK_STOP_MOVING					0"
		"		 TASK_MOVE_AWAY_PATH				600"
		"		 TASK_RUN_PATH_WITHIN_DIST			100"
		"		 TASK_STOP_MOVING					0"
		"		 TASK_TURN_LEFT						179"
		""
		"	Interrupts"
		"		COND_NEW_ENEMY"
	)

	DEFINE_SCHEDULE
	(
		SCHED_CITIZEN_SIT_ON_TRAIN,
		" Tasks"
		" TASK_CIT_SIT_ON_TRAIN 0"
		" TASK_WAIT_RANDOM 1"
		" TASK_CIT_LEAVE_TRAIN 0"
		" Interrupts"
	)

AI_END_CUSTOM_NPC()
