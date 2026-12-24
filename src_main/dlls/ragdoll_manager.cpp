// Orange Box game_ragdoll_manager. Here a client ragdoll keeps its server
// entity, so expire the oldest server handles and let the existing fade
// path release their client physics. Server-side puzzle props are excluded.
#include "cbase.h"
#include "saverestore_utlvector.h"

class CRagdollManager : public CPointEntity
{
	DECLARE_CLASS( CRagdollManager, CPointEntity );
	DECLARE_DATADESC();
public:
	CRagdollManager() : m_maxCount( -1 ), m_maxCountDX8( -1 ) {}

	void Add( CBaseAnimating *body )
	{
		for ( int i = m_bodies.Count() - 1; i >= 0; --i )
			if ( !m_bodies[i] || m_bodies[i] == body )
				m_bodies.Remove( i );
		m_bodies.AddToTail( body );
		Trim();
	}

private:
	void Trim()
	{
		const ConVar *dx = cvar->FindVar( "mat_dxlevel" );
		const int limit = ( dx && dx->GetInt() > 0 && dx->GetInt() < 90 && m_maxCountDX8 >= 0 )
			? m_maxCountDX8 : m_maxCount;
		while ( limit >= 0 && m_bodies.Count() > limit )
		{
			CBaseAnimating *body = m_bodies[0].Get();
			m_bodies.Remove( 0 );
			if ( body && body->IsRagdoll() && !body->IsMarkedForDeletion() )
				body->SUB_StartFadeOut();
		}
	}
	void SetLimit( inputdata_t &data ) { m_maxCount = data.value.Int(); Trim(); }
	void SetLimitDX8( inputdata_t &data ) { m_maxCountDX8 = data.value.Int(); Trim(); }

	int m_maxCount, m_maxCountDX8;
	CUtlVector< CHandle<CBaseAnimating> > m_bodies;
};
LINK_ENTITY_TO_CLASS( game_ragdoll_manager, CRagdollManager );
BEGIN_DATADESC( CRagdollManager )
	DEFINE_KEYFIELD( CRagdollManager, m_maxCount, FIELD_INTEGER, "MaxRagdollCount" ),
	DEFINE_KEYFIELD( CRagdollManager, m_maxCountDX8, FIELD_INTEGER, "MaxRagdollCountDX8" ),
	DEFINE_INPUTFUNC( CRagdollManager, FIELD_INTEGER, "SetMaxRagdollCount", SetLimit ),
	DEFINE_INPUTFUNC( CRagdollManager, FIELD_INTEGER, "SetMaxRagdollCountDX8", SetLimitDX8 ),
	DEFINE_UTLVECTOR( CRagdollManager, m_bodies, FIELD_EHANDLE ),
END_DATADESC()

void TrackClientRagdoll( CBaseAnimating *body )
{
	CRagdollManager *manager = static_cast<CRagdollManager *>(
		gEntList.FindEntityByClassname( NULL, "game_ragdoll_manager" ) );
	if ( manager )
		manager->Add( body );
}
