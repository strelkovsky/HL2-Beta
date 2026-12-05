//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "ragdoll_shared.h"
#include "ragdoll_collision_rules.h"
#include "imdl44modelinfo.h"
#include "bone_setup.h"
#include "vphysics/constraints.h"
#include "vcollide_parse.h"
#include "vphysics_interface.h"

// The old VPhysics interface has per-object exclusions instead of the model
// collision-set API used by SE2007. Translate the PHY pairs into those filters.
class CRagdollCollisionRuleParser : public IVPhysicsKeyHandler
{
public:
    virtual void SetDefaults(void *) { rules.Reset(); }
    virtual void ParseKeyValue(void *, const char *key, const char *value)
    {
        if (!Q_stricmp(key,"selfcollisions")) rules.SetSelfCollisions(atoi(value)!=0);
        else if (!Q_stricmp(key,"collisionpair") && !rules.AddPair(value))
            Warning("Invalid ragdoll collision pair '%s'\n",value);
    }
    RagdollCollisionRules rules;
};

static bool RagdollCreateObjects( IPhysicsCollision *pPhysCollision, IPhysicsEnvironment *pPhysEnv, IPhysicsSurfaceProps *pSurfaceDatabase, ragdoll_t &ragdoll, const ragdollparams_t &params )
{
	ragdoll.listCount = 0;
	ragdoll.pGroup = NULL;
	memset( ragdoll.list, 0, sizeof(ragdoll.list) );
	if ( !pPhysCollision || !pPhysEnv || !pSurfaceDatabase || !params.pCurrentBones || !params.pPrevBones ||
		!params.pCollide || !params.pCollide->pKeyValues || params.pCollide->solidCount <= 0 ||
		params.pCollide->solidCount > RAGDOLL_MAX_ELEMENTS || (!params.pStudioHdr && !params.pNativeModelInfo) )
		return false;

	int boneCount = params.pStudioHdr ? params.pStudioHdr->numbones : 0;
	if ( params.pNativeModelInfo )
	{
		Studio44::studiohdr_t header;
		if ( !params.pNativeModel || !params.pNativeModelInfo->GetStudioHeader( params.pNativeModel, header ) ) return false;
		boneCount = header.numbones;
	}
	if ( boneCount <= 0 || boneCount > MAXSTUDIOBONES ) return false;

	IVPhysicsKeyParser *pParse = pPhysCollision->VPhysicsKeyParserCreate( params.pCollide->pKeyValues );
	if ( !pParse ) return false;
	ragdoll.pGroup = pPhysEnv->CreateConstraintGroup();
	bool valid = ragdoll.pGroup != NULL;
	bool hasCollisionRules = false;
	CRagdollCollisionRuleParser collisionRules;
	while ( valid && !pParse->Finished() )
	{
		const char *pBlock = pParse->GetCurrentBlockName();
		if ( !strcmpi( pBlock, "solid" ) )
		{
			solid_t solid;
			// collisions off by default
			pParse->ParseSolid( &solid, NULL );
			if ( solid.index >= 0 && solid.index < params.pCollide->solidCount)
			{
				if ( ragdoll.listCount != solid.index ) { valid = false; break; }
				int boneIndex = params.pNativeModelInfo ? params.pNativeModelInfo->FindBone( params.pNativeModel, solid.name ) : Studio_BoneIndexByName( params.pStudioHdr, solid.name );
				ragdoll.boneIndex[ragdoll.listCount] = boneIndex;

				if ( boneIndex >= 0 && boneIndex < boneCount )
				{
					solid.params.rotInertiaLimit = params.pNativeModelInfo ? 0.1f : 0.5f;
					solid.params.pGameData = params.pGameData;
					int surfaceData = pSurfaceDatabase->GetSurfaceIndex( solid.surfaceprop );
					
					if ( surfaceData < 0 )
						surfaceData = pSurfaceDatabase->GetSurfaceIndex( "default" );

					solid.params.pName = params.pNativeModelInfo ? params.pNativeModelInfo->OriginalName( params.pNativeModel ) : params.pStudioHdr->name;
					ragdoll.list[ragdoll.listCount].pObject = pPhysEnv->CreatePolyObject( params.pCollide->solids[solid.index], surfaceData, vec3_origin, vec3_angle, &solid.params );
					if ( !ragdoll.list[ragdoll.listCount].pObject ) { valid = false; break; }
					ragdoll.list[ragdoll.listCount].pObject->SetPositionMatrix( params.pCurrentBones[boneIndex], true );
					ragdoll.list[ragdoll.listCount].parentIndex = -1;

					ragdoll.listCount++;
				}
				else
				{
					Msg( "CRagdollProp::CreateObjects:  Couldn't Lookup Bone %s\n",
						solid.name );
					valid = false;
				}
			}
		}
		else if ( !strcmpi( pBlock, "ragdollconstraint" ) )
		{
			constraint_ragdollparams_t constraint;
			pParse->ParseRagdollConstraint( &constraint, NULL );
			if ( constraint.childIndex >= 0 && constraint.childIndex < ragdoll.listCount && constraint.parentIndex >= 0 && constraint.parentIndex < ragdoll.listCount && constraint.childIndex != constraint.parentIndex )
			{
				Assert(constraint.childIndex<ragdoll.listCount);

				ragdollelement_t &childElement = ragdoll.list[constraint.childIndex];
				// save parent index
				childElement.parentIndex = constraint.parentIndex;

				if ( params.jointFrictionScale > 0 )
				{
					for ( int k = 0; k < 3; k++ )
					{
						constraint.axes[k].torque *= params.jointFrictionScale;
					}
				}
				// this parent/child pair is not usually a parent/child pair in the skeleton.  There
				// are often bones in between that are collapsed for simulation.  So we need to compute
				// the transform.
				if ( params.pNativeModelInfo )
				{
					if ( !params.pNativeModelInfo->BoneToBoneTransform( params.pNativeModel, ragdoll.boneIndex[constraint.childIndex], ragdoll.boneIndex[constraint.parentIndex], &constraint.constraintToAttached[0][0] ) )
					{ valid = false; break; }
				}
				else Studio_CalcBoneToBoneTransform( params.pStudioHdr, ragdoll.boneIndex[constraint.childIndex], ragdoll.boneIndex[constraint.parentIndex], constraint.constraintToAttached );
				MatrixGetColumn( constraint.constraintToAttached, 3, childElement.originParentSpace );
				// UNDONE: We could transform the constraint limit axes relative to the bone space
				// using this data.  Do we need that feature?
				SetIdentityMatrix( constraint.constraintToReference );
				pPhysEnv->DisableCollisions( ragdoll.list[constraint.parentIndex].pObject, childElement.pObject );
				childElement.pConstraint = pPhysEnv->CreateRagdollConstraint( childElement.pObject, ragdoll.list[constraint.parentIndex].pObject, ragdoll.pGroup, constraint );
				if ( !childElement.pConstraint ) { valid = false; break; }
			}
			else { valid = false; break; }
		}
		else if ( !strcmpi( pBlock, "collisionrules" ) )
		{
			hasCollisionRules = true;
			pParse->ParseCustom( NULL, &collisionRules );
		}
		else
		{
			pParse->SkipBlock();
		}
	}
	pPhysCollision->VPhysicsKeyParserDestroy( pParse );
	if ( !valid || ragdoll.listCount != params.pCollide->solidCount )
	{
		RagdollClearCollisionPairs( pPhysEnv, ragdoll );
		for ( int i=0; i<ragdoll.listCount; ++i )
			if ( ragdoll.list[i].pConstraint ) pPhysEnv->DestroyConstraint( ragdoll.list[i].pConstraint );
		for ( int i=0; i<ragdoll.listCount; ++i )
			if ( ragdoll.list[i].pObject ) pPhysEnv->DestroyObject( ragdoll.list[i].pObject );
		if ( ragdoll.pGroup ) pPhysEnv->DestroyConstraintGroup( ragdoll.pGroup );
		ragdoll.pGroup=NULL; ragdoll.listCount=0;
		return false;
	}
	if ( hasCollisionRules ) RagdollApplyCollisionRules( pPhysEnv, ragdoll, collisionRules.rules );

	return true;
}

void RagdollActivate( ragdoll_t &ragdoll )
{
	for ( int i = 0; i < ragdoll.listCount; i++ )
	{
		// now that the relationships are set, activate the collision system
		ragdoll.list[i].pObject->EnableCollisions( true );
		ragdoll.list[i].pObject->Wake();
	}
	if ( ragdoll.pGroup )
	{
		ragdoll.pGroup->Activate();
	}
}


bool RagdollCreate( ragdoll_t &ragdoll, const ragdollparams_t &params, IPhysicsCollision *pPhysCollision, IPhysicsEnvironment *pPhysEnv, IPhysicsSurfaceProps *pSurfaceDatabase )
{
	if ( !RagdollCreateObjects( pPhysCollision, pPhysEnv, pSurfaceDatabase, ragdoll, params ) ) return false;

	if ( !ragdoll.listCount )
		return false;

	int forceBone = params.forceBoneIndex;
	
	int i;
	float totalMass = 0;
	for ( i = 0; i < ragdoll.listCount; i++ )
	{
		totalMass += ragdoll.list[i].pObject->GetMass();
	}
	totalMass = max(totalMass,1);

	// distribute half to the forced bone, half to the rest of the model
	Vector nudgeForce = params.forceVector;
	if ( forceBone >= 0 && forceBone < ragdoll.listCount )
	{
		nudgeForce *= 0.5;
		ragdoll.list[forceBone].pObject->ApplyForceCenter( nudgeForce );
	}
	else if ( params.forcePosition != vec3_origin )
	{
		for ( i = 0; i < ragdoll.listCount; i++ )
		{
			float scale = ragdoll.list[i].pObject->GetMass() / totalMass;
			ragdoll.list[i].pObject->ApplyForceOffset( scale * nudgeForce, params.forcePosition );
		}
		nudgeForce.Init();
	}

	if ( params.boneDt > 0.0f ) RagdollApplyAnimationAsVelocity( ragdoll, params.pPrevBones, params.pCurrentBones, params.boneDt );

	for ( i = 0; i < ragdoll.listCount; i++ )
	{
		float scale = ragdoll.list[i].pObject->GetMass() / totalMass;
		ragdoll.list[i].pObject->ApplyForceCenter( scale * nudgeForce );
		PhysSetGameFlags( ragdoll.list[i].pObject, FVPHYSICS_PART_OF_RAGDOLL );
	}
	return true;
}


void RagdollApplyAnimationAsVelocity( ragdoll_t &ragdoll, matrix3x4_t *pPrevBones, matrix3x4_t *pCurrentBones, float dt )
{
	for ( int i = 0; i < ragdoll.listCount; i++ )
	{
		Vector velocity;
		AngularImpulse angVel;
		int boneIndex = ragdoll.boneIndex[i];
		CalcBoneDerivatives( velocity, angVel, pPrevBones[boneIndex], pCurrentBones[boneIndex], dt );
		
		// VPhysics expects linear velocity in world space and angular velocity
		// in the local space of the simulated object, as in SE2007.
		AngularImpulse localAngVelocity;
		ragdoll.list[i].pObject->WorldToLocalVector( localAngVelocity, angVel );
		ragdoll.list[i].pObject->AddVelocity( &velocity, &localAngVelocity );
	}
}

void RagdollApplyAnimationAsVelocity( ragdoll_t &ragdoll, matrix3x4_t pBoneToWorld[] )
{
	for ( int i = 0; i < ragdoll.listCount; i++ )
	{
		matrix3x4_t inverse;
		MatrixInvert( pBoneToWorld[i], inverse );
		Quaternion q;
		Vector pos;
		MatrixAngles( inverse, q, pos );

		Vector velocity;
		float flSpin;

		Vector localVelocity;
		AngularImpulse localAngVelocity;

		QuaternionAxisAngle( q, localAngVelocity, flSpin );
		localAngVelocity *= flSpin;
		localVelocity = pos;

		// Convert linear velocity to world space; angular velocity stays local.
		ragdoll.list[i].pObject->LocalToWorldVector( velocity, localVelocity );
		ragdoll.list[i].pObject->AddVelocity( &velocity, &localAngVelocity );
	}
}


void RagdollDestroy( ragdoll_t &ragdoll )
{
	if ( !ragdoll.listCount )
		return;

	RagdollClearCollisionPairs( physenv, ragdoll );
	int i;
	for ( i = 0; i < ragdoll.listCount; i++ )
	{
		physenv->DestroyConstraint( ragdoll.list[i].pConstraint );
		ragdoll.list[i].pConstraint = NULL;
	}
	for ( i = 0; i < ragdoll.listCount; i++ )
	{
		physenv->DestroyObject( ragdoll.list[i].pObject );
		ragdoll.list[i].pObject = NULL;
	}
	physenv->DestroyConstraintGroup( ragdoll.pGroup );
	ragdoll.pGroup = NULL;
	ragdoll.listCount = 0;
}

// Parse the ragdoll and obtain the mapping from each physics element index to a bone index
// returns num phys elements
int RagdollExtractBoneIndices( int *boneIndexOut, studiohdr_t *pStudioHdr, vcollide_t *pCollide,
	const model_t *pNativeModel, IMdl44ModelInfo *pNativeModelInfo )
{
	if ( !boneIndexOut || !pCollide || !pCollide->pKeyValues || !physcollision ||
		( !pStudioHdr && !( pNativeModel && pNativeModelInfo ) ) )
		return 0;

	int elementCount = 0;
	IVPhysicsKeyParser *pParse = physcollision->VPhysicsKeyParserCreate( pCollide->pKeyValues );
	if ( !pParse )
		return 0;
	while ( !pParse->Finished() )
	{
		const char *pBlock = pParse->GetCurrentBlockName();
		if ( !strcmpi( pBlock, "solid" ) )
		{
			solid_t solid;
			pParse->ParseSolid( &solid, NULL );
			if ( solid.index >= 0 && solid.index < pCollide->solidCount)
			{
				if ( elementCount < RAGDOLL_MAX_ELEMENTS )
				{
					boneIndexOut[elementCount] = pNativeModelInfo && pNativeModel
						? pNativeModelInfo->FindBone( pNativeModel, solid.name )
						: Studio_BoneIndexByName( pStudioHdr, solid.name );
					elementCount++;
				}
			}
		}
		else
		{
			pParse->SkipBlock();
		}
	}
	physcollision->VPhysicsKeyParserDestroy( pParse );

	return elementCount;
}

bool RagdollGetBoneMatrix( const ragdoll_t &ragdoll, matrix3x4_t *pBoneToWorld, int objectIndex )
{
	if ( !pBoneToWorld || objectIndex < 0 || objectIndex >= ragdoll.listCount || objectIndex >= RAGDOLL_MAX_ELEMENTS )
		return false;
	const int boneIndex = ragdoll.boneIndex[objectIndex];
	if ( boneIndex < 0 || boneIndex >= MAXSTUDIOBONES )
		return false;

	const ragdollelement_t &element = ragdoll.list[objectIndex];
	// A restored ragdoll may be missing an object when its model has changed.
	if ( !element.pObject )
		return false;
	element.pObject->GetPositionMatrix( pBoneToWorld[boneIndex] );
	if ( element.parentIndex >= 0 && element.parentIndex < ragdoll.listCount && element.parentIndex < RAGDOLL_MAX_ELEMENTS )
	{
		// overwrite the position from physics to force rigid attachment
		// UNDONE: If we support other types of constraints (or multiple constraints per object)
		// make sure these don't fight !
		int parentBoneIndex = ragdoll.boneIndex[element.parentIndex];
		if ( parentBoneIndex < 0 || parentBoneIndex >= MAXSTUDIOBONES )
			return false;
		Vector out;
		VectorTransform( element.originParentSpace, pBoneToWorld[parentBoneIndex], out );
		MatrixSetColumn( out, 3, pBoneToWorld[boneIndex] );
	}

	return true;
}

void RagdollComputeExactBbox( const ragdoll_t &ragdoll, const Vector &origin, Vector &outMins, Vector &outMaxs )
{
	outMins = origin;
	outMaxs = origin;

	for ( int i = 0; i < ragdoll.listCount; i++ )
	{
		Vector mins, maxs;
		Vector objectOrg;
		QAngle objectAng;
		IPhysicsObject *pObject = ragdoll.list[i].pObject;
		pObject->GetPosition( &objectOrg, &objectAng );
		physcollision->CollideGetAABB( mins, maxs, pObject->GetCollide(), objectOrg, objectAng );
		for ( int j = 0; j < 3; j++ )
		{
			if ( mins[j] < outMins[j] )
			{
				outMins[j] = mins[j];
			}
			if ( maxs[j] > outMaxs[j] )
			{
				outMaxs[j] = maxs[j];
			}
		}
	}
}

bool RagdollIsAsleep( const ragdoll_t &ragdoll )
{
	for ( int i = 0; i < ragdoll.listCount; i++ )
	{
		if ( !ragdoll.list[i].pObject->IsAsleep() )
			return false;
	}

	return true;
}
