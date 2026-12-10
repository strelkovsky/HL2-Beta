// Client-side material frame control, adapted from SE2007.
#include "cbase.h"
#include "ProxyEntity.h"
#include "materialsystem/IMaterial.h"
#include "materialsystem/IMaterialVar.h"

class C_MaterialModifyControl : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_MaterialModifyControl, C_BaseEntity );
	DECLARE_CLIENTCLASS();
	bool ShouldDraw() { return false; }

	char m_szMaterialName[255];
	char m_szMaterialVar[255];
	char m_szMaterialVarValue[255];
};

IMPLEMENT_CLIENTCLASS_DT( C_MaterialModifyControl, DT_MaterialModifyControl, CMaterialModifyControl )
	RecvPropString( RECVINFO( m_szMaterialName ) ),
	RecvPropString( RECVINFO( m_szMaterialVar ) ),
	RecvPropString( RECVINFO( m_szMaterialVarValue ) ),
END_RECV_TABLE()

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
				 Q_stricmp( control->m_szMaterialVar, "$frame" ) || !control->m_szMaterialVarValue[0] )
				continue;

			bool found = false;
			IMaterialVar *frame = m_pMaterial->FindVar( control->m_szMaterialVar, &found, false );
			if ( found )
				frame->SetIntValue( atoi( control->m_szMaterialVarValue ) );
		}
	}

private:
	IMaterial *m_pMaterial;
};

EXPOSE_INTERFACE( CMaterialModifyProxy, IMaterialProxy, "MaterialModify" IMATERIAL_PROXY_INTERFACE_VERSION );
