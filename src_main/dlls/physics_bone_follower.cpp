#include "cbase.h"
#include "bone_setup.h"
#include "physics_bone_follower.h"
#include "vcollide_parse.h"
#include "imdl44modelinfo.h"

extern IMdl44ModelInfo *g_pServerMdl44ModelInfo;

#define VISUALIZE_FOLLOWERS 1
//#define VISUALIZE_FOLLOWERS_BOUNDINGBOX 1

//================================================================================================================
// BONE FOLLOWER MANAGER
//================================================================================================================
CBoneFollowerManager::CBoneFollowerManager( void )
{
	m_hOuter = NULL;
	m_iNumBones = 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pEntity - 
//			iNumBones - 
//			**pFollowerBoneNames - 
//-----------------------------------------------------------------------------
void CBoneFollowerManager::InitBoneFollowers( CBaseEntity *pEntity, int iNumBones, const char **pFollowerBoneNames )
{
	m_hOuter = dynamic_cast<CBaseAnimating*>(pEntity);
	Assert( m_hOuter );
	m_iNumBones = iNumBones;
	m_physBones.EnsureCount( iNumBones );

	// Now init all the bones
	for ( int i = 0; i < iNumBones; i++ )
	{
		CreatePhysicsFollower( m_physBones[i], pFollowerBoneNames[i] );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &follow - 
//			*pBoneName - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBoneFollowerManager::CreatePhysicsFollower( physfollower_t &follow, const char *pBoneName )
{
	const model_t *model = m_hOuter->GetModel();
	const bool native = g_pServerMdl44ModelInfo && g_pServerMdl44ModelInfo->HasModel( model );
	studiohdr_t *legacy = native ? NULL : m_hOuter->GetModelPtr();
	if ( !native && !legacy ) return false;
	const int boneIndex = native ? g_pServerMdl44ModelInfo->FindBone( model, pBoneName ) :
		Studio_BoneIndexByName( legacy, pBoneName );
	if ( boneIndex < 0 ) return false;

	int physicsBone;
	if ( native )
	{
		if ( !g_pServerMdl44ModelInfo->PhysicsBone( model, boneIndex, physicsBone ) ) return false;
	}
	else
		physicsBone = legacy->pBone( boneIndex )->physicsbone;

	solid_t solid;
	if ( !PhysModelParseSolidByIndex( solid, m_hOuter, m_hOuter->GetModelIndex(), physicsBone ) ) return false;

	// The physics solid can belong to a parent of the requested bone.
	follow.boneIndex = native ? g_pServerMdl44ModelInfo->FindBone( model, solid.name ) :
		Studio_BoneIndexByName( legacy, solid.name );
	if ( follow.boneIndex < 0 ) follow.boneIndex = boneIndex;

	matrix3x4_t boneToWorld; Vector bonePosition; QAngle boneAngles;
	m_hOuter->GetBoneTransform( follow.boneIndex, boneToWorld );
	MatrixAngles( boneToWorld, boneAngles, bonePosition );
	follow.hFollower = CBoneFollower::Create( m_hOuter, STRING(m_hOuter->GetModelName()), solid, bonePosition, boneAngles );
	return follow.hFollower != NULL;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBoneFollowerManager::UpdateBoneFollowers( void )
{
	matrix3x4_t boneToWorld;
	Vector bonePosition;
	QAngle boneAngles;
	for ( int i = 0; i < m_iNumBones; i++ )
	{
		if ( !m_physBones[i].hFollower )
			continue;

		m_hOuter->GetBoneTransform( m_physBones[i].boneIndex, boneToWorld );
		MatrixAngles( boneToWorld, boneAngles, bonePosition );
		m_physBones[i].hFollower->UpdateFollower( bonePosition, boneAngles, 0.1 );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBoneFollowerManager::DestroyBoneFollowers( void )
{
	for ( int i = 0; i < m_iNumBones; i++ )
	{
		if ( !m_physBones[i].hFollower )
			continue;

		UTIL_Remove( m_physBones[i].hFollower );
		m_physBones[i].hFollower = NULL;
	}

	m_physBones.Purge();
	m_iNumBones = 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
physfollower_t *CBoneFollowerManager::GetBoneFollower( int iFollowerIndex )
{
	if ( iFollowerIndex < 0 || iFollowerIndex >= m_iNumBones ) return NULL;
	return &m_physBones[iFollowerIndex];
}

//================================================================================================================
// BONE FOLLOWER
//================================================================================================================

//---------------------------------------------------------
// Save/Restore
//---------------------------------------------------------
BEGIN_DATADESC( CBoneFollower )

	DEFINE_FIELD( CBoneFollower, m_modelIndex,	FIELD_INTEGER ),
	DEFINE_FIELD( CBoneFollower, m_solidIndex,	FIELD_INTEGER ),

END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CBoneFollower, DT_BoneFollower )
	SendPropInt(SENDINFO(m_modelIndex), 8, SPROP_UNSIGNED ),
	SendPropInt(SENDINFO(m_solidIndex), 6, SPROP_UNSIGNED ),
END_SEND_TABLE()


bool CBoneFollower::Init( CBaseEntity *pOwner, const char *pModelName, solid_t &solid, const Vector &position, const QAngle &orientation )
{
	SetOwnerEntity( pOwner );
	UTIL_SetModel( this, pModelName );

	m_fEffects |= EF_NODRAW; // invisible
#if VISUALIZE_FOLLOWERS_BOUNDINGBOX
	m_debugOverlays |= OVERLAY_BBOX_BIT;
#endif

	m_modelIndex = modelinfo->GetModelIndex( pModelName );
	m_solidIndex = solid.index;
	SetAbsOrigin( position );
	SetAbsAngles( orientation );
	SetMoveType( MOVETYPE_PUSH );
	SetSolid( SOLID_VPHYSICS );
	SetCollisionGroup( pOwner->GetCollisionGroup() );
	AddSolidFlags( FSOLID_CUSTOMRAYTEST | FSOLID_CUSTOMBOXTEST );
	solid.params.pGameData = (void *)this;
	IPhysicsObject *pPhysics = VPhysicsInitShadow( false, false, &solid );
	if ( !pPhysics )
		return false;

	pPhysics->SetCallbackFlags( pPhysics->GetCallbackFlags() | CALLBACK_GLOBAL_TOUCH );
	pPhysics->EnableGravity( false );

	return true;
}

bool CBoneFollower::ShouldTransmit( const edict_t *recipient, const void *pvs, int clientArea )
{
#if VISUALIZE_FOLLOWERS
	// We want to visualize our bonefollowers, so send them to the client
	return true;
#else
	return false;
#endif
}

// Draw the hitboxes mapped to a physics solid without treating v44 as v37.
static void DrawFollowerHitboxes( const model_t *model, int solidIndex, const Vector &position,
	const QAngle &angles, int r, int g, int b, float duration )
{
	if ( !model ) return;
	if ( g_pServerMdl44ModelInfo && g_pServerMdl44ModelInfo->HasModel( model ) )
	{
		const char *name; int count;
		if ( !g_pServerMdl44ModelInfo->HitboxSet( model, 0, name, count ) ) return;
		for ( int i=0; i<count; ++i )
		{
			Studio44::hitbox_t box; int physicsBone;
			if ( !g_pServerMdl44ModelInfo->Hitbox( model, 0, i, box, name ) ||
				!g_pServerMdl44ModelInfo->PhysicsBone( model, box.bone, physicsBone ) || physicsBone != solidIndex ) continue;
			NDebugOverlay::BoxAngles( position, Vector(box.mins[0],box.mins[1],box.mins[2]),
				Vector(box.maxs[0],box.maxs[1],box.maxs[2]), angles, r, g, b, 0, duration );
		}
		return;
	}
	studiohdr_t *header = (studiohdr_t *)modelinfo->GetModelExtraData( model );
	if ( !header || header->numhitboxsets <= 0 ) return;
	for ( int i=0; i<header->iHitboxCount(0); ++i )
	{
		mstudiobbox_t *box = header->pHitbox( i, 0 );
		if ( box->bone >= 0 && box->bone < header->numbones && header->pBone(box->bone)->physicsbone == solidIndex )
			NDebugOverlay::BoxAngles( position, box->bbmin, box->bbmax, angles, r, g, b, 0, duration );
	}
}

void CBoneFollower::DrawDebugGeometryOverlays()
{
	if ( m_debugOverlays & (OVERLAY_BBOX_BIT|OVERLAY_ABSBOX_BIT) )
	{
		DrawFollowerHitboxes( modelinfo->GetModel( m_modelIndex ), m_solidIndex, GetAbsOrigin(), GetAbsAngles(), 255, 255, 0, 0 );
	}
	if ( m_debugOverlays & OVERLAY_ABSBOX_BIT )
	{
		BaseClass::DrawDebugGeometryOverlays();
	}
}

void CBoneFollower::SetObjectCollisionBox( void )
{
	Vector absmins, absmaxs;
	IPhysicsObject *pPhysics = VPhysicsGetObject();
	if ( pPhysics )
	{
		physcollision->CollideGetAABB( absmins, absmaxs, pPhysics->GetCollide(), GetAbsOrigin(), GetAbsAngles() );
		SetAbsMins( absmins );
		SetAbsMaxs( absmaxs );
	}
}

void CBoneFollower::VPhysicsUpdate( IPhysicsObject *pPhysics )
{
	Vector origin;
	QAngle angles;

	pPhysics->GetPosition( &origin, &angles );

	SetAbsOrigin( origin );
	SetAbsAngles( angles );

	Relink();
}

void CBoneFollower::VPhysicsCollision( int index, gamevcollisionevent_t *pEvent )
{
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
	{
		pOwner->VPhysicsCollision( index, pEvent );
	}
}

void CBoneFollower::VPhysicsShadowCollision( int index, gamevcollisionevent_t *pEvent )
{
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
	{
		pOwner->VPhysicsShadowCollision( index, pEvent );
	}
}

void CBoneFollower::VPhysicsFriction( IPhysicsObject *pObject, float energy, int surfaceProps, int surfacePropsHit )
{
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
	{
		pOwner->VPhysicsFriction( pObject, energy, surfaceProps, surfacePropsHit );
	}
}

bool CBoneFollower::TestCollision( const Ray_t &ray, unsigned int mask, trace_t& trace )
{
	vcollide_t *pCollide = modelinfo->GetVCollide( GetModelIndex() );
	Assert( pCollide && pCollide->solidCount > m_solidIndex );

	UTIL_ClearTrace( trace );

	physcollision->TraceBox( ray, pCollide->solids[m_solidIndex], GetAbsOrigin(), GetAbsAngles(), &trace );

	if ( trace.fraction >= 1 )
		return false;

	return true;
}

void CBoneFollower::UpdateFollower( const Vector &position, const QAngle &orientation, float flInterval )
{
	// UNDONE: Shadow update needs timing info?
	VPhysicsGetObject()->UpdateShadow( position, orientation, false, flInterval );

#if VISUALIZE_FOLLOWERS_BOUNDINGBOX
	DrawFollowerHitboxes( modelinfo->GetModel( m_modelIndex ), m_solidIndex, position, orientation, 0, 0, 255, 0.1f );
#endif
}

CBoneFollower *CBoneFollower::Create( CBaseEntity *pOwner, const char *pModelName, solid_t &solid, const Vector &position, const QAngle &orientation )
{
	CBoneFollower *pFollower = (CBoneFollower *)CreateEntityByName( "phys_bone_follower" );
	if ( pFollower && !pFollower->Init( pOwner, pModelName, solid, position, orientation ) )
	{
		UTIL_Remove( pFollower );
		return NULL;
	}
	return pFollower;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CBoneFollower::ObjectCaps() 
{ 
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
		return BaseClass::ObjectCaps() | FCAP_DONT_SAVE | pOwner->ObjectCaps();

	return BaseClass::ObjectCaps() | FCAP_DONT_SAVE;
}
//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBoneFollower::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
	{
		pOwner->Use( pActivator, pCaller, useType, value );
		return;
	}

	BaseClass::Use( pActivator, pCaller, useType, value );
}

//-----------------------------------------------------------------------------
// Purpose: Pass on Touch calls to the entity we're following
//-----------------------------------------------------------------------------
void CBoneFollower::Touch( CBaseEntity *pOther )
{
	CBaseEntity *pOwner = GetOwnerEntity();
	if ( pOwner )
	{
		//TODO: fill in the touch trace with the hitbox number associated with this bone
		pOwner->Touch( pOther );
		return;
	}

	BaseClass::Touch( pOther );
}

LINK_ENTITY_TO_CLASS( phys_bone_follower, CBoneFollower );

