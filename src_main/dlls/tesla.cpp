//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
//=============================================================================//

#include "cbase.h"
#include "recipientfilter.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CTesla : public CBaseEntity
{
public:
	DECLARE_CLASS( CTesla, CBaseEntity );
	DECLARE_DATADESC();
	DECLARE_SERVERCLASS();

	CTesla();

	virtual void Spawn();
	virtual bool ShouldTransmit( const edict_t *, const void *, int ) { return true; }
	virtual void Activate();
	virtual void Precache();

	void InputTurnOn( inputdata_t &inputdata );
	void InputTurnOff( inputdata_t &inputdata );
	void InputDoSpark( inputdata_t &inputdata );

	void DoSpark();
	void ShootArcThink();

	void SetupForNextArc();
	CBaseEntity* GetSourceEntity();

public:

	// Tesla parameters.
	string_t m_SourceEntityName;	// Which entity the arcs come from.
	string_t m_SoundName;			// What sound to play when arcing.

	color32 m_Color;
	int m_NumBeams[2];		// Number of beams per spark.

	float m_flRadius;		// Radius it looks for surfaces to arc to.

	float m_flThickness[2];		// Beam thickness.
	float m_flTimeVisible[2];	// How long each beam stays around (min/max).
	float m_flArcInterval[2];	// Time between args (min/max).

	bool m_bOn;

	string_t m_iszSpriteName;
	CNetworkVar( int, m_sprite );
};

LINK_ENTITY_TO_CLASS( point_tesla, CTesla );

BEGIN_DATADESC( CTesla )

	DEFINE_KEYFIELD( CTesla, m_SourceEntityName,FIELD_STRING,	"m_SourceEntityName" ),
	DEFINE_KEYFIELD( CTesla, m_SoundName,		FIELD_STRING,	"m_SoundName" ),
	DEFINE_KEYFIELD( CTesla, m_iszSpriteName,	FIELD_STRING,	"texture" ),

	DEFINE_KEYFIELD( CTesla, m_Color,			FIELD_COLOR32,	"m_Color" ),
	DEFINE_KEYFIELD( CTesla, m_flRadius,		FIELD_FLOAT,	"m_flRadius" ),

	//DEFINE_ARRAY( m_flThickness, FIELD_FLOAT, 2 ),
	DEFINE_KEYFIELD( CTesla, m_flThickness[0],	FIELD_FLOAT,	"thick_min" ),
	DEFINE_KEYFIELD( CTesla, m_flThickness[1],	FIELD_FLOAT,	"thick_max" ),

	//DEFINE_ARRAY( m_flTimeVisible, FIELD_FLOAT, 2 ),
	DEFINE_KEYFIELD( CTesla, m_flTimeVisible[0],FIELD_FLOAT,	"lifetime_min" ),
	DEFINE_KEYFIELD( CTesla, m_flTimeVisible[1],FIELD_FLOAT,	"lifetime_max" ),

	//DEFINE_ARRAY( m_flArcInterval, FIELD_FLOAT, 2 ),
	DEFINE_KEYFIELD( CTesla, m_flArcInterval[0],FIELD_FLOAT,	"interval_min" ),
	DEFINE_KEYFIELD( CTesla, m_flArcInterval[1],FIELD_FLOAT,	"interval_max" ),

	//DEFINE_ARRAY( m_NumBeams, FIELD_INTEGER, 2 ),
	DEFINE_KEYFIELD( CTesla, m_NumBeams[0],		FIELD_INTEGER,	"beamcount_min" ),
	DEFINE_KEYFIELD( CTesla, m_NumBeams[1],		FIELD_INTEGER,	"beamcount_max" ),

	DEFINE_KEYFIELD( CTesla, m_bOn,				FIELD_BOOLEAN,	"m_bOn" ),

	DEFINE_INPUTFUNC( CTesla, FIELD_VOID, "TurnOn",  InputTurnOn ),
	DEFINE_INPUTFUNC( CTesla, FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_INPUTFUNC( CTesla, FIELD_VOID, "DoSpark", InputDoSpark ),

	DEFINE_THINKFUNC( CTesla, ShootArcThink )

END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CTesla, DT_Tesla )
	SendPropInt( SENDINFO( m_sprite ), 16, SPROP_UNSIGNED ),
END_SEND_TABLE()

CTesla::CTesla()
{
	m_SourceEntityName = NULL_STRING;
	m_SoundName = NULL_STRING;
	m_iszSpriteName = NULL_STRING;
	m_NumBeams[0] = m_NumBeams[1] = 6;
	m_flRadius = 200;
	m_flThickness[0] = m_flThickness[1] = 5;
	m_flTimeVisible[0] = 0.3;
	m_flTimeVisible[1] = 0.55;
	m_flArcInterval[0] = m_flArcInterval[1] = 0.5;

	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
}

void CTesla::Spawn()
{
	if ( m_iszSpriteName == NULL_STRING )
	{
		m_iszSpriteName = AllocPooledString("sprites/physbeam.vmt");
	}

	Precache();
	BaseClass::Spawn();
}

void CTesla::Activate()
{
	BaseClass::Activate();

	SetThink( &CTesla::ShootArcThink );
	SetupForNextArc();
}

void CTesla::Precache()
{
	const char *name = STRING( m_iszSpriteName );
	if ( !Q_strnicmp( name, "materials/", 10 ) )
		name += 10;
	m_sprite = engine->PrecacheModel( name );
	BaseClass::Precache();

	if ( m_SoundName != NULL_STRING )
		PrecacheScriptSound( STRING( m_SoundName ) );
}

void CTesla::SetupForNextArc()
{
	if (m_bOn)
	{
		float flTimeToNext = random->RandomFloat( m_flArcInterval[0], m_flArcInterval[1] );
		SetNextThink( gpGlobals->curtime + flTimeToNext );
	}
	else
	{
		SetNextThink( -1 );
	}
}

CBaseEntity* CTesla::GetSourceEntity()
{
	if ( m_SourceEntityName != NULL_STRING )
	{
		CBaseEntity *pRet = gEntList.FindEntityByName( NULL, m_SourceEntityName, NULL );
		if ( pRet )
			return pRet;
	}

	return this;
}

void CTesla::ShootArcThink()
{
	DoSpark();
	SetupForNextArc();
}

void CTesla::DoSpark()
{
	// Shoot out an arc.
	if ( m_SoundName != NULL_STRING )
		EmitSound( STRING( m_SoundName ) );
	CEntityMessageFilter filter( this, "Tesla" );
	MessageBegin( filter, 0 );

		CBaseEntity *pEnt = GetSourceEntity();

		WRITE_VEC3COORD( pEnt->GetAbsOrigin() );
		WRITE_SHORT( pEnt->entindex() );
		WRITE_FLOAT( m_flRadius );
		WRITE_BYTE( m_Color.r );
		WRITE_BYTE( m_Color.g );
		WRITE_BYTE( m_Color.b );
		WRITE_BYTE( m_Color.a );
		WRITE_BYTE( clamp( random->RandomInt( m_NumBeams[0], m_NumBeams[1] ), 0, 127 ) );
		WRITE_FLOAT( random->RandomFloat( m_flThickness[0], m_flThickness[1] ) );
		WRITE_FLOAT( random->RandomFloat( m_flTimeVisible[0], m_flTimeVisible[1] ) );

	MessageEnd();
}

void CTesla::InputDoSpark( inputdata_t &inputdata )
{
	DoSpark();
}

void CTesla::InputTurnOn( inputdata_t &inputdata )
{
	m_bOn = true;
	SetupForNextArc();
}

void CTesla::InputTurnOff( inputdata_t &inputdata )
{
	m_bOn = false;
	SetupForNextArc();
}
