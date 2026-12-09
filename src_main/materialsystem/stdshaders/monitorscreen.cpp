// DX9 monitor material adapted from SE2007.
#include "BaseVSShader.h"

BEGIN_VS_SHADER( MonitorScreen, "Monitor screen with scrolling noise" )
    BEGIN_SHADER_PARAMS
        SHADER_PARAM( CONTRAST, SHADER_PARAM_TYPE_FLOAT, "0", "Contrast" )
        SHADER_PARAM( SATURATION, SHADER_PARAM_TYPE_FLOAT, "1", "Saturation" )
        SHADER_PARAM( TINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Monitor tint" )
        SHADER_PARAM( TEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "Noise texture" )
        SHADER_PARAM( FRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "Noise frame" )
        SHADER_PARAM( TEXTURE2TRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "Noise transform" )
    END_SHADER_PARAMS
    SHADER_INIT_PARAMS()
    {
        if ( !params[CONTRAST]->IsDefined() ) params[CONTRAST]->SetFloatValue( 0 );
        if ( !params[SATURATION]->IsDefined() ) params[SATURATION]->SetFloatValue( 1 );
        if ( !params[TINT]->IsDefined() ) params[TINT]->SetVecValue( 1, 1, 1 );
    }
    SHADER_FALLBACK
    {
        if ( g_pHardwareConfig->GetDXSupportLevel() < 90 || g_pHardwareConfig->NumVertexShaderConstants() < 205 ) return "UnlitGeneric";
        return 0;
    }
    SHADER_INIT
    {
        SET_FLAGS2( MATERIAL_VAR2_EXTENDED_STUDIO_PALETTE );
        if ( params[BASETEXTURE]->IsDefined() ) LoadTexture( BASETEXTURE );
        if ( params[TEXTURE2]->IsDefined() ) LoadTexture( TEXTURE2 );
    }
    SHADER_DRAW
    {
        bool hasNoise = params[TEXTURE2]->GetType() == MATERIAL_VAR_TYPE_TEXTURE;
        SHADOW_STATE
        {
            pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE0, true );
            if ( hasNoise ) pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE1, true );
            pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_BONE_INDEX, 1, NULL, 2, 0 );
            pShaderShadow->SetVertexShader( "monitorscreen_vs20", 0 );
            pShaderShadow->SetPixelShader( "monitorscreen_ps20", hasNoise ? 1 : 0 );
            if ( IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) )
                EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ) ? SHADER_BLEND_ONE : SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
            else if ( IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ) )
                EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
        }
        DYNAMIC_STATE
        {
            pShaderAPI->SetDefaultState();
            int bones = pShaderAPI->GetCurrentNumBones();
            if ( bones > 3 ) bones = 3;
            pShaderAPI->SetVertexShaderIndex( bones + ( pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ? 4 : 0 ) );
            BindTexture( SHADER_TEXTURE_STAGE0, BASETEXTURE, FRAME );
            if ( hasNoise ) BindTexture( SHADER_TEXTURE_STAGE1, TEXTURE2, FRAME2 );
            SetVertexShaderTextureTransform( 201, BASETEXTURETRANSFORM );
            SetVertexShaderTextureTransform( 203, TEXTURE2TRANSFORM );
            SetPixelShaderConstant( 1, CONTRAST );
            SetPixelShaderConstant( 2, SATURATION );
            SetPixelShaderConstant( 3, TINT );
            SetModulationVertexShaderDynamicState();
            FogToFogColor();
        }
        Draw();
    }
END_SHADER
