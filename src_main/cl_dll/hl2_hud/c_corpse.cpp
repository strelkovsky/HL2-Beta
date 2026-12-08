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
	if ( m_nReferencePlayer <= 0 || m_nReferencePlayer > engine->GetMaxClients() || !m_bReadyToDraw )
		return 0;
	C_BasePlayer *player = dynamic_cast<C_BasePlayer *>( cl_entitylist->GetEnt( m_nReferencePlayer ) );
	if ( !player ) return 0;
	studiohdr_t *legacyHeader = NULL;
	if ( !ResolveClientStudioHeader( GetModel(), modelinfo, g_pClientMdl44ModelInfo, legacyHeader ) )
		return 0;
	return C_BaseAnimating::InternalDrawModel( flags );
}

