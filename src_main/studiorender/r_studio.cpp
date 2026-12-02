//======== (C) Copyright 1999, 2000 Valve, L.L.C. All rights reserved. ========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// Purpose: 
//
// $Workfile:     $
// $Date:         $
// $NoKeywords: $
//=============================================================================
// r_studio.c: routines for setting up to draw 3DStudio models 
#include "studio.h"
#include "studio_vertex_view.h"
#include "studio_material_view.h"
#include "studio_material_search.h"
#include "studio_material_replacement.h"
#include "studio_mesh_upload.h"
#include "studio_mesh_build.h"
#include "optimize.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imesh.h"
#include "model_types.h"
#include "cstudiorender.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static_assert( sizeof( mstudiovertex_t ) == 64, "Unexpected studio 37 vertex layout" );

// garymcthack - this should go elsewhere
#define MAX_NUM_BONE_INDICES 4

void CStudioRender::ForcedMaterialOverride( IMaterial *newMaterial, OverrideType_t nOverrideType )
{
	m_pForcedMaterial = newMaterial;
	m_nForcedMaterialType = nOverrideType;
}

IMaterial* CStudioRender::R_StudioSetupSkin( int index, IMaterial **ppMaterials,  
	void /*IClientEntity*/ *pClientEntity )
{
	if( m_Config.bWireframe )
	{
		m_pMaterialSystem->Bind( m_pMaterialMRMWireframe );
		return m_pMaterialMRMWireframe;
	}

	if( m_Config.bShowEnvCubemapOnly )
	{
		m_pMaterialSystem->Bind( m_pMaterialModelEnvCubemap );
		return m_pMaterialModelEnvCubemap;
	}

	IMaterial *pMaterial;
	if ( !m_pForcedMaterial )
	{
		pMaterial = ppMaterials[index];
	}
	else
	{
		pMaterial = m_pForcedMaterial;
		if (m_nForcedMaterialType == OVERRIDE_BUILD_SHADOWS)
		{
			// Connect the original material up to the shadow building material
			// Also bind the original material so its proxies are in the correct state
			bool bFound;
			IMaterialVar *pOriginalMaterialVar = pMaterial->FindVar("$translucent_material", &bFound );
			Assert( bFound );
			IMaterial *pOriginalMaterial = ppMaterials[index];
			if (pOriginalMaterial && (pOriginalMaterial->IsTranslucent() || pOriginalMaterial->IsAlphaTested()))
			{
				m_pMaterialSystem->Bind( pOriginalMaterial, pClientEntity );
				pOriginalMaterialVar->SetMaterialValue( pOriginalMaterial );
			}
			else
			{
				pOriginalMaterialVar->SetMaterialValue( NULL );
			}
		}
	}

	if( !pMaterial )
	{
		Assert( 0 );
		return 0;
	}

	// Try to set the alpha based on the blend
	pMaterial->AlphaModulate( m_AlphaMod );

	// Try to set the color based on the colormod
	pMaterial->ColorModulate( m_ColorMod[0], m_ColorMod[1], m_ColorMod[2] );

	m_pMaterialSystem->Bind( pMaterial, pClientEntity );
	return pMaterial;
}


//=============================================================================

static const char *Studio37MaterialName( const void *context, size_t index )
{
	const studiohdr_t *header = static_cast<const studiohdr_t *>( context );
	return header->pTexture( static_cast<int>( index ) )->pszName();
}

static const char *Studio37MaterialPath( const void *context, size_t index )
{
	const studiohdr_t *header = static_cast<const studiohdr_t *>( context );
	return header->pCdtexture( static_cast<int>( index ) );
}

static const char *GetTextureName( const StudioMaterialView &materials, OptimizedModel::FileHeader_t *pVtxHeader,
								   int lodID, int inMaterialID )
{
	OptimizedModel::MaterialReplacementListHeader_t *list = pVtxHeader->pMaterialReplacementList( lodID );
	const unsigned int count = list->numReplacements > 0 ? static_cast<unsigned int>(list->numReplacements) : 0;
	const char *name = NULL;
	StudioMaterialReplacement::Select( materials, static_cast<unsigned int>(inMaterialID), count,
		[&](unsigned int entry, unsigned int &material, const char *&replacement) {
			OptimizedModel::MaterialReplacementHeader_t *item = list->pMaterialReplacement( entry );
			material = static_cast<unsigned int>(item->materialID); replacement = item->pMaterialReplacementName(); return true;
		}, name );
	return name;
}

// Shared by the legacy loader and the MDL 44 geometry adapter. The returned
// pointer is borrowed; each owner keeps its own reference as needed.
IMaterial *CStudioRender::FindModelMaterial( const StudioMaterialView &materials, const char *name,
    bool bareWhenNoPaths, bool *found )
{
    IMaterial *material = NULL;
    bool matched = false;
    if ( m_pMaterialSystem )
        StudioMaterialSearch::Visit( materials, name, bareWhenNoPaths, [&]( const char *path ) {
            material = m_pMaterialSystem->FindMaterial( path, &matched, false );
            return matched;
        } );
    if ( found ) *found = matched;
    return material;
}

int CStudioRender::GetModelMaterialList( const StudioMaterialView &materials, int capacity, IMaterial **out )
{
    return StudioMaterialSearch::Collect( materials, capacity, out, [&]( const char *name ) {
        return FindModelMaterial( materials, name, true, NULL );
    } );
}

/*
=================
R_StudioLoadMaterials
=================
*/
typedef IMaterial *IMaterialPtr;
void CStudioRender::LoadMaterials( studiohdr_t *phdr, OptimizedModel::FileHeader_t *pVtxHeader,
								   studioloddata_t &lodData, int lodID )
{
	StudioMaterialView materials( phdr, phdr->numtextures, phdr->numcdtextures,
		Studio37MaterialName, Studio37MaterialPath );
	lodData.numMaterials = static_cast<int>( materials.MaterialCount() );
	if( lodData.numMaterials == 0 )
	{
		lodData.ppMaterials = NULL;
		return;
	}

	lodData.ppMaterials = new IMaterialPtr[lodData.numMaterials];
	Assert( lodData.ppMaterials );

	lodData.pMaterialFlags = new int[lodData.numMaterials];
	Assert( lodData.pMaterialFlags );

	int i;

	Assert( phdr );

	// clear this flag since I think older versions of studiomdl didn't set the flag
	// to zero by default.
	phdr->flags &= ~STUDIOHDR_FLAGS_USES_ENV_CUBEMAP;
	phdr->flags &= ~STUDIOHDR_FLAGS_USES_FB_TEXTURE;
	phdr->flags &= ~STUDIOHDR_FLAGS_USES_BUMPMAPPING;
	// get index of each material
	if( phdr->textureindex != 0 )
	{
		for( i = 0; i < phdr->numtextures; i++ )
		{
			bool found = false;
			const char *textureName = GetTextureName( materials, pVtxHeader, lodID, i );
			IMaterial *pMaterial = FindModelMaterial( materials, textureName, false, &found );
			if ( !found )
			{
				// Ask the material system to report each failed candidate, as before.
				StudioMaterialSearch::Visit( materials, textureName, false, [&]( const char *path ) {
					m_pMaterialSystem->FindMaterial( path, NULL, true );
					return false;
				} );
			}
			lodData.ppMaterials[i] = pMaterial;
			
			// Increment the reference count for the material.
			if( pMaterial )
			{
				pMaterial->IncrementReferenceCount();
			}

			if( pMaterial->UsesEnvCubemap() )
			{
				phdr->flags |= STUDIOHDR_FLAGS_USES_ENV_CUBEMAP;
			}
			if( pMaterial->NeedsFrameBufferTexture() )
			{
				phdr->flags |= STUDIOHDR_FLAGS_USES_FB_TEXTURE;
			}
			bool bFound;
			// FIXME: I'd rather know that the material is definitely using the bumpmap.
			// It could be in the file without actually being used.
			IMaterialVar *pBumpMatVar = pMaterial->FindVar( "$bumpmap", &bFound, false );
			if( bFound && pBumpMatVar->IsDefined() && pMaterial->NeedsTangentSpace() )
			{
				phdr->flags |= STUDIOHDR_FLAGS_USES_BUMPMAPPING;
			}

			// FIXME: hack, needs proper client side material system interface
			lodData.pMaterialFlags[i] = 0;
			IMaterialVar *clientShaderVar = pMaterial->FindVar( "$clientShader", &found, false );
			if( found )
			{
				if (stricmp( clientShaderVar->GetStringValue(), "MouthShader") == 0)
				{
					lodData.pMaterialFlags[i] = 1;
				}
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Adds a vertex to the meshbuilder...
//-----------------------------------------------------------------------------
bool CStudioRender::R_AddVertexToMesh( CMeshBuilder& meshBuilder,
    OptimizedModel::Vertex_t* pVertex, const StudioVertexView::Mesh& mesh, bool hwSkin )
{
    const int idx = pVertex->origMeshVertID;
    StudioVertexView::Vertex vertex;
    const float *tangent = mesh.Tangent( idx );
    if ( !tangent || !mesh.Read( idx, vertex ) ) return false;
    return StudioMeshUpload::Write( meshBuilder, vertex, tangent, pVertex->boneWeightIndex,
        pVertex->boneID, pVertex->numBones, hwSkin, true );
}

//-----------------------------------------------------------------------------
// Builds the group
//-----------------------------------------------------------------------------

void CStudioRender::R_StudioBuildMeshGroup( studiomeshgroup_t* pMeshGroup,
		OptimizedModel::StripGroupHeader_t *pStripGroup, mstudiomesh_t* pMesh,
		studiohdr_t *pStudioHdr )
{
	// We have to do this here because of skinning; there may be any number of
	// materials that are applied to this mesh.
	// Copy over all the vertices + indices in this strip group
	pMeshGroup->m_pMesh = m_pMaterialSystem->CreateStaticMesh( MATERIAL_VERTEX_FORMAT_MODEL, false );
	pMeshGroup->m_ColorMeshID = -1;
	pMeshGroup->m_pColorMesh = NULL;

	bool hwSkin = (pMeshGroup->m_Flags & MESHGROUP_IS_HWSKINNED) != 0;
	const bool hasVertices = hwSkin && pMesh->numvertices > 0;
	StudioVertexView::Mesh mesh( StudioVertexView::Mesh::Studio37,
		hasVertices ? pMesh->Vertex(0) : NULL, hasVertices ? pMesh->TangentS(0)->Base() : NULL,
		hasVertices ? pMesh->numvertices : 0 );

	// This mesh could have tristrips or trilists in it
	CMeshBuilder meshBuilder;
	const bool ok = StudioMeshBuild::Build( meshBuilder, pMeshGroup->m_pMesh, MATERIAL_HETEROGENOUS,
		hwSkin ? pStripGroup->numVerts : 0, pStripGroup->numIndices,
		[&]( CMeshBuilder &builder, int index ) { return R_AddVertexToMesh( builder, pStripGroup->pVertex(index), mesh, hwSkin ); },
		[&]( int index ) { return *pStripGroup->pIndex(index); } );
	int i;
	// Copy over the strip indices. We need access to the indices for decals
	pMeshGroup->m_pIndices = new unsigned short[ pStripGroup->numIndices ];
	memcpy( pMeshGroup->m_pIndices, pStripGroup->pIndex(0), 
		pStripGroup->numIndices * sizeof(unsigned short) );

	// Compute the number of non-degenerate trianges in each strip group
	// for statistics gathering
    pMeshGroup->m_pUniqueTris = new int[ pStripGroup->numStrips ];

	for (i = 0; i < pStripGroup->numStrips; ++i )
	{
		int numUnique = 0;
		if (pStripGroup->pStrip(i)->flags & OptimizedModel::STRIP_IS_TRISTRIP) 
		{
			int last[2] = {-1, -1};
			int curr = pStripGroup->pStrip(i)->indexOffset;
			int end = curr + pStripGroup->pStrip(i)->numIndices;
			while (curr != end)
			{
				int idx = *pStripGroup->pIndex(curr);
				if (idx != last[0] && idx != last[1] && last[0] != last[1] && last[0] != -1)
					++numUnique;
				last[0] = last[1];
				last[1] = idx;
				++curr;
			}
		}
		else
			numUnique = pStripGroup->pStrip(i)->numIndices / 3;
		pMeshGroup->m_pUniqueTris[i] = numUnique;
	}

	if (!ok)
	{
		mstudiomodel_t* pModel = pMesh->pModel();
		Con_Printf("Bad data found in model \"%s\" (bad bone weights)\n", pModel->name);
	}
}

//-----------------------------------------------------------------------------
// Builds the strip data
//-----------------------------------------------------------------------------
void CStudioRender::R_StudioBuildMeshStrips( studiomeshgroup_t* pMeshGroup,
							OptimizedModel::StripGroupHeader_t *pStripGroup )
{
	// FIXME: This is bogus
	// Compute the amount of memory we need to store the strip data
	int i;
	int stripDataSize = 0;
	for( i = 0; i < pStripGroup->numStrips; ++i )
	{
		stripDataSize += sizeof(OptimizedModel::StripHeader_t);
		stripDataSize += pStripGroup->pStrip(i)->numBoneStateChanges *
			sizeof(OptimizedModel::BoneStateChangeHeader_t);
	}

	pMeshGroup->m_pStripData = (OptimizedModel::StripHeader_t*)malloc(stripDataSize);

	// Copy over the strip info
	int boneStateChangeOffset = pStripGroup->numStrips * sizeof(OptimizedModel::StripHeader_t);
	for( i = 0; i < pStripGroup->numStrips; ++i )
	{
		memcpy( &pMeshGroup->m_pStripData[i], pStripGroup->pStrip(i),
			sizeof( OptimizedModel::StripHeader_t ) );

		// Fixup the bone state change offset, since we have it right after the strip data
		pMeshGroup->m_pStripData[i].boneStateChangeOffset = boneStateChangeOffset -
			i * sizeof(OptimizedModel::StripHeader_t);

		// copy over bone state changes
		int boneWeightSize = pMeshGroup->m_pStripData[i].numBoneStateChanges * 
			sizeof(OptimizedModel::BoneStateChangeHeader_t);

		if (boneWeightSize != 0)
		{
			unsigned char* pBoneStateChange = (unsigned char*)pMeshGroup->m_pStripData + boneStateChangeOffset;
			memcpy( pBoneStateChange, pStripGroup->pStrip(i)->pBoneStateChange(0), boneWeightSize);

			boneStateChangeOffset += boneWeightSize;
		}
	}
	pMeshGroup->m_NumStrips = pStripGroup->numStrips;
}

//-----------------------------------------------------------------------------
// Creates a single mesh
//-----------------------------------------------------------------------------

void CStudioRender::R_StudioCreateSingleMesh(mstudiomesh_t* pMesh, 
	OptimizedModel::MeshHeader_t* pVtxMesh, int numBones, studiomeshdata_t* pMeshData,
	studiohdr_t *pStudioHdr )
{
	// Here are the cases where we don't use any meshes at all...
	// In the case of eyes, we're just gonna use dynamic buffers
	// because it's the fastest solution (prevents lots of locks)

	// Each strip group represents a locking group, it's a set of vertices
	// that are locked together, and, potentially, software light + skinned together
	pMeshData->m_NumGroup = pVtxMesh->numStripGroups;
	pMeshData->m_pMeshGroup = new studiomeshgroup_t[pVtxMesh->numStripGroups];

	for (int i = 0; i < pVtxMesh->numStripGroups; ++i )
	{
		OptimizedModel::StripGroupHeader_t* pStripGroup = pVtxMesh->pStripGroup(i);
		studiomeshgroup_t* pMeshGroup = &pMeshData->m_pMeshGroup[i];

		pMeshGroup->m_MeshNeedsRestore = false;

		// Set the flags...
		pMeshGroup->m_Flags = 0;
		if (pStripGroup->flags & OptimizedModel::STRIPGROUP_IS_FLEXED)
			pMeshGroup->m_Flags |= MESHGROUP_IS_FLEXED;
		if (pStripGroup->flags & OptimizedModel::STRIPGROUP_IS_HWSKINNED)
			pMeshGroup->m_Flags |= MESHGROUP_IS_HWSKINNED;

		// Build the vertex + index buffers
		R_StudioBuildMeshGroup( pMeshGroup, pStripGroup, pMesh, pStudioHdr );

		// Copy over the tristrip and triangle list data
		R_StudioBuildMeshStrips( pMeshGroup, pStripGroup );

		// Build the mapping from strip group vertex idx to actual mesh idx
		pMeshGroup->m_pGroupIndexToMeshIndex = new unsigned short[pStripGroup->numVerts + 4];
		pMeshGroup->m_NumVertices = pStripGroup->numVerts;
		for (int j = 0; j < pStripGroup->numVerts; ++j)
		{
			pMeshGroup->m_pGroupIndexToMeshIndex[j] = pStripGroup->pVertex(j)->origMeshVertID;
		}

		// Extra copies are for precaching...
		pMeshGroup->m_pGroupIndexToMeshIndex[pStripGroup->numVerts] = 
			pMeshGroup->m_pGroupIndexToMeshIndex[pStripGroup->numVerts+1] =
			pMeshGroup->m_pGroupIndexToMeshIndex[pStripGroup->numVerts+2] =
			pMeshGroup->m_pGroupIndexToMeshIndex[pStripGroup->numVerts+3] = pMeshGroup->m_pGroupIndexToMeshIndex[pStripGroup->numVerts - 1];
	}
}

/*
int CStudioRender::CalculateNumVerticesForWholeModel( studiohdr_t *pStudioHdr, 
													   OptimizedModel::FileHeader_t* pVtxHdr )
{
	int totalVerts = 0;
	
	bool hwSkin = (pMeshGroup->m_Flags & MESHGROUP_IS_HWSKINNED) != 0;

	// Iterate over every body part...
	for ( i = 0; i < pStudioHdr->numbodyparts; i++ )
	{
		mstudiobodyparts_t* pBodyPart = pStudioHdr->pBodypart(i);
		OptimizedModel::BodyPartHeader_t* pVtxBodyPart = pVtxHdr->pBodyPart(i);

		// Iterate over every submodel...
		for (j = 0; j < pBodyPart->nummodels; ++j)
		{
			mstudiomodel_t* pModel = pBodyPart->pModel(j);
			OptimizedModel::ModelHeader_t* pVtxModel = pVtxBodyPart->pModel(j);
			
			OptimizedModel::ModelLODHeader_t *pVtxLOD = pVtxModel->pLOD( lodID );
			// Iterate over all the meshes....
			for (k = 0; k < pModel->nummeshes; ++k)
			{
				Assert( pModel->nummeshes == pVtxLOD->numMeshes );
				mstudiomesh_t* pMesh = pModel->pMesh(k);
				OptimizedModel::MeshHeader_t* pVtxMesh = pVtxLOD->pMesh(k);

				for( l = 0; l < pVtxMesh->numStripGroups; l++ )
				{
					totalVerts += pStripGroup->numVerts;
				}
			}
		}
	}
	return totalVerts;
}
*/

//-----------------------------------------------------------------------------
// Creates static meshes
//-----------------------------------------------------------------------------

bool CStudioRender::R_StudioCreateStaticMeshes(const char *pModelName, studiohdr_t *pStudioHdr, 
								OptimizedModel::FileHeader_t* pVtxHdr,
								int numStudioMeshes, studiomeshdata_t **ppStudioMeshes,
								int lodID )
{
	if (!pVtxHdr)
	{
		Con_DPrintf("Error! Model %s has unreadable .vtx file\n", pModelName );
		return false;
	}
	if (!pStudioHdr)
	{
		Con_DPrintf("Error! Model %s has unreadable .mdl file\n", pModelName );
		return false;
	}
	if( pVtxHdr->checkSum != pStudioHdr->checksum )
	{								  
		Con_DPrintf("Error! Model %s .vtx file out of synch with .mdl\n", pModelName );
		return false;
	}

	
	Assert( !*ppStudioMeshes );
	*ppStudioMeshes = new studiomeshdata_t[numStudioMeshes];

	int					i, j, k;

	// Iterate over every body part...
	for ( i = 0; i < pStudioHdr->numbodyparts; i++ )
	{
		mstudiobodyparts_t* pBodyPart = pStudioHdr->pBodypart(i);
		OptimizedModel::BodyPartHeader_t* pVtxBodyPart = pVtxHdr->pBodyPart(i);

		// Iterate over every submodel...
		for (j = 0; j < pBodyPart->nummodels; ++j)
		{
			mstudiomodel_t* pModel = pBodyPart->pModel(j);
			OptimizedModel::ModelHeader_t* pVtxModel = pVtxBodyPart->pModel(j);
			
			OptimizedModel::ModelLODHeader_t *pVtxLOD = pVtxModel->pLOD( lodID );
			// Iterate over all the meshes....
			for (k = 0; k < pModel->nummeshes; ++k)
			{
				Assert( pModel->nummeshes == pVtxLOD->numMeshes );
				mstudiomesh_t* pMesh = pModel->pMesh(k);
				OptimizedModel::MeshHeader_t* pVtxMesh = pVtxLOD->pMesh(k);

				Assert( pMesh->meshid < numStudioMeshes );
				R_StudioCreateSingleMesh( pMesh, pVtxMesh, pVtxHdr->maxBonesPerVert, 
					&((*ppStudioMeshes)[pMesh->meshid]), pStudioHdr );
			}
		}
	}

	return true;
}

//-----------------------------------------------------------------------------
// Destroys static meshes
//-----------------------------------------------------------------------------

void CStudioRender::R_StudioDestroyStaticMeshes( int numStudioMeshes, studiomeshdata_t **ppStudioMeshes )
{
	if( !*ppStudioMeshes)
		return;

	// Iterate over every body mesh...
	for ( int i = 0; i < numStudioMeshes; ++i )
	{
		studiomeshdata_t* pMesh = &((*ppStudioMeshes)[i]);

		for (int j = 0; j < pMesh->m_NumGroup; ++j)
		{
			studiomeshgroup_t* pGroup = &pMesh->m_pMeshGroup[j];
			if (pGroup->m_pGroupIndexToMeshIndex)
			{
				delete[] pGroup->m_pGroupIndexToMeshIndex;
				pGroup->m_pGroupIndexToMeshIndex = 0;
			}

			if (pGroup->m_pUniqueTris)
			{
				delete [] pGroup->m_pUniqueTris;
				pGroup->m_pUniqueTris = 0;
			}

			if (pGroup->m_pIndices)
			{
				delete [] pGroup->m_pIndices;
				pGroup->m_pIndices = 0;
			}

			if (pGroup->m_pMesh)
			{
				m_pMaterialSystem->DestroyStaticMesh( pGroup->m_pMesh );
				pGroup->m_pMesh = 0;
			}

			if (pGroup->m_pStripData)
			{
				free( pGroup->m_pStripData );
				pGroup->m_pStripData = 0;
			}
		}

		if (pMesh->m_pMeshGroup)
		{
			delete[] pMesh->m_pMeshGroup;
			pMesh->m_pMeshGroup = 0;
		}
	}

	if (*ppStudioMeshes)
	{
		delete 	*ppStudioMeshes;
		*ppStudioMeshes = 0;
	}
}


/*
=================
R_StudioUnloadMaterials
=================
*/
void CStudioRender::UnloadMaterials( int numMaterials, IMaterial **ppMaterials )
{
	int					i;

	for( i = 0; i < numMaterials; i++ )
	{
		if( ppMaterials[i] )
		{
			ppMaterials[i]->DecrementReferenceCount();
		}
	}
	delete [] ppMaterials;
}


//=============================================================================


/*
=================
R_StudioSetupModel
	based on the body part, figure out which mesh it should be using.
inputs:
outputs:
	pstudiomesh
	pmdl
=================
*/
int CStudioRender::R_StudioSetupModel ( int bodypart, int entity_body, mstudiomodel_t **ppSubModel, 
									   studiohdr_t *pStudioHdr ) const
{
	int index;
	mstudiobodyparts_t   *pbodypart;

	if (bodypart > pStudioHdr->numbodyparts)
	{
		Con_DPrintf ("R_StudioSetupModel: no such bodypart %d\n", bodypart);
		bodypart = 0;
	}

	pbodypart = pStudioHdr->pBodypart( bodypart );

	index = entity_body / pbodypart->base;
	index = index % pbodypart->nummodels;

	Assert( ppSubModel );
	*ppSubModel = pbodypart->pModel( index );
	return index;
}

