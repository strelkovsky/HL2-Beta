//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "c_basehelicopter.h"
#include "proxyentity.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "KeyValues.h"


IMPLEMENT_CLIENTCLASS_DT( C_BaseHelicopter, DT_BaseHelicopter, CBaseHelicopter )
	RecvPropTime( RECVINFO( m_flStartupTime ) ),
END_RECV_TABLE()


C_BaseHelicopter::C_BaseHelicopter()
{
}



// Based on SE2007: blend the rotor blur in over two seconds after startup.
class CHeliBladeMaterialProxy : public CEntityMaterialProxy
{
public:
	CHeliBladeMaterialProxy() : m_AlphaVar( NULL ), m_bFadeOut( false ) {}
	virtual bool Init( IMaterial *pMaterial, KeyValues *pKeyValues )
	{
		bool foundVar;
		m_AlphaVar = pMaterial->FindVar( "$alpha", &foundVar, false );
		m_bFadeOut = pKeyValues->GetInt( "$fadeout", 0 ) != 0;
		return foundVar;
	}
	virtual void OnBind( C_BaseEntity *pEntity )
	{
		if ( !m_AlphaVar )
			return;
		C_BaseHelicopter *pHeli = dynamic_cast<C_BaseHelicopter *>( pEntity );
		float alpha = 1.0f;
		if ( pHeli )
		{
			alpha = clamp( ( gpGlobals->curtime - pHeli->StartupTime() ) / 2.0f, 0.0f, 1.0f );
			if ( m_bFadeOut )
				alpha = 1.0f - alpha;
		}
		m_AlphaVar->SetFloatValue( alpha );
	}
private:
	IMaterialVar *m_AlphaVar;
	bool m_bFadeOut;
};

EXPOSE_INTERFACE( CHeliBladeMaterialProxy, IMaterialProxy, "HeliBlade" IMATERIAL_PROXY_INTERFACE_VERSION );
