// Shared client/server ray tracing for validated MDL 44 hitboxes.
#ifndef GAME_SHARED_STUDIO44_TRACE_H
#define GAME_SHARED_STUDIO44_TRACE_H
#include "imdl44modelinfo.h"
#include "vphysics_interface.h"

// The legacy studio tracer owns the ray/OBB intersection implementation.
extern int Studio_ClipRayToHitbox( const Ray_t &ray, mstudiobbox_t *box, matrix3x4_t &matrix, trace_t &trace );

static bool Studio44_TraceHitboxes( IMdl44ModelInfo *info, const model_t *model, int hitboxSet,
    const matrix3x4_t &entityToWorld, float time, int sequence, float cycle, const float *pose, unsigned int poseCount,
    const Studio44Layer *layers, unsigned int layerCount, const float *controllers, unsigned int controllerCount, IPhysicsSurfaceProps *surfaceProps,
    const Ray_t &ray, unsigned int fContentsMask, trace_t &tr )
{
	if ( !ray.m_IsRay ) return false; // Hull traces still use vcollide.
	const char *setName; int boxCount;
	if ( !info->HitboxSet( model, hitboxSet, setName, boxCount ) || boxCount <= 0 ) return false;
	Assert( ray.m_StartOffset == vec3_origin );
	matrix3x4_t localBones[MAXSTUDIOBONES], worldBones[MAXSTUDIOBONES];
	unsigned int boneCount=0;
	if ( !info->BoneTransforms( model, time, sequence, cycle,
		pose, poseCount, layers, layerCount, controllers, controllerCount,
		&localBones[0][0][0], MAXSTUDIOBONES, boneCount ) ) return false;
	for ( unsigned int i=0; i<boneCount; ++i )
		ConcatTransforms( entityToWorld, localBones[i], worldBones[i] );

	trace_t result=tr; result.fraction=1.0f; result.startsolid=false;
	int hitIndex=-1, hitSide=-1, hitBone=-1, hitGroup=0, hitContents=0, hitPhysics=0;
	const char *hitSurface=NULL;
	for ( int i=0; i<boxCount; ++i )
	{
		Studio44::hitbox_t nativeBox; const char *boxName, *surface; int contents, physicsBone;
		if ( !info->Hitbox( model, hitboxSet, i, nativeBox, boxName ) ||
			nativeBox.bone<0 || static_cast<unsigned int>(nativeBox.bone)>=boneCount ||
			!info->BoneCollisionInfo( model, nativeBox.bone, contents, surface ) ||
			!info->PhysicsBone( model, nativeBox.bone, physicsBone ) ) return false;
		if ( !(contents & fContentsMask) ) continue;
		mstudiobbox_t box={}; box.bone=nativeBox.bone; box.group=nativeBox.group;
		box.bbmin.Init(nativeBox.mins[0],nativeBox.mins[1],nativeBox.mins[2]);
		box.bbmax.Init(nativeBox.maxs[0],nativeBox.maxs[1],nativeBox.maxs[2]);
		int side=Studio_ClipRayToHitbox( ray, &box, worldBones[nativeBox.bone], result );
		if ( side>=0 )
		{ hitIndex=i; hitSide=side; hitBone=nativeBox.bone; hitGroup=nativeBox.group; hitContents=contents; hitPhysics=physicsBone; hitSurface=surface; }
	}
	if ( hitIndex>=0 )
	{
		result.endpos=ray.m_Start+result.fraction*ray.m_Delta;
		result.hitbox=hitIndex; result.hitgroup=hitGroup; result.contents=hitContents | CONTENTS_HITBOX;
		result.physicsbone=hitPhysics;
		const int axis=hitSide>=3 ? hitSide-3 : hitSide; const float sign=hitSide>=3 ? 1.0f : -1.0f;
		for ( int row=0; row<3; ++row ) result.plane.normal[row]=sign*worldBones[hitBone][row][axis];
		result.plane.dist=DotProduct( result.endpos, result.plane.normal ); result.plane.type=3;
		result.surface.name="**studio**"; result.surface.flags=SURF_HITBOX;
		result.surface.surfaceProps=surfaceProps->GetSurfaceIndex( hitSurface );
	}
	tr=result;
	return true;
}
#endif
