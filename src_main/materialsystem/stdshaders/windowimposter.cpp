// Cubemap window portal, adapted from the SE2007 WindowImposter shader.
#include "BaseVSShader.h"

BEGIN_VS_SHADER( WindowImposter, "Cubemap window portal" )
    BEGIN_SHADER_PARAMS
        SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_env", "Environment cubemap" )
    END_SHADER_PARAMS

    SHADER_FALLBACK
    {
        if ( g_pHardwareConfig->GetDXSupportLevel() < 90 ) return "Wireframe";
        return 0;
    }
    SHADER_INIT
    {
        if ( params[ENVMAP]->IsDefined() ) LoadCubeMap( ENVMAP );
    }
    SHADER_DRAW
    {
        SHADOW_STATE
        {
            pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE0, true );
            pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0, 0 );
            pShaderShadow->SetVertexShader( "windowimposter_vs20", 0 );
            pShaderShadow->SetPixelShader( "windowimposter_ps20", 0 );
            pShaderShadow->EnableBlending( true );
            pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
            pShaderShadow->EnableDepthWrites( false );
        }
        DYNAMIC_STATE
        {
            pShaderAPI->SetDefaultState();
            pShaderAPI->SetVertexShaderIndex( pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ? 1 : 0 );
            BindTexture( SHADER_TEXTURE_STAGE0, ENVMAP );
            SetModulationVertexShaderDynamicState();
            FogToFogColor();
        }
        Draw();
    }
END_SHADER
