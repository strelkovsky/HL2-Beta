//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $Header: $
// $NoKeywords: $
//=============================================================================

#include "BaseVSShader.h"
#include "convar.h"
#include "materialsystem/itexture.h"
#include "WorldTransitionBump_ps20.inc"
#include "WorldVertexTransition_ps20.inc"
#include "WorldVertexTransition_vs20.inc"


#ifdef _DEBUG
ConVar mat_wvt_Texture1( "mat_wvt_Texture1", "1", 0, "Enable/disable texture 1 in the WorldVertexTransition shader." );
ConVar mat_wvt_Texture2( "mat_wvt_Texture2", "1", 0, "Enable/disable texture 2 in the WorldVertexTransition shader." );
ConVar mat_wvt_Micros( "mat_wvt_Micros", "1", 0, "Enable/disable micro textures in the WorldVertexTransition shader." );
#endif

BEGIN_VS_SHADER( WorldVertexTransition,
			  "Help for WorldVertexTransition" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( BASETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "shadertest/BaseTexture2", "base texture2 help" )
		SHADER_PARAM( FRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "frame number for $baseTexture" )
		SHADER_PARAM( BASETEXTURETRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$baseTexture texcoord transform" )
		SHADER_PARAM( SELFILLUMTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Self-illumination tint" )
		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "shadertest/detail", "detail texture" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4", "scale of the detail texture" )
		SHADER_PARAM( DETAILBLENDMODE, SHADER_PARAM_TYPE_INTEGER, "0", "detail texture combine mode" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "detail texture blend amount" )
		SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_env", "envmap" )
		SHADER_PARAM( ENVMAPFRAME, SHADER_PARAM_TYPE_INTEGER, "", "" )
		SHADER_PARAM( ENVMAPMASK, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_envmask", "envmap mask" )
		SHADER_PARAM( ENVMAPMASKFRAME, SHADER_PARAM_TYPE_INTEGER, "", "" )
		SHADER_PARAM( ENVMAPMASKSCALE, SHADER_PARAM_TYPE_FLOAT, "1", "envmap mask scale" )
		SHADER_PARAM( ENVMAPMASKTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "envmap mask transform" )
		SHADER_PARAM( ENVMAPTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "envmap tint" )
		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "shadertest/WorldDiffuseBumpMap_bump", "bump map for BASETEXTURE" )
		SHADER_PARAM( SSBUMP, SHADER_PARAM_TYPE_INTEGER, "0", "use self-shadowed bump map encoding" )
		SHADER_PARAM( BUMPFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "frame number for $bumpmap" )
		SHADER_PARAM( BUMPMAP2, SHADER_PARAM_TYPE_TEXTURE, "", "second normal map" )
		SHADER_PARAM( BUMPFRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "frame number for $bumpmap2" )
		SHADER_PARAM( BUMPTRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$bumpmap2 texcoord transform" )
		SHADER_PARAM( BUMPTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$bumpmap texcoord transform" )
		SHADER_PARAM( ENVMAPCONTRAST, SHADER_PARAM_TYPE_FLOAT, "0.0", "contrast 0 == normal 1 == color*color" )
		SHADER_PARAM( ENVMAPSATURATION, SHADER_PARAM_TYPE_FLOAT, "1.0", "saturation 0 == greyscale 1 == normal" )
		SHADER_PARAM( BUMPBASETEXTURE2WITHBUMPMAP, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( FRESNELREFLECTION, SHADER_PARAM_TYPE_FLOAT, "0.0", "1.0 == mirror, 0.0 == water" )
	
		SHADER_PARAM( MICROS, SHADER_PARAM_TYPE_TEXTURE, "shadertest/BaseTexture", "micro textures (in blue and alpha channels)" )
		SHADER_PARAM( MICROS_TRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$bumpmap texcoord transform" )
		SHADER_PARAM( MICROS_FRAME, SHADER_PARAM_TYPE_INTEGER, "0", "frame number for $bumpmap" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		if ( g_pHardwareConfig->GetDXSupportLevel() < 90 ) return "WorldVertexTransition_DX8";
		if ( !g_pHardwareConfig->SupportsHDR() )
		{
			// Unsupported detail modes and legacy features keep the previous renderer.
			const bool detailSupported = !params[DETAIL]->IsDefined() ||
				!params[DETAILBLENDMODE]->IsDefined() ||
				(params[DETAILBLENDMODE]->GetIntValue() >= 0 && params[DETAILBLENDMODE]->GetIntValue() <= 11);
			if ( (!params[BUMPMAP]->IsDefined() || !g_pConfig->bBumpmap) &&
				 (params[DETAIL]->IsDefined() || params[ENVMAP]->IsDefined()) && detailSupported &&
				 params[BASETEXTURE2]->IsDefined() && !params[MICROS]->IsDefined() &&
				 !IS_FLAG_SET(MATERIAL_VAR_SELFILLUM) && !IS_FLAG_SET(MATERIAL_VAR_ENVMAPSPHERE) &&
				 !IS_FLAG_SET(MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK) &&
				 !(params[ENVMAPMASK]->IsDefined() && IS_FLAG_SET(MATERIAL_VAR_BASEALPHAENVMAPMASK)) ) return 0;
			if ( params[BUMPMAP]->IsDefined() && g_pConfig->bBumpmap &&
				 params[BASETEXTURE2]->IsDefined() && !params[ENVMAPMASK]->IsDefined() &&
				 detailSupported && !params[MICROS]->IsDefined() &&
				 !IS_FLAG_SET(MATERIAL_VAR_BASEALPHAENVMAPMASK) &&
				 !IS_FLAG_SET(MATERIAL_VAR_SELFILLUM) && !IS_FLAG_SET(MATERIAL_VAR_ENVMAPSPHERE) ) return 0;
			return "WorldVertexTransition_DX8";
		}
		if( params[BUMPMAP]->IsDefined() && g_pConfig->bBumpmap )
		{
			return "LightmappedGeneric";
		}
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );

		if( IsUsingGraphics() && params[ENVMAP]->IsDefined() )
		{
			if( stricmp( params[ENVMAP]->GetStringValue(), "env_cubemap" ) == 0 )
			{
				Warning( "env_cubemap used on world geometry without rebuilding map. . ignoring: %s\n", pMaterialName );
				params[ENVMAP]->SetUndefined();
			}
		}
		
		if( !params[ENVMAPMASKSCALE]->IsDefined() )
			params[ENVMAPMASKSCALE]->SetFloatValue( 1.0f );

		if( !params[ENVMAPTINT]->IsDefined() )
			params[ENVMAPTINT]->SetVecValue( 1.0f, 1.0f, 1.0f );

		if( !params[SELFILLUMTINT]->IsDefined() )
			params[SELFILLUMTINT]->SetVecValue( 1.0f, 1.0f, 1.0f );

		if( !params[DETAILSCALE]->IsDefined() )
			params[DETAILSCALE]->SetFloatValue( 4.0f );

		if( !params[DETAILBLENDMODE]->IsDefined() )
			params[DETAILBLENDMODE]->SetIntValue( 0 );
		if( !params[DETAILBLENDFACTOR]->IsDefined() )
			params[DETAILBLENDFACTOR]->SetFloatValue( 1.0f );

		if( !params[FRESNELREFLECTION]->IsDefined() )
			params[FRESNELREFLECTION]->SetFloatValue( 1.0f );

		if( !params[ENVMAPMASKFRAME]->IsDefined() )
			params[ENVMAPMASKFRAME]->SetIntValue( 0 );
		
		if( !params[ENVMAPFRAME]->IsDefined() )
			params[ENVMAPFRAME]->SetIntValue( 0 );

		if( !params[SSBUMP]->IsDefined() )
			params[SSBUMP]->SetIntValue( 0 );

		if( !params[BUMPFRAME]->IsDefined() )
			params[BUMPFRAME]->SetIntValue( 0 );
		if( !params[BUMPFRAME2]->IsDefined() )
			params[BUMPFRAME2]->SetIntValue( 0 );

		if( !params[ENVMAPCONTRAST]->IsDefined() )
			params[ENVMAPCONTRAST]->SetFloatValue( 0.0f );
		
		if( !params[ENVMAPSATURATION]->IsDefined() )
			params[ENVMAPSATURATION]->SetFloatValue( 1.0f );
		
		// No texture means no self-illum or env mask in base alpha
		if ( !params[BASETEXTURE]->IsDefined() )
		{
			CLEAR_FLAGS( MATERIAL_VAR_SELFILLUM );
			CLEAR_FLAGS( MATERIAL_VAR_BASEALPHAENVMAPMASK );
		}

		// If in decal mode, no debug override...
		if (IS_FLAG_SET(MATERIAL_VAR_DECAL))
		{
			SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
		}

		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		if( g_pConfig->bBumpmap && params[BUMPMAP]->IsDefined() )
		{
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP );
		}

		if( !params[BUMPBASETEXTURE2WITHBUMPMAP]->IsDefined() )
		{
			params[BUMPBASETEXTURE2WITHBUMPMAP]->SetIntValue( 0 );
		}
	}
	SHADER_INIT
	{
		LoadTexture( BASETEXTURE );
		LoadTexture( BASETEXTURE2 );
		if ( params[DETAIL]->IsDefined() ) LoadTexture( DETAIL );
		if ( params[MICROS]->IsDefined() )
		{
			LoadTexture( MICROS );
		}

		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		if ( params[ENVMAP]->IsDefined() && params[ENVMAPMASK]->IsDefined() )
			LoadTexture( ENVMAPMASK );
		if( g_pConfig->bBumpmap && params[BUMPMAP]->IsDefined() )
		{
			SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP );
			LoadBumpMap( BUMPMAP );
			if ( params[BUMPMAP2]->IsDefined() ) LoadBumpMap( BUMPMAP2 );
		}
		else
		{
			SET_FLAGS2( MATERIAL_VAR2_BLEND_WITH_LIGHTMAP_ALPHA );
		}

		if( params[ENVMAP]->IsDefined() )
		{
			if( !IS_FLAG_SET( MATERIAL_VAR_ENVMAPSPHERE ) )
			{
				LoadCubeMap( ENVMAP );
			}
			else
			{
				Warning( "$envmapsphere not supported by worldvertextransition\n" );
				params[ENVMAP]->SetUndefined();
			}
		}
	}

	SHADER_DRAW
	{
		if( !params[BUMPMAP]->IsDefined() || !g_pConfig->bBumpmap )
		{
			const bool hasDetail = params[DETAIL]->IsDefined() && !g_pHardwareConfig->SupportsHDR();
			const bool hasEnvmap = params[ENVMAP]->IsDefined() && !g_pHardwareConfig->SupportsHDR();
			const int maskMode = !hasEnvmap ? 0 : params[ENVMAPMASK]->IsDefined() ? 1 : IS_FLAG_SET(MATERIAL_VAR_BASEALPHAENVMAPMASK) ? 2 : 0;
			SHADOW_STATE
			{
				SetInitialShadowState();

				// This is the dx9, non-worldcraft version, non-bumped version
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE0, true );
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE1, true );
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE2, true );
				// Lightmap alpha for blending
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE3, true );

				if ( params[MICROS]->IsDefined() )
				{
					pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE4, true );
				}

				if ( hasDetail )
					pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE5, true );
				if ( hasEnvmap ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE6, true );
				if ( maskMode == 1 ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE7, true );

				// Enable alpha output for HDR, shader will just output Zero for now
				pShaderShadow->EnableAlphaWrites( true );

				int fmt = VERTEX_POSITION | ( hasEnvmap ? VERTEX_NORMAL : 0 );
				pShaderShadow->VertexShaderVertexFormat( fmt, 2, 0, 0, 0 );

				worldvertextransition_ps20_Index pixelIndex;
				pixelIndex.SetMACROS( params[MICROS]->IsDefined() );
				pixelIndex.SetDETAIL( hasDetail );
				pixelIndex.SetDETAILMODE( hasDetail ? (params[DETAIL]->GetTextureValue()->IsSelfShadowedBump() ? 11 : params[DETAILBLENDMODE]->GetIntValue()) : 0 );
				pixelIndex.SetENVMAP( hasEnvmap );
				pixelIndex.SetMASKMODE( maskMode );
				pShaderShadow->SetVertexShader( "WorldVertexTransition_vs20" );
				pShaderShadow->SetPixelShader( "WorldVertexTransition_ps20", pixelIndex.GetIndex() );
			}

			DYNAMIC_STATE
			{
#ifdef _DEBUG
				// Texture 1
				if ( mat_wvt_Texture1.GetInt() )
					BindTexture( SHADER_TEXTURE_STAGE0, BASETEXTURE, FRAME );
				else
					pShaderAPI->BindWhite( SHADER_TEXTURE_STAGE0 );
				
				// Texture 2
				if ( mat_wvt_Texture2.GetInt() )
					BindTexture( SHADER_TEXTURE_STAGE1, BASETEXTURE2, FRAME2 );
				else
					pShaderAPI->BindWhite( SHADER_TEXTURE_STAGE1 );
#else
				// Texture 1
				BindTexture( SHADER_TEXTURE_STAGE0, BASETEXTURE, FRAME );
				// Texture 2
				BindTexture( SHADER_TEXTURE_STAGE1, BASETEXTURE2, FRAME2 );
#endif

				// Texture 3 = lightmap
				pShaderAPI->BindLightmap( SHADER_TEXTURE_STAGE2 );
				
				// Texture 4 = lightmap alpha
				pShaderAPI->BindLightmapAlpha( SHADER_TEXTURE_STAGE3 );

				if ( hasDetail )
				{
					BindTexture( SHADER_TEXTURE_STAGE5, DETAIL );
					SetVertexShaderTextureScaledTransform( 96, BASETEXTURETRANSFORM, DETAILSCALE );
					const float factor = params[DETAILBLENDFACTOR]->GetFloatValue();
					float detailControl[4] = { factor, factor > 0.5f ? 1.0f - factor : 0.5f, factor > 0.5f ? 1.0f / factor : 4.0f * factor, 0.0f };
					pShaderAPI->SetPixelShaderConstant( 0, detailControl );
				}

				if ( hasEnvmap )
				{
					BindTexture( SHADER_TEXTURE_STAGE6, ENVMAP, ENVMAPFRAME );
					if ( maskMode == 1 )
					{
						BindTexture( SHADER_TEXTURE_STAGE7, ENVMAPMASK, ENVMAPMASKFRAME );
						SetVertexShaderTextureScaledTransform( 98, ENVMAPMASKTRANSFORM, ENVMAPMASKSCALE );
					}
					SetEnvMapTintPixelShaderDynamicState( 1, ENVMAPTINT, -1 );
					SetPixelShaderConstant( 2, ENVMAPCONTRAST );
					SetPixelShaderConstant( 3, ENVMAPSATURATION );
					float fresnel[4] = { params[FRESNELREFLECTION]->GetFloatValue(), 0, 0, 0 };
					pShaderAPI->SetPixelShaderConstant( 4, fresnel );
				}

				// Texture 4 = micro texture
				if ( params[MICROS]->IsDefined() )
				{
#ifdef _DEBUG
					if ( mat_wvt_Micros.GetInt() )
						BindTexture( SHADER_TEXTURE_STAGE4, MICROS, MICROS_FRAME );
					else
						pShaderAPI->BindGrey( SHADER_TEXTURE_STAGE4 );
#else
					BindTexture( SHADER_TEXTURE_STAGE4, MICROS, MICROS_FRAME );
#endif

/* GR: TO DO - fix edit mode
					if( GetMaterialSystemConfig()->bEditMode )
					{
					}
					else
					{
					}
*/					
					if ( params[MICROS_TRANSFORM]->IsDefined() )
						SetVertexShaderTextureTransform( 94, MICROS_TRANSFORM );
				}
				else
				{				
				}
				
/*
				"FOG_TYPE"				"0..1"
*/
				MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();
				worldvertextransition_vs20_Index vertexIndex;
				vertexIndex.SetFOG_TYPE( fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z );
				vertexIndex.SetENVMAP( hasEnvmap );
				pShaderAPI->SetVertexShaderIndex( vertexIndex.GetIndex() );
				
				SetVertexShaderTextureTransform( 90, BASETEXTURETRANSFORM );
				SetVertexShaderTextureTransform( 92, BASETEXTURETRANSFORM2 );
			
				FogToFogColor();
			}
			Draw();
		}
		else
		{
			const bool hasSecondBump = params[BUMPMAP2]->IsDefined();
			const bool hasEnvmap = params[ENVMAP]->IsDefined();
			const bool hasDetail = params[DETAIL]->IsDefined();
			SHADOW_STATE
			{
				SetInitialShadowState();
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE0, true );
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE1, true );
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE2, true );
				pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE3, true );
				if ( hasSecondBump ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE4, true );
				if ( hasEnvmap ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE5, true );
				if ( hasDetail ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE6, true );
				pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_COLOR | VERTEX_NORMAL |
					VERTEX_TANGENT_S | VERTEX_TANGENT_T, 3, 0, 0, 0 );
				pShaderShadow->SetVertexShader( "WorldTransitionBump_vs20" );
				worldtransitionbump_ps20_Index pixelIndex;
				pixelIndex.SetBUMPMAP2( hasSecondBump );
				pixelIndex.SetSSBUMP( params[SSBUMP]->GetIntValue() != 0 );
				pixelIndex.SetENVMAP( hasEnvmap );
				pixelIndex.SetDETAIL( hasDetail );
				pixelIndex.SetDETAILMODE( hasDetail ? (params[DETAIL]->GetTextureValue()->IsSelfShadowedBump() ? 10 : params[DETAILBLENDMODE]->GetIntValue()) : 0 );
				pixelIndex.SetNORMALALPHA( hasEnvmap && IS_FLAG_SET(MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK) );
				pShaderShadow->SetPixelShader( "WorldTransitionBump_ps20", pixelIndex.GetIndex() );
			}
			DYNAMIC_STATE
			{
				BindTexture( SHADER_TEXTURE_STAGE0, BASETEXTURE, FRAME );
				BindTexture( SHADER_TEXTURE_STAGE1, BASETEXTURE2, FRAME2 );
				pShaderAPI->BindLightmap( SHADER_TEXTURE_STAGE2 );
				BindTexture( SHADER_TEXTURE_STAGE3, BUMPMAP, BUMPFRAME );
				if ( hasSecondBump ) BindTexture( SHADER_TEXTURE_STAGE4, BUMPMAP2, BUMPFRAME2 );
				if ( hasEnvmap )
				{
					BindTexture( SHADER_TEXTURE_STAGE5, ENVMAP, ENVMAPFRAME );
					SetEnvMapTintPixelShaderDynamicState( 1, ENVMAPTINT, -1 );
					SetPixelShaderConstant( 2, ENVMAPCONTRAST );
					SetPixelShaderConstant( 3, ENVMAPSATURATION );
					float fresnel[4] = { params[FRESNELREFLECTION]->GetFloatValue(), 0, 0, 0 };
					pShaderAPI->SetPixelShaderConstant( 4, fresnel );
				}
				if ( hasDetail )
				{
					BindTexture( SHADER_TEXTURE_STAGE6, DETAIL );
					SetVertexShaderTextureScaledTransform( 98, BASETEXTURETRANSFORM, DETAILSCALE );
					const float factor = params[DETAILBLENDFACTOR]->GetFloatValue();
					float detailControl[4] = { factor, factor > 0.5f ? 1.0f - factor : 0.5f, factor > 0.5f ? 1.0f / factor : 4.0f * factor, 0.0f };
					pShaderAPI->SetPixelShaderConstant( 5, detailControl );
				}
				SetVertexShaderTextureTransform( 90, BASETEXTURETRANSFORM );
				SetVertexShaderTextureTransform( 92, BASETEXTURETRANSFORM2 );
				SetVertexShaderTextureTransform( 94, BUMPTRANSFORM );
				SetVertexShaderTextureTransform( 96, BUMPTRANSFORM2 );
				float overbright[4] = { g_pConfig->overbright, g_pConfig->overbright,
					g_pConfig->overbright, g_pConfig->overbright };
				pShaderAPI->SetPixelShaderConstant( 0, overbright );
				pShaderAPI->SetVertexShaderIndex( pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ? 1 : 0 );
				FogToFogColor();
			}
			Draw();
		}
	}
END_SHADER

