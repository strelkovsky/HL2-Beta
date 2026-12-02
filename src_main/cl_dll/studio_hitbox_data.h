// Shared hitbox bounds and bone transforms for client studio models.
#ifndef CLIENT_STUDIO_HITBOX_DATA_H
#define CLIENT_STUDIO_HITBOX_DATA_H

#include "bone_setup.h"
#include "engine/ivmodelinfo.h"
#include "imdl44modelinfo.h"
#include "client_studio_header.h"

extern IMdl44ModelInfo *g_pClientMdl44ModelInfo;

// Copy hitbox bounds and their world-space bone matrices for either studio format.
struct ClientStudioHitboxData
{
	Vector mins, maxs;
	matrix3x4_t boneToWorld;
};

static bool CollectClientStudioHitboxes( C_BaseAnimating *animating, ClientStudioHitboxData *boxes, int &count )
{
	if ( !animating || !animating->GetModel() ) return false;
	const model_t *model = animating->GetModel();
	const int mask = BONE_USED_BY_HITBOX | BONE_USED_BY_ATTACHMENT;
	studiohdr_t *header;
	if ( ResolveClientStudioHeader( model, modelinfo, g_pClientMdl44ModelInfo, header ) )
	{
		Studio44::studiohdr_t header; const char *name; int boxCount;
		if ( !g_pClientMdl44ModelInfo->GetStudioHeader( model, header ) ||
			header.numbones <= 0 || header.numbones > MAXSTUDIOBONES ||
			!g_pClientMdl44ModelInfo->HitboxSet( model, animating->m_nHitboxSet, name, boxCount ) ||
			boxCount <= 0 || boxCount > MAXSTUDIOBONES ) return false;
		matrix3x4_t bones[MAXSTUDIOBONES];
		C_BaseAnimating::PushAllowBoneAccess( true, true );
		const bool ready = animating->SetupBones( bones, MAXSTUDIOBONES, mask, gpGlobals->curtime );
		C_BaseAnimating::PopBoneAccess();
		if ( !ready ) return false;
		for ( int i=0; i<boxCount; ++i )
		{
			Studio44::hitbox_t box;
			if ( !g_pClientMdl44ModelInfo->Hitbox( model, animating->m_nHitboxSet, i, box, name ) ||
				box.bone < 0 || box.bone >= header.numbones ) return false;
			boxes[i].mins.Init(box.mins[0],box.mins[1],box.mins[2]);
			boxes[i].maxs.Init(box.maxs[0],box.maxs[1],box.maxs[2]);
			MatrixCopy( bones[box.bone], boxes[i].boneToWorld );
		}
		count = boxCount; return true;
	}
	if ( !header || animating->m_nHitboxSet < 0 || animating->m_nHitboxSet >= header->numhitboxsets ) return false;
	mstudiohitboxset_t *set = header->pHitboxSet( animating->m_nHitboxSet );
	if ( !set || set->numhitboxes <= 0 || set->numhitboxes > MAXSTUDIOBONES ) return false;
	studiocache_t *cache = Studio_GetBoneCache( header, animating->GetSequence(), animating->m_flAnimTime,
		animating->GetAbsAngles(), animating->GetAbsOrigin(), mask );
	if ( !cache )
	{
		matrix3x4_t bones[MAXSTUDIOBONES];
		C_BaseAnimating::PushAllowBoneAccess( true, true );
		const bool ready = animating->SetupBones( bones, MAXSTUDIOBONES, mask, gpGlobals->curtime );
		C_BaseAnimating::PopBoneAccess();
		if ( !ready ) return false;
		cache = Studio_SetBoneCache( header, animating->GetSequence(), animating->m_flAnimTime,
			animating->GetAbsAngles(), animating->GetAbsOrigin(), mask, bones );
	}
	if ( !cache ) return false;
	matrix3x4_t *bones[MAXSTUDIOBONES];
	Studio_LinkHitboxCache( bones, cache, header, set );
	for ( int i=0; i<set->numhitboxes; ++i )
	{
		mstudiobbox_t *box = set->pHitbox(i);
		if ( !bones[i] ) return false;
		boxes[i].mins = box->bbmin; boxes[i].maxs = box->bbmax;
		MatrixCopy( *bones[i], boxes[i].boneToWorld );
	}
	count = set->numhitboxes; return true;
}

#endif
