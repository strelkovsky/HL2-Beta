//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CEnvStarfield : public CBaseEntity
{
	DECLARE_CLASS( CEnvStarfield, CBaseEntity );
public:
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

	virtual void Precache();
	virtual void Spawn( void );
	virtual bool ShouldTransmit( const edict_t *, const void *, int ) { return true; }

	// Inputs
	void InputTurnOn( inputdata_t &inputdata );
	void InputTurnOff( inputdata_t &inputdata );
	void InputSetDensity( inputdata_t &inputdata );

private:
	CNetworkVar( bool, m_bOn );
	CNetworkVar( float, m_flDensity );
};

BEGIN_DATADESC( CEnvStarfield )
	DEFINE_FIELD( CEnvStarfield, m_bOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( CEnvStarfield, m_flDensity, FIELD_FLOAT ),

	DEFINE_INPUTFUNC( CEnvStarfield, FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( CEnvStarfield, FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_INPUTFUNC( CEnvStarfield, FIELD_FLOAT, "SetDensity", InputSetDensity ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CEnvStarfield, DT_EnvStarfield )
	SendPropInt( SENDINFO(m_bOn), 1, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO(m_flDensity), 0, SPROP_NOSCALE),
END_SEND_TABLE()

LINK_ENTITY_TO_CLASS( env_starfield, CEnvStarfield );

void CEnvStarfield::Spawn()
{
	BaseClass::Spawn();

	m_flDensity = 1.0;
	m_bOn = false;

	Precache();
}

void CEnvStarfield::Precache()
{
	BaseClass::Precache();

	PrecacheMaterial( "effects/spark_noz" );
}

void CEnvStarfield::InputTurnOn( inputdata_t &inputdata )
{
	m_bOn = true;
}

void CEnvStarfield::InputTurnOff( inputdata_t &inputdata )
{
	m_bOn = false;
}

void CEnvStarfield::InputSetDensity( inputdata_t &inputdata )
{
	m_flDensity = clamp( inputdata.value.Float(), 0.0f, 256.0f );
}
