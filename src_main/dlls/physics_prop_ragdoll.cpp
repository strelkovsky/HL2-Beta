//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "baseanimating.h"
#include "studio.h"
#include "physics.h"
#include "physics_saverestore.h"
#include "ai_basenpc.h"
#include "vphysics/constraints.h"
#include "bone_setup.h"
#include "physics_prop_ragdoll.h"
#include "imdl44modelinfo.h"
#include "studio_model_resolver.h"
#ifdef _DEBUG
#include "studio44_trace.h"
#include "studio44_attachment.h"
#include "igamesystem.h"
#include "vstdlib/icommandline.h"
#endif
extern IMdl44ModelInfo *g_pServerMdl44ModelInfo;

const char *GetMassEquivalent(float flMass);


#define	SF_RAGDOLLPROP_DEBRIS		0x0004
#define SF_RAGDOLLPROP_STARTASLEEP	0x10000

LINK_ENTITY_TO_CLASS( physics_prop_ragdoll, CRagdollProp );
LINK_ENTITY_TO_CLASS( prop_ragdoll, CRagdollProp );
EXTERN_SEND_TABLE(DT_Ragdoll)

IMPLEMENT_SERVERCLASS_ST(CRagdollProp, DT_Ragdoll)
	SendPropArray	(SendPropQAngles(SENDINFO_ARRAY(m_ragAngles), 13, 0 ), m_ragAngles),
	SendPropArray	(SendPropVector(SENDINFO_ARRAY(m_ragPos), -1, SPROP_COORD ), m_ragPos),
END_SEND_TABLE()

BEGIN_DATADESC(CRagdollProp)
//	DEFINE_PHYSPTR_ARRAY( CRagdollProp,	m_ragdoll						),
	DEFINE_AUTO_ARRAY	( CRagdollProp,	m_ragdoll.boneIndex,	FIELD_INTEGER	),
	DEFINE_AUTO_ARRAY	( CRagdollProp,	m_ragPos,		FIELD_VECTOR	),
	DEFINE_AUTO_ARRAY	( CRagdollProp,	m_ragAngles,	FIELD_VECTOR	),
	// store these to recreate the initial state of the ragdoll
	DEFINE_FIELD		( CRagdollProp,	m_savedListCount,	FIELD_INTEGER	),
//	DEFINE_FIELD		( CRagdollProp,	m_savedESMins,	FIELD_VECTOR	),
//	DEFINE_FIELD		( CRagdollProp,	m_savedESMaxs,	FIELD_VECTOR	),
	DEFINE_FIELD( CRagdollProp, m_lastUpdateTickCount, FIELD_INTEGER ),
	DEFINE_FIELD( CRagdollProp, m_allAsleep, FIELD_BOOLEAN ),
	DEFINE_FIELD( CRagdollProp, m_hDamageEntity, FIELD_EHANDLE ),

	// think functions
	DEFINE_FUNCTION( CRagdollProp, SetDebrisThink ),

END_DATADESC()

void CRagdollProp::Spawn( void )
{
	Precache();
	SetModel( STRING( GetModelName() ) );

	Relink();

	matrix3x4_t pBoneToWorld[MAXSTUDIOBONES];
	BaseClass::SetupBones( pBoneToWorld, BONE_USED_BY_ANYTHING ); // FIXME: shouldn't this be a subset of the bones
	// The bone matrices now hold the world-space spawn pose.
	SetAbsAngles( vec3_angle );
	m_allAsleep = HasSpawnFlags( SF_RAGDOLLPROP_STARTASLEEP );
	int collisionGroup = (m_spawnflags & SF_RAGDOLLPROP_DEBRIS) ? COLLISION_GROUP_DEBRIS : COLLISION_GROUP_NONE;
	InitRagdoll( vec3_origin, 0, vec3_origin, pBoneToWorld, pBoneToWorld, 0, collisionGroup, true );

	// only send data when physics moves this object
	NetworkStateManualMode( true );
	m_lastUpdateTickCount = 0;
}

void CRagdollProp::OnSave()
{
	// save this for bone reference
	m_savedListCount = m_ragdoll.listCount;
	// A sleeping constraint group no longer gets VPhysicsUpdate callbacks.
	m_allAsleep = m_savedListCount > 0 && RagdollIsAsleep( m_ragdoll );
	VPhysicsSetObject( NULL );
	BaseClass::OnSave();
	VPhysicsSetObject( m_ragdoll.listCount ? m_ragdoll.list[0].pObject : NULL );
}

void CRagdollProp::OnRestore()
{
	BaseClass::OnRestore();
	const int boneCount = GetNumBones();
	if ( boneCount <= 0 || boneCount > MAXSTUDIOBONES )
	{
		Warning( "Unable to restore ragdoll bones for %s\n", STRING( GetModelName() ) );
		return;
	}
	matrix3x4_t pBoneToWorld[MAXSTUDIOBONES];
	BaseClass::SetupBones( pBoneToWorld, BONE_USED_BY_ANYTHING );

	// Saved indices can refer to a different skeleton after a model update.
	// Retain the animated pose for missing bones rather than writing outside it.
	const int savedCount = clamp( m_savedListCount, 0, RAGDOLL_MAX_ELEMENTS );
	for ( int i = 0; i < savedCount; i++ )
	{
		const int bone = m_ragdoll.boneIndex[i];
		if ( bone < 0 || bone >= boneCount )
			continue;
		AngleMatrix( m_ragAngles[i], m_ragPos[i], pBoneToWorld[bone] );
	}
	InitRagdoll( vec3_origin, 0, vec3_origin, pBoneToWorld, pBoneToWorld, 0, GetCollisionGroup(), true );
}

void CRagdollProp::CalcRagdollSize( void )
{
	Vector minbox, maxbox;

	ExtractBbox( GetSequence(), minbox, maxbox );
	SetCollisionBounds( minbox, maxbox );

	if ( m_ragdoll.list[0].pObject )
	{
		Vector rootPos, rootWorldPos;
		m_ragdoll.list[0].pObject->GetPosition( &rootWorldPos, NULL );
		WorldToEntitySpace( rootWorldPos, &rootPos );

		// BUGBUG: This doesn't work because the sequence doesn't necessarily include
		//		   the extrema of pose space.
		// An algorithm that should work correctly is to store a radius in each bone
		// Then walk the skeleton away from the root to each leaf, accumulating distance to parent
		// The node or leaf with the largest radius + Sum(dist to parent) is the ragdoll's radius
		// Next rev of the model file format, I'll add bone radius and fix this.
		Vector dist;
		const Vector &center = EntitySpaceCenter();
		int i;
		for ( i = 0; i < 3; i++ )
		{
			if ( rootPos[i] > center[i] )
			{
				dist[i] = rootPos[i] - EntitySpaceMins()[i];
			}
			else
			{
				dist[i] = EntitySpaceMaxs()[i] - rootPos[i];
			}
		}

		float radius = dist.Length();
		Vector curmins( -radius, -radius, -radius );
		Vector curmaxs( radius, radius, radius );
		SetCollisionBounds( curmins, curmaxs );
	}

	m_savedESMins = EntitySpaceMins();
	m_savedESMaxs = EntitySpaceMaxs();
	Relink();
}

void CRagdollProp::UpdateOnRemove( void )
{
	// Set to null so that the destructor's call to DestroyObject won't destroy
	//  m_pObjects[ 0 ] twice since that's the physics object for the prop
	VPhysicsSetObject( NULL );

	RagdollDestroy( m_ragdoll );
	// Chain to base after doing our own cleanup to mimic
	//  destructor unwind order
	BaseClass::UpdateOnRemove();
}

CRagdollProp::CRagdollProp( void )
{
	m_ragdoll.listCount = 0;
	Assert( (1<<RAGDOLL_INDEX_BITS) >=RAGDOLL_MAX_ELEMENTS );
	m_allAsleep = false;
}

CRagdollProp::~CRagdollProp( void )
{
}

void CRagdollProp::Precache( void )
{
	engine->PrecacheModel( STRING( GetModelName() ) );
	BaseClass::Precache();
}

void CRagdollProp::InitRagdollAnimation()
{
	m_flAnimTime = gpGlobals->curtime;
	m_flPlaybackRate = 0.0;
	m_flCycle = 0;
	
	// put into ACT_DIERAGDOLL if it exists, otherwise use sequence 0
	int nSequence = SelectWeightedSequence( ACT_DIERAGDOLL );
	if ( nSequence < 0 )
	{
		ResetSequence( 0 );
	}
	else
	{
		ResetSequence( nSequence );
	}
}

void CRagdollProp::InitRagdoll( const Vector &forceVector, int forceBone, const Vector &forcePos, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt, int collisionGroup, bool activateRagdoll )
{
	SetCollisionGroup( collisionGroup );

	if ( collisionGroup == COLLISION_GROUP_INTERACTIVE_DEBRIS )
	{
		SetThink( &CRagdollProp::SetDebrisThink );
		SetNextThink( gpGlobals->curtime + 5 );
	}
	SetMoveType( MOVETYPE_VPHYSICS );
	SetSolid( SOLID_VPHYSICS );
	AddSolidFlags( FSOLID_CUSTOMRAYTEST | FSOLID_CUSTOMBOXTEST );
	m_takedamage = DAMAGE_EVENTS_ONLY;

	ragdollparams_t params = {};
	params.pGameData = static_cast<void *>( static_cast<CBaseEntity *>(this) );
	params.pCollide = modelinfo->GetVCollide( GetModelIndex() );
	const bool native = ResolveStudioModelHeader( GetModel(), modelinfo, g_pServerMdl44ModelInfo, params.pStudioHdr );
	if ( native )
	{ params.pNativeModel=GetModel(); params.pNativeModelInfo=g_pServerMdl44ModelInfo; }
	params.forceVector = forceVector;
	params.forceBoneIndex = forceBone;
	params.forcePosition = forcePos;
	params.pPrevBones = pPrevBones;
	params.pCurrentBones = pBoneToWorld;
	params.boneDt = dt;
	params.jointFrictionScale = 1.0;
	if ( !RagdollCreate( m_ragdoll, params, physcollision, physenv, physprops ) )
	{ Warning( "Unable to create ragdoll for %s\n", STRING( GetModelName() ) ); return; }
	if ( native )
		DevMsg( 1, "MDL 44 server ragdoll: %s, %d bodies\n", STRING( GetModelName() ), m_ragdoll.listCount );

	if ( activateRagdoll )
	{
		RagdollActivate( m_ragdoll );
		// Activating the constraints wakes every part, including bodies which
		// were resting in contact with map geometry when the game was saved.
		if ( m_allAsleep )
		{
			for ( int i = 0; i < m_ragdoll.listCount; ++i )
				m_ragdoll.list[i].pObject->Sleep();
		}
	}

	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		UpdateNetworkDataFromVPhysics( m_ragdoll.list[i].pObject, i );
	}
	VPhysicsSetObject( m_ragdoll.list[0].pObject );

	CalcRagdollSize();
}

void CRagdollProp::SetDebrisThink()
{
	SetCollisionGroup( COLLISION_GROUP_DEBRIS );
	
	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		m_ragdoll.list[i].pObject->RecheckCollisionFilter();
	}
}

void CRagdollProp::SetDamageEntity( CBaseEntity *pEntity )
{
	// Damage passing
	m_hDamageEntity = pEntity;

	// Set our takedamage to match it
	if ( pEntity )
	{
		m_takedamage = pEntity->m_takedamage;
	}
	else
	{
		m_takedamage = DAMAGE_EVENTS_ONLY;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int	CRagdollProp::OnTakeDamage( const CTakeDamageInfo &info )
{
	// If we have a damage entity, we want to pass damage to it. Add the
	// Never Ragdoll flag, on the assumption that if the entity dies, we'll
	// actually be taking the role of its ragdoll.
	if ( m_hDamageEntity.Get() )
	{
		CTakeDamageInfo subInfo = info;
		subInfo.AddDamageType( DMG_REMOVENORAGDOLL );
		return m_hDamageEntity->OnTakeDamage( subInfo );
	}

	return BaseClass::OnTakeDamage( info );
}

//-----------------------------------------------------------------------------
// Purpose: Force all the ragdoll's bone's physics objects to recheck their collision filters
//-----------------------------------------------------------------------------
void CRagdollProp::RecheckCollisionFilter( void )
{
	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		m_ragdoll.list[i].pObject->RecheckCollisionFilter();
	}
}

void CRagdollProp::DisableCollisions( IPhysicsObject *pObject )
{
	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		physenv->DisableCollisions( m_ragdoll.list[i].pObject, pObject );
		m_ragdoll.list[i].pObject->RecheckCollisionFilter();
	}
}

void CRagdollProp::EnableCollisions( IPhysicsObject *pObject )
{
	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		physenv->EnableCollisions( m_ragdoll.list[i].pObject, pObject );
		m_ragdoll.list[i].pObject->RecheckCollisionFilter();
	}
}


void CRagdollProp::TraceAttack( const CTakeDamageInfo &info, const Vector &dir, trace_t *ptr )
{
	if ( ptr->physicsbone >= 0 && ptr->physicsbone < m_ragdoll.listCount )
	{
		VPhysicsSwapObject( m_ragdoll.list[ptr->physicsbone].pObject );
	}
	BaseClass::TraceAttack( info, dir, ptr );
}

void CRagdollProp::SetupBones( matrix3x4_t *pBoneToWorld, int boneMask )
{
	if ( !pBoneToWorld ) return;
	studiohdr_t *legacy = NULL;
	if ( ResolveStudioModelHeader( GetModel(), modelinfo, g_pServerMdl44ModelInfo, legacy ) )
	{
		StudioFormat::Header header;
		if ( !modelinfo->GetStudioHeader( GetModel(), header ) || header.numbones <= 0 || header.numbones > MAXSTUDIOBONES ) return;
		matrix3x4_t animated[MAXSTUDIOBONES]; bool simulated[MAXSTUDIOBONES]={}, ready[MAXSTUDIOBONES]={};
		BaseClass::SetupBones( animated, boneMask );
		for ( int i=0; i<m_ragdoll.listCount; ++i )
		{
			const int bone=m_ragdoll.boneIndex[i];
			if ( bone>=0 && bone<header.numbones && RagdollGetBoneMatrix( m_ragdoll, pBoneToWorld, i ) ) simulated[bone]=true;
		}
		for ( int i=0; i<header.numbones; ++i )
		{
			int chain[MAXSTUDIOBONES], length=0, bone=i;
			while ( bone>=0 )
			{
				if ( bone>=header.numbones ) return;
				if ( ready[bone] || simulated[bone] ) break;
				if ( length>=header.numbones ) return;
				chain[length++]=bone;
				if ( !modelinfo->BoneParent( GetModel(), bone, bone ) ) return;
			}
			if ( bone>=0 ) ready[bone]=true;
			while ( length )
			{
				const int current=chain[--length]; int parent=-1;
				if ( !modelinfo->BoneParent( GetModel(), current, parent ) ) return;
				if ( parent<0 ) MatrixCopy( animated[current], pBoneToWorld[current] );
				else
				{
					matrix3x4_t inverse, local;
					MatrixInvert( animated[parent], inverse );
					ConcatTransforms( inverse, animated[current], local );
					ConcatTransforms( pBoneToWorld[parent], local, pBoneToWorld[current] );
				}
				ready[current]=true;
			}
		}
		return;
	}
	studiohdr_t *pStudioHdr = legacy;
	if ( !pStudioHdr ) return;
	bool sim[MAXSTUDIOBONES];
	memset( sim, 0, pStudioHdr->numbones );

	int i;

	for ( i = 0; i < m_ragdoll.listCount; i++ )
	{
		if ( RagdollGetBoneMatrix( m_ragdoll, pBoneToWorld, i ) )
		{
			sim[m_ragdoll.boneIndex[i]] = true;
		}
	}

	mstudiobone_t *pbones = pStudioHdr->pBone( 0 );
	for ( i = 0; i < pStudioHdr->numbones; i++ )
	{
		if ( sim[i] )
			continue;

		MatrixCopy( pBoneToWorld[pbones[i].parent], pBoneToWorld[ i ] );
	}
}

bool CRagdollProp::TestCollision( const Ray_t &ray, unsigned int mask, trace_t& trace )
{
	if ( ray.m_IsRay )
		return BaseClass::TestCollision( ray, mask, trace );

	// Trace against the active physical bodies, as in SE2007. This uses the
	// model's actual collision data and current pose without a studio header.
	for ( int i = 0; i < m_ragdoll.listCount && i < RAGDOLL_MAX_ELEMENTS; ++i )
	{
		IPhysicsObject *object = m_ragdoll.list[i].pObject;
		if ( !object || !object->GetCollide() )
			continue;
		Vector position;
		QAngle angles;
		trace_t tr;
		object->GetPosition( &position, &angles );
		physcollision->TraceBox( ray, object->GetCollide(), position, angles, &tr );
		if ( tr.fraction < trace.fraction )
		{
			tr.physicsbone = i;
			tr.surface.surfaceProps = object->GetMaterialIndex();
			trace = tr;
		}
	}

	if ( trace.fraction >= 1 )
	{
		return false;
	}

	return true;
}


void CRagdollProp::Teleport( const Vector *newPosition, const QAngle *newAngles, const Vector *newVelocity )
{
	matrix3x4_t startMatrixInv;
	matrix3x4_t startMatrix;

	m_ragdoll.list[0].pObject->GetPositionMatrix( startMatrix );
	MatrixInvert( startMatrix, startMatrixInv );
	
	// object 0 MUST be the one to get teleported!
	VPhysicsSwapObject( m_ragdoll.list[0].pObject );
	BaseClass::Teleport( newPosition, newAngles, newVelocity );

	// Calculate the relative transform of the teleport
	matrix3x4_t xform;
	ConcatTransforms( EntityToWorldTransform(), startMatrixInv, xform );
	UpdateNetworkDataFromVPhysics( m_ragdoll.list[0].pObject, 0 );
	for ( int i = 1; i < m_ragdoll.listCount; i++ )
	{
		matrix3x4_t matrix, newMatrix;
		m_ragdoll.list[i].pObject->GetPositionMatrix( matrix );
		ConcatTransforms( xform, matrix, newMatrix );
		m_ragdoll.list[i].pObject->SetPositionMatrix( newMatrix, true );
		UpdateNetworkDataFromVPhysics( m_ragdoll.list[i].pObject, i );
	}
}

void CRagdollProp::VPhysicsUpdate( IPhysicsObject *pPhysics )
{
	if ( m_lastUpdateTickCount == (unsigned int)gpGlobals->tickcount )
		return;

	m_lastUpdateTickCount = gpGlobals->tickcount;

	// SE2007 repairs joints separated by a failing constraint group. The
	// older VPhysics interface has no error-state query, so require both an
	// extreme velocity and a large separation before attempting recovery.
	const float maxJointSpeed = 1000.0f;
	const float maxJointSeparation = 8.0f;
	for ( int i = 0; i < m_ragdoll.listCount; ++i )
	{
		ragdollelement_t &part = m_ragdoll.list[i];
		if ( !part.pObject || !part.pConstraint || part.parentIndex < 0 || part.parentIndex >= m_ragdoll.listCount )
			continue;
		Vector velocity, position, target;
		AngularImpulse angular;
		part.pObject->GetVelocity( &velocity, &angular );
		if ( velocity.LengthSqr() < maxJointSpeed * maxJointSpeed )
			continue;
		part.pObject->GetPosition( &position, NULL );
		IPhysicsObject *parent = m_ragdoll.list[part.parentIndex].pObject;
		if ( !parent ) continue;
		parent->LocalToWorld( target, part.originParentSpace );
		if ( ( target - position ).LengthSqr() < maxJointSeparation * maxJointSeparation )
			continue;
		trace_t trace;
		UTIL_TraceLine( target, position, MASK_SOLID, this, COLLISION_GROUP_NONE, &trace );
		if ( trace.DidHit() ) continue;
		parent->GetVelocityAtPoint( target, velocity );
		matrix3x4_t transform;
		part.pObject->GetPositionMatrix( transform );
		MatrixSetColumn( target, 3, transform );
		part.pObject->SetPositionMatrix( transform, true );
		AngularImpulse zeroAngular;
		zeroAngular.Init();
		part.pObject->SetVelocity( &velocity, &zeroAngular );
	}
	NetworkStateChanged();

	matrix3x4_t boneToWorld[MAXSTUDIOBONES];
	QAngle angles;
	for ( int i = 0; i < m_ragdoll.listCount && i < RAGDOLL_MAX_ELEMENTS; i++ )
	{
		if ( RagdollGetBoneMatrix( m_ragdoll, boneToWorld, i ) )
		{
			Vector vNewPos;
			MatrixAngles( boneToWorld[m_ragdoll.boneIndex[i]], angles, vNewPos );
			m_ragPos.Set( i, vNewPos );
			m_ragAngles.Set( i, angles );
		}
		else
		{
			m_ragPos.Set( i, vec3_origin );
			m_ragAngles.Set( i, vec3_angle );
		}
	}

	m_allAsleep = RagdollIsAsleep( m_ragdoll );
	SetAbsOrigin( m_ragPos[0] );
	engine->RelinkEntity( pev, true );
}

void CRagdollProp::UpdateNetworkDataFromVPhysics( IPhysicsObject *pPhysics, int index )
{
	Assert(index < m_ragdoll.listCount);

	QAngle angles;
	Vector vPos;
	m_ragdoll.list[index].pObject->GetPosition( &vPos, &angles );
	m_ragPos.Set( index, vPos );
	m_ragAngles.Set( index, angles );
	// move/relink if root moved
	if ( index == 0 )
	{
		SetAbsOrigin( m_ragPos[0] );
		engine->RelinkEntity( pev, true );
	}
}


void CRagdollProp::SetObjectCollisionBox( void )
{
	if ( m_allAsleep )
	{
		Vector fullMins, fullMaxs;
		RagdollComputeExactBbox( m_ragdoll, GetAbsOrigin(), fullMins, fullMaxs );
		SetCollisionBounds( fullMins - GetAbsOrigin(), fullMaxs - GetAbsOrigin() );
		SetAbsMins( fullMins );
		SetAbsMaxs( fullMaxs );
	}
	else
	{
		SetCollisionBounds( m_savedESMins, m_savedESMaxs );
		ComputeSurroundingBox();
	}
}


//-----------------------------------------------------------------------------
// Purpose: Draw any debug text overlays
// Output : Current text offset from the top
//-----------------------------------------------------------------------------
int CRagdollProp::DrawDebugTextOverlays(void) 
{
	int text_offset = BaseClass::DrawDebugTextOverlays();

	if (m_debugOverlays & OVERLAY_TEXT_BIT) 
	{
		if (VPhysicsGetObject())
		{
			char tempstr[512];
			Q_snprintf(tempstr, sizeof(tempstr),"Mass: %.2f kg / %.2f lb (%s)", VPhysicsGetObject()->GetMass(), kg2lbs(VPhysicsGetObject()->GetMass()), GetMassEquivalent(VPhysicsGetObject()->GetMass()));
			NDebugOverlay::EntityText(entindex(), text_offset, tempstr, 0);
			text_offset++;
		}
	}

	return text_offset;
}

//===============================================================================================================
// RagdollPropAttached
//===============================================================================================================
class CRagdollPropAttached : public CRagdollProp
{
	DECLARE_CLASS( CRagdollPropAttached, CRagdollProp );
public:

	CRagdollPropAttached()
	{
		m_pAttachConstraint = NULL;
		m_bShouldDetach = false;
	}

	~CRagdollPropAttached()
	{
		if ( m_pAttachConstraint )
			physenv->DestroyConstraint( m_pAttachConstraint );
	}

	void OnRestore() override;

	void InitRagdollAttached( IPhysicsObject *pAttached, const Vector &forceVector, int forceBone, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt, int collisionGroup, CBaseAnimating *pFollow, int boneIndexRoot, const Vector &boneLocalOrigin, int parentBoneAttach, const Vector &worldAttachOrigin );
	void DetachOnNextUpdate();
	void VPhysicsUpdate( IPhysicsObject *pPhysics );

	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

private:
	void Detach();
	void AttachToBody( CBaseEntity *pFollow, IPhysicsObject *pAttached, IPhysicsObject *pRefObject,
		const Vector &boneLocalOrigin, const Vector &attachmentPointRagdollSpace );
	CNetworkVar( int, m_boneIndexAttached );
	CNetworkVar( int, m_ragdollAttachedObjectIndex );
	CNetworkVector( m_attachmentPointBoneSpace );
	CNetworkVector( m_attachmentPointRagdollSpace );
	bool		m_bShouldDetach;
	IPhysicsConstraint	*m_pAttachConstraint;
};

LINK_ENTITY_TO_CLASS( prop_ragdoll_attached, CRagdollPropAttached );
EXTERN_SEND_TABLE(DT_Ragdoll_Attached)

IMPLEMENT_SERVERCLASS_ST(CRagdollPropAttached, DT_Ragdoll_Attached)
	SendPropInt( SENDINFO( m_boneIndexAttached ), MAXSTUDIOBONEBITS, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_ragdollAttachedObjectIndex ), RAGDOLL_INDEX_BITS, SPROP_UNSIGNED ),
	SendPropVector(SENDINFO(m_attachmentPointBoneSpace), -1,  SPROP_COORD ),
	SendPropVector(SENDINFO(m_attachmentPointRagdollSpace), -1,  SPROP_COORD ),
END_SEND_TABLE()

BEGIN_DATADESC(CRagdollPropAttached)
	DEFINE_FIELD( CRagdollPropAttached,	m_boneIndexAttached,	FIELD_INTEGER ),
	DEFINE_FIELD( CRagdollPropAttached, m_ragdollAttachedObjectIndex, FIELD_INTEGER ),
	DEFINE_FIELD( CRagdollPropAttached,	m_attachmentPointBoneSpace,	FIELD_VECTOR ),
	DEFINE_FIELD( CRagdollPropAttached, m_attachmentPointRagdollSpace, FIELD_VECTOR ),
	DEFINE_FIELD( CRagdollPropAttached, m_bShouldDetach, FIELD_BOOLEAN ),
	DEFINE_PHYSPTR( CRagdollPropAttached, m_pAttachConstraint ),
END_DATADESC()


static void SyncAnimatingWithPhysics( CBaseAnimating *pAnimating )
{
	IPhysicsObject *pPhysics = pAnimating->VPhysicsGetObject();
	if ( pPhysics )
	{
		Vector pos;
		pPhysics->GetShadowPosition( &pos, NULL );
		pAnimating->SetAbsOrigin( pos );
	}
}


CBaseEntity *CreateServerRagdoll( CBaseAnimating *pAnimating, int forceBone, const CTakeDamageInfo &info, int collisionGroup )
{
	SyncAnimatingWithPhysics( pAnimating );

	CRagdollProp *pRagdoll = (CRagdollProp *)CBaseEntity::CreateNoSpawn( "prop_ragdoll", pAnimating->GetAbsOrigin(), vec3_angle, NULL );
	pRagdoll->CopyAnimationDataFrom( pAnimating );

	pRagdoll->InitRagdollAnimation();
	matrix3x4_t pBoneToWorld[MAXSTUDIOBONES];
	pAnimating->SetupBones( pBoneToWorld, BONE_USED_BY_ANYTHING );
	
	// Is this a vehicle / NPC collision?
	if ( (info.GetDamageType() & DMG_VEHICLE) && pAnimating->MyNPCPointer() )
	{
		// init the ragdoll with no forces
		pRagdoll->InitRagdoll( vec3_origin, -1, vec3_origin, pBoneToWorld, pBoneToWorld, 0.1, collisionGroup, true );
		if ( !pRagdoll->GetRagdoll()->listCount ) { UTIL_Remove( pRagdoll ); return NULL; }

		// apply vehicle forces
		// Get a list of bones with hitboxes below the plane of impact
		int boxList[128];
		Vector normal(0,0,-1);
		int count = pAnimating->GetHitboxesFrontside( boxList, ARRAYSIZE(boxList), normal, DotProduct( normal, info.GetDamagePosition() ) );
		
		// distribute force over mass of entire character
		float massScale = pAnimating->GetModelMass();
		massScale = clamp( massScale, 1, 1e4 );
		massScale = 1 / massScale;

		// distribute the force
		// BUGBUG: This will hit the same bone twice if it has two hitboxes!!!!
		ragdoll_t *pRagInfo = pRagdoll->GetRagdoll();
		for ( int i = 0; i < count; i++ )
		{
			int physBone = pAnimating->GetPhysicsBone( pAnimating->GetHitboxBone( boxList[i] ) );
			IPhysicsObject *pPhysics = pRagInfo->list[physBone].pObject;
			pPhysics->ApplyForceCenter( info.GetDamageForce() * pPhysics->GetMass() * massScale );
		}
	}
	else
	{
		pRagdoll->InitRagdoll( info.GetDamageForce(), forceBone, info.GetDamagePosition(), pBoneToWorld, pBoneToWorld, 0.1, collisionGroup, true );
		if ( !pRagdoll->GetRagdoll()->listCount ) { UTIL_Remove( pRagdoll ); return NULL; }
	}

	return pRagdoll;
}

void CRagdollPropAttached::OnRestore()
{
	// Old saves used FollowEntity, which forbids switching back to VPhysics.
	// Keep the parent link, but let the ragdoll drive its own bones.
	m_fEffects &= ~EF_BONEMERGE;
	BaseClass::OnRestore();

	// Ragdoll bodies are rebuilt from their saved pose, so the constraint
	// needs the new body pointer and the original local attachment points.
	CBaseEntity *parent = GetMoveParent();
	if ( !parent || m_bShouldDetach )
		return;

	const int index = m_ragdollAttachedObjectIndex;
	if ( index < 0 || index >= m_ragdoll.listCount || !parent->VPhysicsGetObject() )
	{
		Detach();
		return;
	}

	AttachToBody( parent, parent->VPhysicsGetObject(), m_ragdoll.list[index].pObject,
		m_attachmentPointBoneSpace, m_attachmentPointRagdollSpace );
}

void CRagdollPropAttached::DetachOnNextUpdate()
{
	m_bShouldDetach = true;
}

void CRagdollPropAttached::VPhysicsUpdate( IPhysicsObject *pPhysics )
{
	if ( m_bShouldDetach )
	{
		Detach();
		m_bShouldDetach = false;
	}
	BaseClass::VPhysicsUpdate( pPhysics );
}

void CRagdollPropAttached::Detach()
{
	SetParent( NULL );
	SetOwnerEntity( NULL );
	SetAbsAngles( vec3_angle );
	SetMoveType( MOVETYPE_VPHYSICS );
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	if ( m_pAttachConstraint )
		physenv->DestroyConstraint( m_pAttachConstraint );
	m_pAttachConstraint = NULL;

	// Go non-solid
	SetCollisionGroup( COLLISION_GROUP_DEBRIS );
	Relink();
	RecheckCollisionFilter();
}

void CRagdollPropAttached::InitRagdollAttached( IPhysicsObject *pAttached, const Vector &forceVector, int forceBone, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt, int collisionGroup, CBaseAnimating *pFollow, int boneIndexRoot, const Vector &boneLocalOrigin, int parentBoneAttach, const Vector &worldAttachOrigin )
{
	int ragdollAttachedIndex = 0;
	if ( parentBoneAttach > 0 && !TryGetPhysicsBone( parentBoneAttach, ragdollAttachedIndex ) )
		return;

	InitRagdoll( forceVector, forceBone, vec3_origin, pPrevBones, pBoneToWorld, dt, collisionGroup, false );
	if ( ragdollAttachedIndex < 0 || ragdollAttachedIndex >= m_ragdoll.listCount || !pAttached || !pFollow ) return;
	IPhysicsObject *pRefObject = m_ragdoll.list[ragdollAttachedIndex].pObject;

	Vector attachmentPointRagdollSpace;
	pRefObject->WorldToLocal( attachmentPointRagdollSpace, worldAttachOrigin );

	AttachToBody( pFollow, pAttached, pRefObject, boneLocalOrigin, attachmentPointRagdollSpace );
	SetParent( pFollow );
	SetOwnerEntity( pFollow );
	RagdollActivate( m_ragdoll );
	Relink();

	m_boneIndexAttached = boneIndexRoot;
	m_ragdollAttachedObjectIndex = ragdollAttachedIndex;
	m_attachmentPointBoneSpace = boneLocalOrigin;
	m_attachmentPointRagdollSpace = attachmentPointRagdollSpace;
}

void CRagdollPropAttached::AttachToBody( CBaseEntity *pFollow, IPhysicsObject *pAttached, IPhysicsObject *pRefObject,
	const Vector &boneLocalOrigin, const Vector &attachmentPointRagdollSpace )
{
	constraint_ragdollparams_t constraint;
	constraint.Defaults();
	matrix3x4_t tmp, worldToAttached, worldToReference, constraintToWorld;

	Vector offsetWS;
	pAttached->LocalToWorld( offsetWS, boneLocalOrigin );

	AngleMatrix( QAngle(0, pFollow->GetAbsAngles().y, 0 ), offsetWS, constraintToWorld );

	constraint.axes[0].SetAxisFriction( -2, 2, 20 );
	constraint.axes[1].SetAxisFriction( 0, 0, 0 );
	constraint.axes[2].SetAxisFriction( -15, 15, 20 );
	
	pAttached->GetPositionMatrix( tmp );
	MatrixInvert( tmp, worldToAttached );

	pRefObject->GetPositionMatrix( tmp );
	MatrixInvert( tmp, worldToReference );

	ConcatTransforms( worldToReference, constraintToWorld, constraint.constraintToReference );
	ConcatTransforms( worldToAttached, constraintToWorld, constraint.constraintToAttached );

	// for now, just slam this to be the passed in value
	MatrixSetColumn( attachmentPointRagdollSpace, 3, constraint.constraintToReference );

	DisableCollisions( pAttached );
	m_pAttachConstraint = physenv->CreateRagdollConstraint( pRefObject, pAttached, m_ragdoll.pGroup, constraint );
}

CRagdollProp *CreateServerRagdollAttached( CBaseAnimating *pAnimating, const Vector &vecForce, int forceBone, int collisionGroup, IPhysicsObject *pAttached, CBaseAnimating *pParentEntity, int boneAttach, const Vector &originAttached, int parentBoneAttach, const Vector &boneOrigin )
{
	CRagdollPropAttached *pRagdoll = (CRagdollPropAttached *)CBaseEntity::CreateNoSpawn( "prop_ragdoll_attached", pAnimating->GetAbsOrigin(), vec3_angle, NULL );
	pRagdoll->CopyAnimationDataFrom( pAnimating );

	pRagdoll->InitRagdollAnimation();
	matrix3x4_t pBoneToWorld[MAXSTUDIOBONES];
	pAnimating->SetupBones( pBoneToWorld, BONE_USED_BY_ANYTHING );
	pRagdoll->InitRagdollAttached( pAttached, vecForce, forceBone, pBoneToWorld, pBoneToWorld, 0.1, collisionGroup, pParentEntity, boneAttach, boneOrigin, parentBoneAttach, originAttached );
	
	return pRagdoll;
}

void DetachAttachedRagdoll( CBaseEntity *pRagdollIn )
{
	CRagdollPropAttached *pRagdoll = dynamic_cast<CRagdollPropAttached *>(pRagdollIn);

	if ( pRagdoll )
	{
		pRagdoll->DetachOnNextUpdate();
	}
}


#ifdef _DEBUG
// Opt-in integration test: sample actual simulated ragdoll poses on successive
// server frames, not a second animation evaluation of the same model.
class CStudio44RagdollPoseTest : public CAutoGameSystem
{
    EHANDLE m_ragdoll;
    bool m_done;
    int m_samples, m_hitboxes, m_attachments, m_hitboxDifferences, m_attachmentDifferences;
    float m_nextSample;
    Vector m_start;

    static bool SameMatrix(const matrix3x4_t &a, const matrix3x4_t &b)
    {
        for (int i=0; i<3; ++i) for (int j=0; j<4; ++j)
            if (fabs(a[i][j]-b[i][j])>0.01f) return false;
        return true;
    }
    void Finish(bool ok, const char *reason)
    {
        Msg("mdl44_ragdoll_pose_test: %s (%s; samples=%d hitboxes=%d attachments=%d differences=%d/%d)\n",
            ok ? "PASS" : "FAIL", reason, m_samples, m_hitboxes, m_attachments, m_hitboxDifferences, m_attachmentDifferences);
        if (m_ragdoll) UTIL_Remove(m_ragdoll);
        m_ragdoll=NULL; m_done=true;
    }
public:
    void LevelInitPostEntity()
    {
        m_ragdoll=NULL; m_done=!CommandLine()->FindParm("-mdl44_ragdoll_pose_test");
        m_samples=m_hitboxes=m_attachments=m_hitboxDifferences=m_attachmentDifferences=0; m_nextSample=gpGlobals->curtime+1.0f;
    }
    void LevelShutdownPreEntity() { m_ragdoll=NULL; m_done=true; }
    void FrameUpdatePostEntityThink()
    {
        if (m_done || gpGlobals->curtime<m_nextSample) return;
        CRagdollProp *rag=dynamic_cast<CRagdollProp *>((CBaseEntity *)m_ragdoll);
        if (!rag)
        {
            CBaseAnimating *source=dynamic_cast<CBaseAnimating *>(gEntList.FindEntityByClassname(NULL,"npc_citizen"));
            if (!source || !source->GetModel() || !g_pServerMdl44ModelInfo->HasModel(source->GetModel()))
            { m_nextSample=gpGlobals->curtime+0.5f; return; }
            CTakeDamageInfo damage(source,source,0.0f,DMG_GENERIC);
            rag=dynamic_cast<CRagdollProp *>(CreateServerRagdoll(source,-1,damage,COLLISION_GROUP_DEBRIS));
            if (!rag || !rag->GetRagdoll()->listCount) { Finish(false,"ragdoll creation failed"); return; }
            m_ragdoll=rag;
            const Vector velocity(80,30,80);
            for (int i=0;i<rag->GetRagdoll()->listCount;++i)
                if (rag->GetRagdoll()->list[i].pObject) rag->GetRagdoll()->list[i].pObject->SetVelocity(&velocity,NULL);
            rag->GetRagdoll()->list[0].pObject->GetPosition(&m_start,NULL);
            m_nextSample=gpGlobals->curtime+0.1f; return;
        }
        const model_t *model=rag->GetModel(); const int count=rag->GetNumBones();
        if (!model || count<=0 || count>MAXSTUDIOBONES) { Finish(false,"invalid skeleton"); return; }
        matrix3x4_t bones[MAXSTUDIOBONES], animated[MAXSTUDIOBONES];
        for (int i=0;i<count;++i) { MatrixCopy(rag->EntityToWorldTransform(),bones[i]); MatrixCopy(bones[i],animated[i]); }
        rag->SetupBones(bones,BONE_USED_BY_ANYTHING);
        rag->CBaseAnimating::SetupBones(animated,BONE_USED_BY_ANYTHING);
        for (int i=0;i<count;++i)
        {
            matrix3x4_t actual; rag->GetBoneTransform(i,actual);
            if (!SameMatrix(actual,bones[i])) { Finish(false,"bone transform mismatch"); return; }
        }
        const int attachments=g_pServerMdl44ModelInfo->AttachmentCount(model);
        for (int i=0;i<attachments;++i)
        {
            int bone=-1; matrix3x4_t local, expected, actual;
            if (!g_pServerMdl44ModelInfo->AttachmentBone(model,i,bone) || bone<0 || bone>=count ||
                !g_pServerMdl44ModelInfo->AttachmentLocalTransform(model,i,&local[0][0]) ||
                !rag->GetAttachment(i+1,actual)) { Finish(false,"attachment unavailable"); return; }
            ConcatTransforms(bones[bone],local,expected);
            StudioFormat::AlignAttachmentToWorld(g_pServerMdl44ModelInfo->AttachmentFlags(model,i),&expected[0][0]);
            if (!SameMatrix(actual,expected)) { Finish(false,"attachment mismatch"); return; }
            matrix3x4_t oldExpected; ConcatTransforms(animated[bone],local,oldExpected);
            StudioFormat::AlignAttachmentToWorld(g_pServerMdl44ModelInfo->AttachmentFlags(model,i),&oldExpected[0][0]);
            if (!SameMatrix(actual,oldExpected)) ++m_attachmentDifferences;
            ++m_attachments;
        }
        const char *setName=NULL, *boxName=NULL; int boxCount=0; StudioFormat::hitbox_t box;
        const int set=rag->GetHitboxSet();
        if (!g_pServerMdl44ModelInfo->HitboxSet(model,set,setName,boxCount) || boxCount<=0 ||
            !g_pServerMdl44ModelInfo->Hitbox(model,set,0,box,boxName) || box.bone<0 || box.bone>=count)
        { Finish(false,"hitbox unavailable"); return; }
        const Vector localCenter((box.mins[0]+box.maxs[0])*0.5f,(box.mins[1]+box.maxs[1])*0.5f,(box.mins[2]+box.maxs[2])*0.5f);
        Vector center; VectorTransform(localCenter,bones[box.bone],center);
        Ray_t ray; ray.Init(center-Vector(128,0,0),center+Vector(128,0,0));
        trace_t actual={}, expected={}; actual.fraction=expected.fraction=1.0f;
        if (!rag->TestHitboxes(ray,~0u,actual) ||
            !Studio44_TraceHitboxesWithBones(g_pServerMdl44ModelInfo,model,set,bones,count,physprops,ray,~0u,expected) ||
            !actual.DidHit() || !expected.DidHit() || actual.hitbox!=expected.hitbox || fabs(actual.fraction-expected.fraction)>0.001f)
        { Finish(false,"hitbox trace mismatch"); return; }
        trace_t engineTrace={};
        enginetrace->ClipRayToEntity(ray,~0u,rag->GetCollideable()->GetEntityHandle(),&engineTrace);
        if (!engineTrace.DidHit() || engineTrace.hitbox!=actual.hitbox || engineTrace.hitgroup!=actual.hitgroup ||
            engineTrace.physicsbone!=actual.physicsbone || engineTrace.contents!=actual.contents ||
            engineTrace.surface.flags!=actual.surface.flags || engineTrace.surface.surfaceProps!=actual.surface.surfaceProps ||
            fabs(engineTrace.fraction-actual.fraction)>0.001f)
        { Finish(false,"engine hitbox trace mismatch"); return; }
        trace_t oldTrace={}; oldTrace.fraction=1.0f;
        if (!Studio44_TraceHitboxesWithBones(g_pServerMdl44ModelInfo,model,set,animated,count,physprops,ray,~0u,oldTrace))
        { Finish(false,"animated hitbox trace failed"); return; }
        if (!oldTrace.DidHit() || oldTrace.hitbox!=actual.hitbox || fabs(oldTrace.fraction-actual.fraction)>0.001f) ++m_hitboxDifferences;
        ++m_hitboxes; ++m_samples;
        Vector position; rag->GetRagdoll()->list[0].pObject->GetPosition(&position,NULL);
        if (m_samples>=8)
        {
            const float distance=(position-m_start).Length();
            if (distance<1.0f) { Finish(false,"physics body did not move"); return; }
            if (!m_attachments) { Finish(false,"model has no attachments"); return; }
            if (!m_hitboxDifferences || !m_attachmentDifferences) { Finish(false,"physical and animated poses indistinguishable"); return; }
            Msg("mdl44_ragdoll_pose_test: physics displacement %.2f units\n",distance);
            Finish(true,"moving physical pose"); return;
        }
        m_nextSample=gpGlobals->curtime+0.1f;
    }
};
static CStudio44RagdollPoseTest g_Studio44RagdollPoseTest;
#endif
