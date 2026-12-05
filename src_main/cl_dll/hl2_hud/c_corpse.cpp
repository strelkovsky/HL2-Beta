//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Implements C_Corpse
//
// $NoKeywords: $
//=============================================================================
#include "cbase.h"
#include "c_corpse.h"
#include "client_studio_header.h"

extern IMdl44ModelInfo *g_pClientMdl44ModelInfo;

IMPLEMENT_CLIENTCLASS_DT(C_Corpse, DT_Corpse, CCorpse)
	RecvPropInt(RECVINFO(m_nReferencePlayer))
END_RECV_TABLE()




C_Corpse::C_Corpse()
{
	m_nReferencePlayer = 0;
}


int C_Corpse::DrawModel( int flags )
{
	int drawn = 0;
	if ( m_nReferencePlayer <= 0 || 
		 m_nReferencePlayer > engine->GetMaxClients() )
	{
		return drawn;
	};

	if ( !m_bReadyToDraw )
		return 0;

	// get copy of player
	C_BasePlayer *player = dynamic_cast< C_BasePlayer *>( cl_entitylist->GetEnt( m_nReferencePlayer ) );
	if ( player )
	{
		studiohdr_t *legacyHeader = NULL;
		if ( ResolveClientStudioHeader( GetModel(), modelinfo, g_pClientMdl44ModelInfo, legacyHeader ) )
			return C_BaseAnimating::InternalDrawModel( flags );
		if ( !legacyHeader )
			return 0;

		Vector zero;
		zero.Init();

		drawn = modelrender->DrawModel( 
			flags, 
			this,
			MODEL_INSTANCE_INVALID,
			m_nReferencePlayer, 
			GetModel(),
			GetAbsOrigin(),
			GetAbsAngles(),
			GetSequence(),
			m_nSkin,
			m_nBody,
			m_nHitboxSet );
	}

	return drawn;
}

