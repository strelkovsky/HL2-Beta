//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "vmatrix.h"
#include "particles_simple.h"
#include "vstdlib/random.h"
#include "ragdoll_shared.h"
#include "bone_setup.h"
#include "materialsystem/imesh.h"
#include "engine/ivmodelinfo.h"
#include "iviewrender.h"
#include "tier0/vprof.h"
#include "imdl44modelinfo.h"
#include "client_studio_header.h"
#include "vcollide_parse.h"

extern IMdl44ModelInfo *g_pClientMdl44ModelInfo;

#define RAGDOLL_VISUALIZE	0
static ConVar cl_mdl44_ragdoll_debug( "cl_mdl44_ragdoll_debug", "0", 0, "Log MDL 44 ragdoll root positions during physics updates." );
class CRagdoll : public IRagdoll
{
public:
	CRagdoll();
	~CRagdoll( void );
	
	void Init( C_BaseEntity *ent, studiohdr_t *pstudiohdr, const Vector &forceVector, int forceBone, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt );

	virtual void RagdollBone( C_BaseEntity *ent, mstudiobone_t *pbones, int boneCount, bool *boneSimulated, matrix3x4_t *pBoneToWorld );
	virtual Vector GetRagdollOrigin( );
	virtual void GetRagdollBounds( Vector &theMins, Vector &theMaxs );
	
	virtual IPhysicsObject *GetElement( int elementNum );
	virtual void DrawWireframe();
	virtual void VPhysicsUpdate( IPhysicsObject *pPhysics );

	bool IsValid() { return m_ragdoll.listCount > 0; }

private:
	ragdoll_t			m_ragdoll;
	Vector				m_mins, m_maxs;
	float				m_radius;
	float				m_lastUpdate;
	bool				m_allAsleep;
	bool                m_debugNative;
	float               m_nextDebugTime;
#if RAGDOLL_VISUALIZE
	matrix3x4_t			m_savedBone1[MAXSTUDIOBONES];
	matrix3x4_t			m_savedBone2[MAXSTUDIOBONES];
#endif
};


CRagdoll::CRagdoll()
{
	m_ragdoll.listCount = 0;
	m_lastUpdate = -1.0f;
	m_allAsleep = false;
	m_debugNative = false;
	m_nextDebugTime = 0.0f;
}


IPhysicsObject *CRagdoll::GetElement( int elementNum )
{ 
	if ( elementNum < 0 || elementNum >= m_ragdoll.listCount ) return NULL;
	return m_ragdoll.list[elementNum].pObject;
}


void CRagdoll::Init( C_BaseEntity *ent, studiohdr_t *pstudiohdr, const Vector &forceVector, int forceBone, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt )
{
	ragdollparams_t params = {};
	params.pGameData = static_cast<void *>( ent );
	params.pCollide = modelinfo->GetVCollide( ent->GetModelIndex() );
	params.pStudioHdr = pstudiohdr;
	if ( !pstudiohdr && g_pClientMdl44ModelInfo && g_pClientMdl44ModelInfo->HasModel( ent->GetModel() ) )
	{ params.pNativeModel = ent->GetModel(); params.pNativeModelInfo = g_pClientMdl44ModelInfo; }
	params.forceVector = forceVector;
	params.forceBoneIndex = forceBone;
	params.forcePosition.Init();
	params.pPrevBones = pPrevBones;
	params.pCurrentBones = pBoneToWorld;
	params.boneDt = dt;
	params.jointFrictionScale = 1.0;
	if ( !RagdollCreate( m_ragdoll, params, physcollision, physenv, physprops ) )
		return;
	RagdollActivate( m_ragdoll );
	if ( params.pNativeModelInfo )
	{
		m_debugNative = true;
		int constraints = 0;
		for ( int i=0; i<m_ragdoll.listCount; ++i )
			if ( m_ragdoll.list[i].pConstraint ) ++constraints;
		DevMsg( 1, "MDL 44 client ragdoll: %s, %d bodies, %d constraints\n",
			modelinfo->GetModelName( ent->GetModel() ), m_ragdoll.listCount, constraints );
		if ( cl_mdl44_ragdoll_debug.GetBool() && dt > 0.0f )
		{
			const int bone = m_ragdoll.boneIndex[0];
			Vector previous, current;
			MatrixGetColumn( pPrevBones[bone], 3, previous );
			MatrixGetColumn( pBoneToWorld[bone], 3, current );
			const Vector velocity = (current - previous) / dt;
			C_BaseEntity *parent = ent->GetMoveParent();
			const Vector parentVelocity = parent ? parent->GetAbsVelocity() : vec3_origin;
			const Vector entityVelocity = ent->GetAbsVelocity();
			Vector estimatedVelocity; ent->EstimateAbsVelocity( estimatedVelocity );
			Msg( "MDL 44 ragdoll start: sampled %.1f %.1f %.1f; parent %d velocity %.1f %.1f %.1f; entity %.1f %.1f %.1f; estimated %.1f %.1f %.1f\n",
				velocity.x, velocity.y, velocity.z, parent ? 1 : 0, parentVelocity.x, parentVelocity.y, parentVelocity.z,
				entityVelocity.x, entityVelocity.y, entityVelocity.z, estimatedVelocity.x, estimatedVelocity.y, estimatedVelocity.z );
		}
	}

	if ( !m_ragdoll.listCount )
		return;

	Vector mins, maxs, size;
	modelinfo->GetModelBounds( ent->GetModel(), mins, maxs );
	size = (maxs - mins) * 0.5;
	m_radius = size.Length();

	m_mins.Init(-m_radius,-m_radius,-m_radius);
	m_maxs.Init(m_radius,m_radius,m_radius);
#if RAGDOLL_VISUALIZE
	memcpy( m_savedBone1, pPrevBones, sizeof(matrix3x4_t) * pstudiohdr->numbones );
	memcpy( m_savedBone2, pBoneToWorld, sizeof(matrix3x4_t) * pstudiohdr->numbones );
#endif
}

CRagdoll::~CRagdoll( void )
{
	RagdollDestroy( m_ragdoll );
}


void CRagdoll::RagdollBone( C_BaseEntity *ent, mstudiobone_t *pbones, int boneCount, bool *boneSimulated, matrix3x4_t *pBoneToWorld )
{
	for ( int i = 0; i < m_ragdoll.listCount; i++ )
	{
		const int bone=m_ragdoll.boneIndex[i];
		if ( bone >= 0 && bone < boneCount && RagdollGetBoneMatrix( m_ragdoll, pBoneToWorld, i ) )
			boneSimulated[bone] = true;
	}
}

Vector CRagdoll::GetRagdollOrigin( )
{
	Vector origin;
	m_ragdoll.list[0].pObject->GetPosition( &origin, 0 );
	return origin;
}

void CRagdoll::GetRagdollBounds( Vector &theMins, Vector &theMaxs )
{
	theMins = m_mins;
	theMaxs = m_maxs;
}

void CRagdoll::VPhysicsUpdate( IPhysicsObject *pPhysics )
{
	if ( m_lastUpdate == gpGlobals->curtime )
		return;
	m_lastUpdate = gpGlobals->curtime;
	if ( m_debugNative && cl_mdl44_ragdoll_debug.GetBool() && gpGlobals->curtime >= m_nextDebugTime )
	{
		const Vector origin = GetRagdollOrigin();
		Msg( "MDL 44 ragdoll root: time %.2f position %.1f %.1f %.1f\n", gpGlobals->curtime, origin.x, origin.y, origin.z );
		m_nextDebugTime = gpGlobals->curtime + 1.0f;
	}
	m_allAsleep = RagdollIsAsleep( m_ragdoll );
	if ( m_allAsleep )
	{
		// NOTE: This is the bbox of the ragdoll's physics
		// It's not always correct to use for culling, but it sure beats 
		// using the radius box!
		Vector origin = GetRagdollOrigin();
		RagdollComputeExactBbox( m_ragdoll, origin, m_mins, m_maxs );
		m_mins -= origin;
		m_maxs -= origin;
	}
	else
	{
		m_mins.Init(-m_radius,-m_radius,-m_radius);
		m_maxs.Init(m_radius,m_radius,m_radius);
	}
}

void CRagdoll::DrawWireframe()
{
	IMaterial *pWireframe = materials->FindMaterial("shadertest/wireframevertexcolor", NULL);

	int i;
	matrix3x4_t matrix;
	for ( i = 0; i < m_ragdoll.listCount; i++ )
	{
		static color32 debugColor = {0,255,255,0};

		// draw the actual physics positions, not the cleaned up animation position
		m_ragdoll.list[i].pObject->GetPositionMatrix( matrix );
		const CPhysCollide *pCollide = m_ragdoll.list[i].pObject->GetCollide();
		engine->DebugDrawPhysCollide( pCollide, pWireframe, matrix, debugColor );
	}

#if RAGDOLL_VISUALIZE
	for ( i = 0; i < m_ragdoll.listCount; i++ )
	{
		static color32 debugColor = {255,0,0,0};

		const CPhysCollide *pCollide = m_ragdoll.list[i].pObject->GetCollide();
		engine->DebugDrawPhysCollide( pCollide, pWireframe, m_savedBone1[m_ragdoll.boneIndex[i]].matrix, debugColor );
	}
	for ( i = 0; i < m_ragdoll.listCount; i++ )
	{
		static color32 debugColor = {0,255,0,0};

		const CPhysCollide *pCollide = m_ragdoll.list[i].pObject->GetCollide();
		engine->DebugDrawPhysCollide( pCollide, pWireframe, m_savedBone2[m_ragdoll.boneIndex[i]].matrix, debugColor );
	}
#endif
}


IRagdoll *CreateRagdoll( C_BaseEntity *ent, studiohdr_t *pstudiohdr, const Vector &forceVector, int forceBone, matrix3x4_t *pPrevBones, matrix3x4_t *pBoneToWorld, float dt )
{
	CRagdoll *pRagdoll = new CRagdoll;
	pRagdoll->Init( ent, pstudiohdr, forceVector, forceBone, pPrevBones, pBoneToWorld, dt );

	if ( !pRagdoll->IsValid() )
	{
		Msg("Bad ragdoll for %s\n", pstudiohdr ? pstudiohdr->name : modelinfo->GetModelName( ent->GetModel() ) );
		delete pRagdoll;
		pRagdoll = NULL;
	}
	return pRagdoll;
}

template<class Type, int COUNT>
CUtlFixedLinkedList< typename CInterpolatedVarArray<Type,COUNT>::CInterpolatedVarEntry >	CInterpolatedVarArray<Type,COUNT>::m_VarHistory;


class C_ServerRagdoll : public C_BaseAnimating
{
public:
	DECLARE_CLASS( C_ServerRagdoll, C_BaseAnimating );
	DECLARE_CLIENTCLASS();
	DECLARE_INTERPOLATION();


	C_ServerRagdoll( void )
	{
		m_elementCount = 0;

		AddVar( m_ragPos, &m_iv_ragPos, LATCH_SIMULATION_VAR | EXCLUDE_AUTO_LATCH );
		AddVar( m_ragAngles, &m_iv_ragAngles, LATCH_SIMULATION_VAR | EXCLUDE_AUTO_LATCH );
	}

	/*
	enum
	{
		RAGDOLL_OUTPUT,
		RAGDOLL_PREVIOUS,

		NUM_RAGDOLL_HISTORIES,
	};
	*/

	// Incoming from network
	Vector		m_ragPos[RAGDOLL_MAX_ELEMENTS];
	QAngle		m_ragAngles[RAGDOLL_MAX_ELEMENTS];

	//Vector		m_ragPosHistory[ NUM_RAGDOLL_HISTORIES ][RAGDOLL_MAX_ELEMENTS];
	//float		m_ragAnglesHistory[ NUM_RAGDOLL_HISTORIES ][RAGDOLL_MAX_ELEMENTS*3];
	CInterpolatedVarArray< Vector, RAGDOLL_MAX_ELEMENTS >	m_iv_ragPos;
	CInterpolatedVarArray< QAngle, RAGDOLL_MAX_ELEMENTS >	m_iv_ragAngles;

	int			m_elementCount;
	int			m_boneIndex[RAGDOLL_MAX_ELEMENTS];

	virtual void PostDataUpdate( DataUpdateType_t updateType )
	{
		BaseClass::PostDataUpdate( updateType );

		m_iv_ragPos.NoteChanged( this, LATCH_SIMULATION_VAR, gpGlobals->curtime );
		m_iv_ragAngles.NoteChanged( this, LATCH_SIMULATION_VAR, gpGlobals->curtime );
	}

	virtual int InternalDrawModel( int flags )
	{
		if ( vcollide_wireframe.GetBool() )
		{
			vcollide_t *pCollide = modelinfo->GetVCollide( GetModelIndex() );
			IMaterial *pWireframe = materials->FindMaterial("shadertest/wireframevertexcolor", NULL);

			matrix3x4_t matrix;
			for ( int i = 0; i < m_elementCount; i++ )
			{
				static color32 debugColor = {0,255,255,0};

				AngleMatrix( m_ragAngles[i], m_ragPos[i], matrix );
				engine->DebugDrawPhysCollide( pCollide->solids[i], pWireframe, matrix, debugColor );
			}
		}
		return BaseClass::InternalDrawModel( flags );
	}


	virtual bool OnNewModel( void )
	{
		if ( !BaseClass::OnNewModel() ) return false;

		// Physical element indices belong to this model's PHY and skeleton.
		// Never keep the previous mapping when the model changes.
		m_elementCount = 0;
		m_iv_ragPos.SetMaxCount( 0 );
		m_iv_ragAngles.SetMaxCount( 0 );
		vcollide_t *pCollide = modelinfo->GetVCollide( GetModelIndex() );
		if ( !pCollide )
		{
			Warning( "C_ServerRagdoll::InitModel: %s missing vcollide data\n", modelinfo->GetModelName( GetModel() ) );
			return true;
		}
		studiohdr_t *hdr = NULL;
		const bool native = ResolveClientStudioHeader( GetModel(), modelinfo, g_pClientMdl44ModelInfo, hdr );
		if ( !native && !hdr ) return false;
		m_elementCount = RagdollExtractBoneIndices( m_boneIndex, hdr, pCollide,
			native ? GetModel() : NULL, native ? g_pClientMdl44ModelInfo : NULL );
		if ( native )
			DevMsg( 1, "MDL 44 server ragdoll bones: %s, %d bodies\n", modelinfo->GetModelName( GetModel() ), m_elementCount );
		m_iv_ragPos.SetMaxCount( m_elementCount );
		m_iv_ragAngles.SetMaxCount( m_elementCount );
		return true;
	}

	// Server ragdolls change pose through physics even when their model has
	// only a single animation frame. Keep their shadow texture up to date.
	virtual ShadowType_t ShadowCastType()
	{
		ShadowType_t type = BaseClass::ShadowCastType();
		return type == SHADOWS_RENDER_TO_TEXTURE ? SHADOWS_RENDER_TO_TEXTURE_DYNAMIC : type;
	}

	virtual bool HasStudio44PhysicsBones() const { return m_elementCount > 0; }
	virtual bool GetStudio44PhysicsBones( matrix3x4_t *bones, bool *simulated, int count )
	{
		if ( !bones || !simulated || m_elementCount <= 0 ) return false;
		for ( int i=0; i<m_elementCount; ++i )
		{
			const int bone=m_boneIndex[i];
			if ( bone<0 || bone>=count ) continue;
			AngleMatrix( m_ragAngles[i], m_ragPos[i], bones[bone] );
			simulated[bone]=true;
		}
		return true;
	}

	studiovisible_t TestVisibility( void )
	{
		// FIXME: Use WorldSpaceSurroundingMins
		Vector boxmins, boxmaxs;
		WorldSpaceAABB( &boxmins, &boxmaxs );
		Vector vecDelta;
		VectorSubtract( m_ragPos[0], GetAbsOrigin(), vecDelta );
		boxmins += vecDelta;
		boxmaxs += vecDelta;

		if ( engine->CullBox( boxmins, boxmaxs ) )
			return VIS_NOT_VISIBLE;

		return VIS_IS_VISIBLE;
	}

	void GetRenderBounds( Vector& theMins, Vector& theMaxs )
	{
		theMins = EntitySpaceMins();
		theMaxs = EntitySpaceMaxs();
	}

	virtual void BuildTransformations( Vector *pos, Quaternion q[], const matrix3x4_t &cameraTransform )
	{
		studiohdr_t *hdr = GetModelPtr();
		if ( !hdr )
		{
			return;
		}
		matrix3x4_t bonematrix;
		bool boneSimulated[MAXSTUDIOBONES];

		// no bones have been simulated
		memset( boneSimulated, 0, sizeof(boneSimulated) );
		mstudiobone_t *pbones = hdr->pBone( 0 );
		int i;

		for ( i = 0; i < m_elementCount; i++ )
		{
			int index = m_boneIndex[i];
			if ( index >= 0 )
			{
				boneSimulated[index] = true;
				matrix3x4_t &matrix = m_CachedBones[ index ];

				AngleMatrix( m_ragAngles[i], m_ragPos[i], matrix );
			}
		}
		for ( i = 0; i < hdr->numbones; i++ ) 
		{
			// BUGBUG: Merge this code with the code in c_baseanimating somehow!!!
			// animate all non-simulated bones
			if ( boneSimulated[i] )
			{
				continue;
			}
			else if (CalcProceduralBone( hdr, i, m_CachedBones.Base() ))
			{
				continue;
			}
			else
			{
				QuaternionMatrix( q[i], bonematrix );

				bonematrix[0][3] = pos[i][0];
				bonematrix[1][3] = pos[i][1];
				bonematrix[2][3] = pos[i][2];

				if (pbones[i].parent == -1) 
				{
					ConcatTransforms( cameraTransform, bonematrix, m_CachedBones[i] );

					// Apply client-side effects to the transformation matrix
					// CL_FxTransform( this, pBoneToWorld[i] );
				} 
				else 
				{
					ConcatTransforms( m_CachedBones[pbones[i].parent], bonematrix, m_CachedBones[i] );
				}
			}
		}
	}

	IPhysicsObject *GetElement( int elementNum ) 
	{ 
		return NULL;
	}

private:
	C_ServerRagdoll( const C_ServerRagdoll & );
};

EXTERN_RECV_TABLE(DT_Ragdoll);
IMPLEMENT_CLIENTCLASS_DT(C_ServerRagdoll, DT_Ragdoll, CRagdollProp)
	RecvPropArray(RecvPropQAngles(RECVINFO(m_ragAngles[0])), m_ragAngles),
	RecvPropArray(RecvPropVector(RECVINFO(m_ragPos[0])), m_ragPos),
END_RECV_TABLE()

// Orange Box normal dissolve. The networked ragdoll already has the
// interpolated physics bones, including those from later MDL versions.
class C_EntityDissolve : public C_BaseEntity
{
	DECLARE_CLASS( C_EntityDissolve, C_BaseEntity );
public:
	DECLARE_CLIENTCLASS();
	EHANDLE m_hSubject;
	float m_flStartTime;
	CSmartPtr<CSimpleEmitter> m_emitter;

	void OnDataChanged( DataUpdateType_t type )
	{
		BaseClass::OnDataChanged( type );
		if ( type == DATA_UPDATE_CREATED )
			SetNextClientThink( CLIENT_THINK_ALWAYS );
	}

	void ClientThink()
	{
		C_BaseEntity *subject = m_hSubject.Get();
		float age = gpGlobals->curtime - m_flStartTime;
		if ( !subject || subject->IsDormant() || age < 0 || age >= 2.0f ) return;

		C_ServerRagdoll *rag = dynamic_cast<C_ServerRagdoll *>(subject);
		int count = rag ? rag->m_elementCount : 1;
		if ( count <= 0 ) return;
		if ( !m_emitter )
		{
			m_emitter = CSimpleEmitter::Create( "C_EntityDissolve" );
			if ( !m_emitter ) return;
			DevMsg( 2, "Dissolve emitter: %d parts\n", count );
		}
		m_emitter->SetSortOrigin( subject->WorldSpaceCenter() );
		PMaterialHandle spark = m_emitter->GetPMaterial( "effects/spark" );
		PMaterialHandle glow = m_emitter->GetPMaterial( "effects/combinemuzzle2" );
		const float scale = clamp( age, 0.0f, 1.0f );
		const int glows = (int)(3 * scale);
		for ( int i = 0; i < count; ++i )
		{
			Vector pos = rag ? rag->m_ragPos[i] : subject->WorldSpaceCenter();
			for ( int j = -2; j < glows; ++j )
			{
				bool isSpark = j < 0;
				if ( isSpark && random->RandomInt( 0, 2 ) ) continue;
				Vector offset;
				offset.Random( -3.0f, 3.0f );
				float life = isSpark ? random->RandomFloat( 0.4f, 0.5f ) : 0.1f;
				float size = isSpark ? random->RandomFloat( 4, 6 ) : random->RandomFloat( 8, 12 );
				SimpleParticle *p = m_emitter->AddSimpleParticle( isSpark ? spark : glow, pos + offset,
					life, (byte)max( 1.0f, size * scale ) );
				if ( !p ) return;
				p->m_vecVelocity.Init( random->RandomFloat(-4,4), random->RandomFloat(-4,4),
					isSpark ? random->RandomFloat(16,64) : random->RandomFloat(-64,128) );
				p->m_flRoll = random->RandomFloat( 0, 360 );
				p->m_flRollDelta = random->RandomFloat( -8, 8 );
				p->m_uchColor[0] = p->m_uchColor[1] = p->m_uchColor[2] = 255;
				p->m_uchEndSize = p->m_uchEndAlpha = 0;
			}
		}
		SetNextClientThink( gpGlobals->curtime + 1.0f / 30.0f );
	}
};

IMPLEMENT_CLIENTCLASS_DT( C_EntityDissolve, DT_EntityDissolve, CEntityDissolve )
	RecvPropEHandle( RECVINFO( m_hSubject ) ),
	RecvPropTime( RECVINFO( m_flStartTime ) ),
END_RECV_TABLE()

#define ATTACH_INTERP_TIME	0.2
class C_ServerRagdollAttached : public C_ServerRagdoll
{
	DECLARE_CLASS( C_ServerRagdollAttached, C_ServerRagdoll );
public:
	C_ServerRagdollAttached( void ) 
	{
		m_bFollowing = false;
		m_followTime = 0.0f;
		m_hasPoseTarget = false;
		m_poseOffset.Init();
		m_vecOffset.Init();
	}
	DECLARE_CLIENTCLASS();

	// Calculate the attachment correction from the simulated bones. Apply it
	// after the remaining bones are built, as in SE2007.
	virtual bool GetStudio44PhysicsBones( matrix3x4_t *bones, bool *simulated, int count )
	{
		if ( !BaseClass::GetStudio44PhysicsBones( bones, simulated, count ) )
			return false;

		float frac = RemapVal( gpGlobals->curtime, m_followTime, m_followTime + ATTACH_INTERP_TIME, 0, 1 );
		Vector offset = m_vecOffset * (1.0f - clamp( frac, 0.0f, 1.0f ));
		m_hasPoseTarget = false;
		C_BaseAnimating *follow = IsFollowingEntity() ? FindFollowedEntity() : NULL;
		if ( follow && follow != this && m_ragdollAttachedObjectIndex >= 0 &&
			m_ragdollAttachedObjectIndex < m_elementCount && m_boneIndexAttached >= 0 &&
			m_boneIndexAttached < MAXSTUDIOBONES )
		{
			const int attachedBone = m_boneIndex[m_ragdollAttachedObjectIndex];
			int followBoneCount = 0;
			StudioFormat::Header followHeader;
			studiohdr_t *legacyFollow = NULL;
			if ( ResolveClientStudioHeader( follow->GetModel(), modelinfo, g_pClientMdl44ModelInfo, legacyFollow ) )
			{
				if ( modelinfo->GetStudioHeader( follow->GetModel(), followHeader ) )
					followBoneCount = followHeader.numbones;
			}
			else if ( legacyFollow )
				followBoneCount = legacyFollow->numbones;
			if ( attachedBone >= 0 && attachedBone < count && simulated[attachedBone] &&
				m_boneIndexAttached < followBoneCount &&
				follow->SetupBones( NULL, -1, BONE_USED_BY_ANYTHING, gpGlobals->curtime ) )
			{
				matrix3x4_t followBone;
				follow->GetCachedBoneMatrix( m_boneIndexAttached, followBone );
				Vector target, ragOrigin;
				VectorTransform( m_attachmentPointBoneSpace, followBone, target );
				VectorTransform( m_attachmentPointRagdollSpace, bones[attachedBone], ragOrigin );
				offset = target - ragOrigin;
				m_poseTarget = target;
				m_hasPoseTarget = true;
				m_vecOffset = offset;
			}
		}
		m_poseOffset = offset;
		return true;
	}

	virtual void AdjustStudio44PhysicsPose( matrix3x4_t *bones, int count )
	{
		if ( m_hasPoseTarget ) SetAbsOrigin( m_poseTarget );
		for ( int i = 0; i < count; ++i )
		{
			Vector position;
			MatrixGetColumn( bones[i], 3, position );
			position += m_poseOffset;
			MatrixSetColumn( position, 3, bones[i] );
		}
	}

	virtual void BuildTransformations( Vector *pos, Quaternion q[], const matrix3x4_t& cameraTransform )
	{
		VPROF_BUDGET( "C_ServerRagdollAttached::SetupBones", VPROF_BUDGETGROUP_OTHER_ANIMATION );

		studiohdr_t *hdr = GetModelPtr();
		if ( !hdr )
			return;

		float frac = RemapVal( gpGlobals->curtime, m_followTime, m_followTime+ATTACH_INTERP_TIME, 0, 1 );
		frac = clamp( frac, 0, 1 );
		// interpolate offset over some time
		Vector offset = m_vecOffset * (1-frac);

		C_BaseAnimating *follow = NULL;
		Vector worldOrigin;
		worldOrigin.Init();

		if ( IsFollowingEntity() )
		{
			follow = FindFollowedEntity();
			Assert( follow != this );
			if ( follow )
			{
				follow->SetupBones( NULL, -1, BONE_USED_BY_ANYTHING, gpGlobals->curtime );

				matrix3x4_t boneToWorld;
				follow->GetCachedBoneMatrix( m_boneIndexAttached, boneToWorld );
				VectorTransform( m_attachmentPointBoneSpace, boneToWorld, worldOrigin );
			}
				
		}
		BaseClass::BuildTransformations( pos, q, cameraTransform );

		if ( follow )
		{
			int index = m_boneIndex[m_ragdollAttachedObjectIndex];
			matrix3x4_t &matrix = m_CachedBones[ index ];
			Vector ragOrigin;
			VectorTransform( m_attachmentPointRagdollSpace, matrix, ragOrigin );
			offset = worldOrigin - ragOrigin;
			// fixes culling
			SetAbsOrigin( worldOrigin );
			m_vecOffset = offset;
		}

		for ( int i = 0; i < hdr->numbones; i++ )
		{
			Vector pos;
			matrix3x4_t &matrix = m_CachedBones[ i ];
			MatrixGetColumn( matrix, 3, pos );
			pos += offset;
			MatrixSetColumn( pos, 3, matrix );
		}
	}
	void OnDataChanged( DataUpdateType_t updateType );

	Vector		m_attachmentPointBoneSpace;
	Vector		m_vecOffset;
	Vector		m_attachmentPointRagdollSpace;
	int			m_ragdollAttachedObjectIndex;
	int			m_boneIndexAttached;
	float		m_followTime;
	bool		m_bFollowing;
	Vector		m_poseOffset, m_poseTarget;
	bool		m_hasPoseTarget;
private:
	C_ServerRagdollAttached( const C_ServerRagdollAttached & );
};

EXTERN_RECV_TABLE(DT_Ragdoll_Attached);
IMPLEMENT_CLIENTCLASS_DT(C_ServerRagdollAttached, DT_Ragdoll_Attached, CRagdollPropAttached)
	RecvPropInt( RECVINFO( m_boneIndexAttached ) ),
	RecvPropInt( RECVINFO( m_ragdollAttachedObjectIndex ) ),
	RecvPropVector(RECVINFO(m_attachmentPointBoneSpace) ),
	RecvPropVector(RECVINFO(m_attachmentPointRagdollSpace) ),
END_RECV_TABLE()

void C_ServerRagdollAttached::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );

	if ( m_bFollowing != IsFollowingEntity() )
	{
		if ( m_bFollowing )
		{
			m_followTime = gpGlobals->curtime;
		}
		m_bFollowing = IsFollowingEntity();
	}
}
