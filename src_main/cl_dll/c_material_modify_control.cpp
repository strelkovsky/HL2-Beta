// Client-side material frame control, adapted from SE2007.
#include "cbase.h"
#include "ProxyEntity.h"
#include "material_modify_modes.h"
#include "materialsystem/IMaterial.h"
#include "materialsystem/IMaterialVar.h"
#include <ctype.h>

class C_MaterialModifyControl : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_MaterialModifyControl, C_BaseEntity );
	DECLARE_CLIENTCLASS();
	bool ShouldDraw() { return false; }

	char m_szMaterialName[255];
	char m_szMaterialVar[255];
	char m_szMaterialVarValue[255];
	int m_nModifyMode;
	float m_flStartValue;
	float m_flEndValue;
	float m_flDuration;
	float m_flStartTime;
};

IMPLEMENT_CLIENTCLASS_DT( C_MaterialModifyControl, DT_MaterialModifyControl, CMaterialModifyControl )
	RecvPropString( RECVINFO( m_szMaterialName ) ),
	RecvPropString( RECVINFO( m_szMaterialVar ) ),
	RecvPropString( RECVINFO( m_szMaterialVarValue ) ),
	RecvPropInt( RECVINFO( m_nModifyMode ) ),
	RecvPropFloat( RECVINFO( m_flStartValue ) ),
	RecvPropFloat( RECVINFO( m_flEndValue ) ),
	RecvPropFloat( RECVINFO( m_flDuration ) ),
	RecvPropFloat( RECVINFO( m_flStartTime ) ),
END_RECV_TABLE()

// Match the scalar and vector value forms accepted by SE2007 material vars.
static void SetMaterialControlValue( IMaterialVar *var, const char *value )
{
	while ( isspace( (unsigned char)*value ) ) ++value;
	if ( *value == '[' || *value == '{' )
	{
		const bool color = *value++ == '{';
		float components[4] = { 0, 0, 0, 0 };
		int count = 0;
		while ( count < 4 )
		{
			while ( isspace( (unsigned char)*value ) ) ++value;
			if ( !*value || *value == ']' || *value == '}' ) break;
			char *end = NULL;
			components[count] = (float)strtod( value, &end );
			if ( end == value ) return;
			if ( color ) components[count] *= 1.0f / 255.0f;
			++count;
			value = end;
		}
		if ( count >= 2 ) var->SetVecValue( components, count );
		return;
	}

	char *end = NULL;
	long integer = strtol( value, &end, 10 );
	while ( end && isspace( (unsigned char)*end ) ) ++end;
	if ( end && end != value && !*end )
	{
		var->SetIntValue( (int)integer );
		return;
	}
	double number = strtod( value, &end );
	while ( end && isspace( (unsigned char)*end ) ) ++end;
	if ( end && end != value && !*end ) var->SetFloatValue( (float)number );
	else var->SetStringValue( value );
}

class CMaterialModifyProxy : public CEntityMaterialProxy
{
public:
	bool Init( IMaterial *material, KeyValues *keys ) { m_pMaterial = material; return true; }

protected:
	void OnBind( C_BaseEntity *entity )
	{
		for ( C_BaseEntity *child = entity->FirstMoveChild(); child; child = child->NextMovePeer() )
		{
			C_MaterialModifyControl *control = dynamic_cast<C_MaterialModifyControl *>( child );
			if ( !control || Q_stricmp( control->m_szMaterialName, m_pMaterial->GetName() ) ||
				 !control->m_szMaterialVar[0] )
				continue;

			bool found = false;
			IMaterialVar *var = m_pMaterial->FindVar( control->m_szMaterialVar, &found, false );
			if ( !found ) continue;
			if ( control->m_nModifyMode == MATERIAL_MODIFY_SETVAR && control->m_szMaterialVarValue[0] )
				SetMaterialControlValue( var, control->m_szMaterialVarValue );
			else if ( control->m_nModifyMode == MATERIAL_MODIFY_FLOAT_LERP )
			{
				const float t = control->m_flDuration > 0.0f ?
					clamp( ( gpGlobals->curtime - control->m_flStartTime ) / control->m_flDuration, 0.0f, 1.0f ) : 1.0f;
				var->SetFloatValue( control->m_flStartValue + ( control->m_flEndValue - control->m_flStartValue ) * t );
			}
		}
	}

private:
	IMaterial *m_pMaterial;
};

EXPOSE_INTERFACE( CMaterialModifyProxy, IMaterialProxy, "MaterialModify" IMATERIAL_PROXY_INTERFACE_VERSION );
