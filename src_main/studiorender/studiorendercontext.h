//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
//===========================================================================//


#pragma once

#include "istudiorender.h"
#include "tier3/tier3.h"

class CStudioRenderContext : public CTier3AppSystem< IStudioRender >
{
	typedef CTier3AppSystem< IStudioRender > BaseClass;
public:
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

	virtual bool Init( CreateInterfaceFn materialSystemFactory, CreateInterfaceFn materialSystemHWConfigFactory );
	virtual void BeginFrame();
	virtual void EndFrame();
	virtual void UpdateConfig( const StudioRenderConfig_t& config );
	virtual bool LoadModel( studiohdr_t *pStudioHdr, void *pVtxHdr, studiohwdata_t *pHardwareData );
	virtual void UnloadModel( studiohwdata_t *pHardwareData );
	virtual void SetEyeViewTarget( const Vector& worldPosition );
	virtual int GetNumAmbientLightSamples();
	virtual const Vector *GetAmbientLightDirections();
	virtual void SetAmbientLightColors( const Vector *pAmbientOnlyColors, const Vector *pTotalColors );
	virtual void SetLocalLights( int numLights, const LightDesc_t *pLights );
	virtual void SetViewState( const Vector& viewOrigin, const Vector& viewRight, const Vector& viewUp, const Vector& viewPlaneNormal );
	virtual void SetFlexWeights( int numWeights, const float *pWeights );
	virtual matrix3x4_t* GetPoseToWorld( int i );
	virtual matrix3x4_t* GetBoneToWorld( int i );
	virtual matrix3x4_t* GetBoneToWorldArray();
	virtual int GetNumLODs( const studiohwdata_t &hardwareData ) const;
	virtual float GetLODSwitchValue( const studiohwdata_t &hardwareData, int lod ) const;
	virtual void SetLODSwitchValue( studiohwdata_t &hardwareData, int lod, float switchValue );
	virtual void SetColorModulation( float const* pColor );
	virtual void SetAlphaModulation( float alpha );
	virtual int DrawModel( DrawModelInfo_t& info, const Vector &modelOrigin, int *pLodUsed, float *pMetric, int flags );
	virtual void ForcedMaterialOverride( IMaterial *newMaterial, OverrideType_t nOverrideType );
	virtual StudioDecalHandle_t CreateDecalList( studiohwdata_t *pHardwareData );
	virtual void DestroyDecalList( StudioDecalHandle_t handle );
	virtual void AddDecal( StudioDecalHandle_t handle, studiohdr_t *pStudioHdr, const Ray_t & ray, const Vector& decalUp, IMaterial* pDecalMaterial, float radius, int body, bool noPokethru, int maxLODToDecal );
	virtual void RemoveAllDecals( StudioDecalHandle_t handle, studiohdr_t *pStudioHdr );
	virtual void ComputeLighting( const Vector* pAmbient, int lightCount, LightDesc_t* pLights, const Vector& pt, const Vector& normal, Vector& lighting );
	virtual void RefreshStudioHdr( studiohdr_t* pStudioHdr, studiohwdata_t* pHardwareData );
	virtual void Mat_Stub( IMaterialSystem *pMatSys );
	virtual void AddShadow( IMaterial* pMaterial, void* pProxyData );
	virtual void ClearAllShadows();
	virtual int ComputeModelLod( studiohwdata_t* pHardwareData, float unitSphereSize );
	virtual void GetPerfStats( DrawModelInfo_t &info, CUtlBuffer *pSpewBuf ) const;
	virtual IMaterial *FindModelMaterial( const StudioMaterialView &materials, const char *name, bool bareWhenNoPaths, bool *found );
	virtual void *CreateModelMesh( IMaterial *material, const IStudioMeshSource &source, bool software );
	virtual void DestroyModelMesh( void *handle );
	virtual bool DrawModelMesh( void *handle, IMaterial *material, const float *transform, float alpha );
	virtual bool DrawModelSkinnedMesh( void *handle, IMaterial *material, const float *transform, const float *boneMatrices, unsigned int boneCount, float alpha, const StudioMeshVertexDelta *deltas, unsigned int deltaCount );
	virtual int GetModelMaterialList( const StudioMaterialView &materials, int capacity, IMaterial **out );
	virtual IStudioMeshCollection *CreateModelMeshCollection();
	virtual void DestroyModelMeshCollection( IStudioMeshCollection *collection );
	virtual bool ComputeEyeProjection( const StudioEyeInput &input, StudioEyeOutput &output ) const;
	virtual bool ComputeEyelids( const StudioEyelidInput &input, const float *localUp, const float *localForward, float *weights, unsigned int count ) const;
	virtual void ComputeMouth( const StudioMouthInput &input, StudioMouthOutput &output ) const;
	virtual bool ComputeEyeSetup( const StudioEyeInput &input, const StudioEyelidInput *eyelid, float *weights, unsigned int count, StudioEyeOutput &output ) const;
	virtual void *CreateNativeDecalList();
	virtual void DestroyNativeDecalList( void *list );
	virtual unsigned int NativeDecalCount( const void *list ) const;
	virtual bool DrawNativeDecals( const void *list, const float *modelToWorld, const float *bones, unsigned int boneCount, int body, unsigned int lod, class IStudioMeshFaceCallback *flex, void *proxyData, float alpha, const float *color );
	virtual bool AddNativeDecal( void *list, const struct StudioGeometryDataView &geometry, const float *poseToDecal, unsigned int boneCount, IMaterial *material, float radius, int body, bool noPokeThru, int maxLod );
};
