// Server-side material frame control, adapted from SE2007.
#include "cbase.h"
#include "material_modify_modes.h"

class CMaterialModifyControl : public CBaseEntity
{
public:
	DECLARE_CLASS( CMaterialModifyControl, CBaseEntity );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

	CMaterialModifyControl();
	void Spawn();
	void OnRestore();
	bool KeyValue( const char *name, const char *value );
	bool ShouldTransmit( const edict_t *recipient, const void *pvs, int clientArea );
	int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	void InputSetMaterialVar( inputdata_t &input );
	void InputSetMaterialVarToCurrentTime( inputdata_t &input );
	void InputStartFloatLerp( inputdata_t &input );
	void InputStartAnimSequence( inputdata_t &input );

private:
	CNetworkString( m_szMaterialName, 255 );
	CNetworkString( m_szMaterialVar, 255 );
	CNetworkString( m_szMaterialVarValue, 255 );
	CNetworkVar( int, m_nModifyMode );
	CNetworkVar( float, m_flStartValue );
	CNetworkVar( float, m_flEndValue );
	CNetworkVar( float, m_flDuration );
	CNetworkVar( float, m_flStartTime );
	CNetworkVar( int, m_iFrameStart );
	CNetworkVar( int, m_iFrameEnd );
	CNetworkVar( float, m_flFrameRate );
	CNetworkVar( bool, m_bWrap );
};

LINK_ENTITY_TO_CLASS( material_modify_control, CMaterialModifyControl );

BEGIN_DATADESC( CMaterialModifyControl )
	DEFINE_ARRAY( CMaterialModifyControl, m_szMaterialName, FIELD_CHARACTER, 255 ),
	DEFINE_ARRAY( CMaterialModifyControl, m_szMaterialVar, FIELD_CHARACTER, 255 ),
	DEFINE_ARRAY( CMaterialModifyControl, m_szMaterialVarValue, FIELD_CHARACTER, 255 ),
	DEFINE_FIELD( CMaterialModifyControl, m_nModifyMode, FIELD_INTEGER ),
	DEFINE_FIELD( CMaterialModifyControl, m_flStartValue, FIELD_FLOAT ),
	DEFINE_FIELD( CMaterialModifyControl, m_flEndValue, FIELD_FLOAT ),
	DEFINE_FIELD( CMaterialModifyControl, m_flDuration, FIELD_FLOAT ),
	DEFINE_FIELD( CMaterialModifyControl, m_flStartTime, FIELD_TIME ),
	DEFINE_FIELD( CMaterialModifyControl, m_iFrameStart, FIELD_INTEGER ),
	DEFINE_FIELD( CMaterialModifyControl, m_iFrameEnd, FIELD_INTEGER ),
	DEFINE_FIELD( CMaterialModifyControl, m_flFrameRate, FIELD_FLOAT ),
	DEFINE_FIELD( CMaterialModifyControl, m_bWrap, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CMaterialModifyControl, FIELD_STRING, "SetMaterialVar", InputSetMaterialVar ),
	DEFINE_INPUTFUNC( CMaterialModifyControl, FIELD_VOID, "SetMaterialVarToCurrentTime", InputSetMaterialVarToCurrentTime ),
	DEFINE_INPUTFUNC( CMaterialModifyControl, FIELD_STRING, "StartFloatLerp", InputStartFloatLerp ),
	DEFINE_INPUTFUNC( CMaterialModifyControl, FIELD_STRING, "StartAnimSequence", InputStartAnimSequence ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CMaterialModifyControl, DT_MaterialModifyControl )
	SendPropString( SENDINFO( m_szMaterialName ) ),
	SendPropString( SENDINFO( m_szMaterialVar ) ),
	SendPropString( SENDINFO( m_szMaterialVarValue ) ),
	SendPropInt( SENDINFO( m_nModifyMode ), 2, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO( m_flStartValue ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flEndValue ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flDuration ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flStartTime ), 0, SPROP_NOSCALE ),
	SendPropInt( SENDINFO( m_iFrameStart ), 32 ),
	SendPropInt( SENDINFO( m_iFrameEnd ), 32 ),
	SendPropFloat( SENDINFO( m_flFrameRate ), 0, SPROP_NOSCALE ),
	SendPropInt( SENDINFO( m_bWrap ), 1, SPROP_UNSIGNED ),
END_SEND_TABLE()

CMaterialModifyControl::CMaterialModifyControl()
{
	m_szMaterialName.GetForModify()[0] = 0;
	m_szMaterialVar.GetForModify()[0] = 0;
	m_szMaterialVarValue.GetForModify()[0] = 0;
	m_nModifyMode = MATERIAL_MODIFY_NONE;
	m_flStartValue = m_flEndValue = m_flDuration = m_flStartTime = 0.0f;
	m_iFrameStart = 0;
	m_iFrameEnd = -1;
	m_flFrameRate = 0.0f;
	m_bWrap = false;
}

void CMaterialModifyControl::Spawn()
{
	BaseClass::Spawn();
	SetSolid( SOLID_NONE );
}

void CMaterialModifyControl::OnRestore()
{
	BaseClass::OnRestore();
	// Saves written before modify modes were added only contain the value.
	if ( m_nModifyMode == MATERIAL_MODIFY_NONE && m_szMaterialVarValue.Get()[0] )
		m_nModifyMode = MATERIAL_MODIFY_SETVAR;
}

bool CMaterialModifyControl::KeyValue( const char *name, const char *value )
{
	if ( !Q_stricmp( name, "materialName" ) )
	{
		Q_strncpy( m_szMaterialName.GetForModify(), value, 255 );
		return true;
	}
	if ( !Q_stricmp( name, "materialVar" ) )
	{
		Q_strncpy( m_szMaterialVar.GetForModify(), value, 255 );
		return true;
	}
	return BaseClass::KeyValue( name, value );
}

bool CMaterialModifyControl::ShouldTransmit( const edict_t *recipient, const void *pvs, int clientArea )
{
	CBaseEntity *parent = GetMoveParent();
	return parent && parent->ShouldTransmit( recipient, pvs, clientArea );
}

void CMaterialModifyControl::InputSetMaterialVar( inputdata_t &input )
{
	Q_strncpy( m_szMaterialVarValue.GetForModify(), input.value.String(), 255 );
	m_nModifyMode = MATERIAL_MODIFY_SETVAR;
}

void CMaterialModifyControl::InputSetMaterialVarToCurrentTime( inputdata_t &input )
{
	Q_snprintf( m_szMaterialVarValue.GetForModify(), 255, "%f", gpGlobals->curtime );
	m_nModifyMode = MATERIAL_MODIFY_SETVAR;
}

void CMaterialModifyControl::InputStartFloatLerp( inputdata_t &input )
{
	float start, end, duration;
	int loop;
	if ( sscanf( input.value.String(), "%f %f %f %d", &start, &end, &duration, &loop ) != 4 ||
		 !IsFinite( start ) || !IsFinite( end ) || !IsFinite( duration ) )
	{
		Warning( "%s (%s): StartFloatLerp expects <start> <end> <duration> <loop>\n", GetClassname(), GetDebugName() );
		return;
	}
	// SE2007 parses the loop argument but does not implement looping.
	m_flStartValue = start;
	m_flEndValue = end;
	m_flDuration = duration;
	m_flStartTime = gpGlobals->curtime;
	m_nModifyMode = MATERIAL_MODIFY_FLOAT_LERP;
}

void CMaterialModifyControl::InputStartAnimSequence( inputdata_t &input )
{
	int first, last, loop;
	float rate;
	if ( sscanf( input.value.String(), "%d %d %f %d", &first, &last, &rate, &loop ) != 4 ||
		 first < 0 || last < -1 || ( last != -1 && last < first ) || !IsFinite( rate ) || rate < 0.0f )
	{
		Warning( "%s (%s): StartAnimSequence expects <first> <last or -1> <rate> <loop>\n", GetClassname(), GetDebugName() );
		return;
	}
	m_iFrameStart = first;
	m_iFrameEnd = last;
	m_flFrameRate = rate;
	m_bWrap = loop != 0;
	m_flStartTime = gpGlobals->curtime;
	m_nModifyMode = MATERIAL_MODIFY_ANIMATION;
}
