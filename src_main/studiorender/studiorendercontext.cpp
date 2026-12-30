//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
//===========================================================================//


#include "studiorendercontext.h"
#include "cstudiorender.h"
#include "tier0/memdbgon.h"

static CStudioRenderContext g_StudioRenderContext;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CStudioRenderContext, IStudioRender, STUDIO_RENDER_INTERFACE_VERSION, g_StudioRenderContext );

static CStudioRender *g_pStudioRenderImp = &g_StudioRender;
static IStudioDataCache *g_pStudioDataCache = NULL;

//-----------------------------------------------------------------------------
// Connect, disconnect
//-----------------------------------------------------------------------------
bool CStudioRenderContext::Connect( CreateInterfaceFn factory )
{
	if ( !BaseClass::Connect( factory ) )
		return false;

	g_pStudioDataCache = ( IStudioDataCache * )factory( STUDIO_DATA_CACHE_INTERFACE_VERSION, NULL );
	if ( !g_pMaterialSystem || !g_pMaterialSystemHardwareConfig || !g_pStudioDataCache )
	{
		Msg("StudioRender failed to connect to a required system\n" );
		BaseClass::Disconnect();
		return false;
	}
	return true;
}

void CStudioRenderContext::Disconnect()
{
	g_pStudioDataCache = NULL;
	BaseClass::Disconnect();
}


//-----------------------------------------------------------------------------
// Here's where systems can access other interfaces implemented by this object
// Returns NULL if it doesn't implement the requested interface
//-----------------------------------------------------------------------------
void *CStudioRenderContext::QueryInterface( const char *pInterfaceName )
{
	// Loading the studiorender DLL mounts *all* interfaces
	CreateInterfaceFn factory = Sys_GetFactoryThis();	// This silly construction is necessary
	return factory( pInterfaceName, NULL );				// to prevent the LTCG compiler from crashing.
}


//-----------------------------------------------------------------------------
// Init, shutdown
//-----------------------------------------------------------------------------
InitReturnVal_t CStudioRenderContext::Init()
{
	MathLib_Init( 2.2f, 2.2f, 0.0f, 2.0f );

	InitReturnVal_t nRetVal = BaseClass::Init();
	if ( nRetVal != INIT_OK )
		return nRetVal;

	if( !g_pMaterialSystem || !g_pMaterialSystemHardwareConfig )
		return INIT_FAILED;

	return g_pStudioRenderImp->Init();
}

void CStudioRenderContext::Shutdown( void )
{
	g_pStudioRenderImp->Shutdown();
	BaseClass::Shutdown();
}

bool CStudioRenderContext::Init( CreateInterfaceFn materialSystemFactory, CreateInterfaceFn materialSystemHWConfigFactory )
{
	return g_pStudioRenderImp->Init( materialSystemFactory, materialSystemHWConfigFactory );
}

void CStudioRenderContext::BeginFrame()
{
	g_pStudioRenderImp->BeginFrame();
}

void CStudioRenderContext::EndFrame()
{
	g_pStudioRenderImp->EndFrame();
}

void CStudioRenderContext::UpdateConfig( const StudioRenderConfig_t& config )
{
	g_pStudioRenderImp->UpdateConfig( config );
}

bool CStudioRenderContext::LoadModel( studiohdr_t *pStudioHdr, void *pVtxHdr, studiohwdata_t *pHardwareData )
{
	return g_pStudioRenderImp->LoadModel( pStudioHdr, pVtxHdr, pHardwareData );
}

void CStudioRenderContext::UnloadModel( studiohwdata_t *pHardwareData )
{
	g_pStudioRenderImp->UnloadModel( pHardwareData );
}

void CStudioRenderContext::SetEyeViewTarget( const Vector& worldPosition )
{
	g_pStudioRenderImp->SetEyeViewTarget( worldPosition );
}

int CStudioRenderContext::GetNumAmbientLightSamples()
{
	return g_pStudioRenderImp->GetNumAmbientLightSamples();
}

const Vector *CStudioRenderContext::GetAmbientLightDirections()
{
	return g_pStudioRenderImp->GetAmbientLightDirections();
}

void CStudioRenderContext::SetAmbientLightColors( const Vector *pAmbientOnlyColors, const Vector *pTotalColors )
{
	g_pStudioRenderImp->SetAmbientLightColors( pAmbientOnlyColors, pTotalColors );
}

void CStudioRenderContext::SetLocalLights( int numLights, const LightDesc_t *pLights )
{
	g_pStudioRenderImp->SetLocalLights( numLights, pLights );
}

void CStudioRenderContext::SetViewState( const Vector& viewOrigin, const Vector& viewRight, const Vector& viewUp, const Vector& viewPlaneNormal )
{
	g_pStudioRenderImp->SetViewState( viewOrigin, viewRight, viewUp, viewPlaneNormal );
}

void CStudioRenderContext::SetFlexWeights( int numWeights, const float *pWeights )
{
	g_pStudioRenderImp->SetFlexWeights( numWeights, pWeights );
}

matrix3x4_t* CStudioRenderContext::GetPoseToWorld( int i )
{
	return g_pStudioRenderImp->GetPoseToWorld( i );
}

matrix3x4_t* CStudioRenderContext::GetBoneToWorld( int i )
{
	return g_pStudioRenderImp->GetBoneToWorld( i );
}

matrix3x4_t* CStudioRenderContext::GetBoneToWorldArray()
{
	return g_pStudioRenderImp->GetBoneToWorldArray();
}

int CStudioRenderContext::GetNumLODs( const studiohwdata_t &hardwareData ) const
{
	return g_pStudioRenderImp->GetNumLODs( hardwareData );
}

float CStudioRenderContext::GetLODSwitchValue( const studiohwdata_t &hardwareData, int lod ) const
{
	return g_pStudioRenderImp->GetLODSwitchValue( hardwareData, lod );
}

void CStudioRenderContext::SetLODSwitchValue( studiohwdata_t &hardwareData, int lod, float switchValue )
{
	g_pStudioRenderImp->SetLODSwitchValue( hardwareData, lod, switchValue );
}

void CStudioRenderContext::SetColorModulation( float const* pColor )
{
	g_pStudioRenderImp->SetColorModulation( pColor );
}

void CStudioRenderContext::SetAlphaModulation( float alpha )
{
	g_pStudioRenderImp->SetAlphaModulation( alpha );
}

int CStudioRenderContext::DrawModel( DrawModelInfo_t& info, const Vector &modelOrigin, int *pLodUsed, float *pMetric, int flags )
{
	return g_pStudioRenderImp->DrawModel( info, modelOrigin, pLodUsed, pMetric, flags );
}

void CStudioRenderContext::ForcedMaterialOverride( IMaterial *newMaterial, OverrideType_t nOverrideType )
{
	g_pStudioRenderImp->ForcedMaterialOverride( newMaterial, nOverrideType );
}

StudioDecalHandle_t CStudioRenderContext::CreateDecalList( studiohwdata_t *pHardwareData )
{
	return g_pStudioRenderImp->CreateDecalList( pHardwareData );
}

void CStudioRenderContext::DestroyDecalList( StudioDecalHandle_t handle )
{
	g_pStudioRenderImp->DestroyDecalList( handle );
}

void CStudioRenderContext::AddDecal( StudioDecalHandle_t handle, studiohdr_t *pStudioHdr, const Ray_t & ray, const Vector& decalUp, IMaterial* pDecalMaterial, float radius, int body, bool noPokethru, int maxLODToDecal )
{
	g_pStudioRenderImp->AddDecal( handle, pStudioHdr, ray, decalUp, pDecalMaterial, radius, body, noPokethru, maxLODToDecal );
}

void CStudioRenderContext::RemoveAllDecals( StudioDecalHandle_t handle, studiohdr_t *pStudioHdr )
{
	g_pStudioRenderImp->RemoveAllDecals( handle, pStudioHdr );
}

void CStudioRenderContext::ComputeLighting( const Vector* pAmbient, int lightCount, LightDesc_t* pLights, const Vector& pt, const Vector& normal, Vector& lighting )
{
	g_pStudioRenderImp->ComputeLighting( pAmbient, lightCount, pLights, pt, normal, lighting );
}

void CStudioRenderContext::RefreshStudioHdr( studiohdr_t* pStudioHdr, studiohwdata_t* pHardwareData )
{
	g_pStudioRenderImp->RefreshStudioHdr( pStudioHdr, pHardwareData );
}

void CStudioRenderContext::Mat_Stub( IMaterialSystem *pMatSys )
{
	g_pStudioRenderImp->Mat_Stub( pMatSys );
}

void CStudioRenderContext::AddShadow( IMaterial* pMaterial, void* pProxyData )
{
	g_pStudioRenderImp->AddShadow( pMaterial, pProxyData );
}

void CStudioRenderContext::ClearAllShadows()
{
	g_pStudioRenderImp->ClearAllShadows();
}

int CStudioRenderContext::ComputeModelLod( studiohwdata_t* pHardwareData, float unitSphereSize )
{
	return g_pStudioRenderImp->ComputeModelLod( pHardwareData, unitSphereSize );
}

void CStudioRenderContext::GetPerfStats( DrawModelInfo_t &info, CUtlBuffer *pSpewBuf ) const
{
	g_pStudioRenderImp->GetPerfStats( info, pSpewBuf );
}

IMaterial *CStudioRenderContext::FindModelMaterial( const StudioMaterialView &materials, const char *name, bool bareWhenNoPaths, bool *found )
{
	return g_pStudioRenderImp->FindModelMaterial( materials, name, bareWhenNoPaths, found );
}

void *CStudioRenderContext::CreateModelMesh( IMaterial *material, const IStudioMeshSource &source, bool software )
{
	return g_pStudioRenderImp->CreateModelMesh( material, source, software );
}

void CStudioRenderContext::DestroyModelMesh( void *handle )
{
	g_pStudioRenderImp->DestroyModelMesh( handle );
}

bool CStudioRenderContext::DrawModelMesh( void *handle, IMaterial *material, const float *transform, float alpha )
{
	return g_pStudioRenderImp->DrawModelMesh( handle, material, transform, alpha );
}

bool CStudioRenderContext::DrawModelSkinnedMesh( void *handle, IMaterial *material, const float *transform, const float *boneMatrices, unsigned int boneCount, float alpha, const StudioMeshVertexDelta *deltas, unsigned int deltaCount )
{
	return g_pStudioRenderImp->DrawModelSkinnedMesh( handle, material, transform, boneMatrices, boneCount, alpha, deltas, deltaCount );
}

int CStudioRenderContext::GetModelMaterialList( const StudioMaterialView &materials, int capacity, IMaterial **out )
{
	return g_pStudioRenderImp->GetModelMaterialList( materials, capacity, out );
}

IStudioMeshCollection *CStudioRenderContext::CreateModelMeshCollection()
{
	return g_pStudioRenderImp->CreateModelMeshCollection();
}

void CStudioRenderContext::DestroyModelMeshCollection( IStudioMeshCollection *collection )
{
	g_pStudioRenderImp->DestroyModelMeshCollection( collection );
}

bool CStudioRenderContext::ComputeEyeProjection( const StudioEyeInput &input, StudioEyeOutput &output ) const
{
	return g_pStudioRenderImp->ComputeEyeProjection( input, output );
}

bool CStudioRenderContext::ComputeEyelids( const StudioEyelidInput &input, const float *localUp, const float *localForward, float *weights, unsigned int count ) const
{
	return g_pStudioRenderImp->ComputeEyelids( input, localUp, localForward, weights, count );
}

void CStudioRenderContext::ComputeMouth( const StudioMouthInput &input, StudioMouthOutput &output ) const
{
	g_pStudioRenderImp->ComputeMouth( input, output );
}

bool CStudioRenderContext::ComputeEyeSetup( const StudioEyeInput &input, const StudioEyelidInput *eyelid, float *weights, unsigned int count, StudioEyeOutput &output ) const
{
	return g_pStudioRenderImp->ComputeEyeSetup( input, eyelid, weights, count, output );
}

void *CStudioRenderContext::CreateNativeDecalList()
{
	return g_pStudioRenderImp->CreateNativeDecalList();
}

void CStudioRenderContext::DestroyNativeDecalList( void *list )
{
	g_pStudioRenderImp->DestroyNativeDecalList( list );
}

unsigned int CStudioRenderContext::NativeDecalCount( const void *list ) const
{
	return g_pStudioRenderImp->NativeDecalCount( list );
}

bool CStudioRenderContext::DrawNativeDecals( const void *list, const float *modelToWorld, const float *bones, unsigned int boneCount, int body, unsigned int lod, class IStudioMeshFaceCallback *flex, void *proxyData, float alpha, const float *color )
{
	return g_pStudioRenderImp->DrawNativeDecals( list, modelToWorld, bones, boneCount, body, lod, flex, proxyData, alpha, color );
}

bool CStudioRenderContext::AddNativeDecal( void *list, const struct StudioGeometryDataView &geometry, const float *poseToDecal, unsigned int boneCount, IMaterial *material, float radius, int body, bool noPokeThru, int maxLod )
{
	return g_pStudioRenderImp->AddNativeDecal( list, geometry, poseToDecal, boneCount, material, radius, body, noPokeThru, maxLod );
}
