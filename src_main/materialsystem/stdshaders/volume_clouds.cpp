// VolumeClouds: Orange Box three-texture PS 2.0 and PS 2.0b paths adapted to
// the legacy shader API and uncompressed/skinned model vertex format.
#include "BaseVSShader.h"
#include <math.h>
#include "convar.h"
#include "materialsystem/itexture.h"
#include "../IHardwareConfigInternal.h"

static ConVar mat_volumeclouds_debug( "mat_volumeclouds_debug", "0", 0, "Log bound cloud textures and animation time." );

BEGIN_VS_SHADER( VolumeClouds, "Animated three-layer volume clouds" )
    BEGIN_SHADER_PARAMS
        SHADER_PARAM( BASETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "Middle cloud texture" )
        SHADER_PARAM( BASETEXTURE3, SHADER_PARAM_TYPE_TEXTURE, "", "Outer cloud texture" )
        SHADER_PARAM( TIME, SHADER_PARAM_TYPE_FLOAT, "0.0", "CurrentTime proxy" )
        SHADER_PARAM( REFRACTAMOUNT, SHADER_PARAM_TYPE_FLOAT, "2", "Cloud refraction amount" )
    END_SHADER_PARAMS

    SHADER_INIT_PARAMS()
    {
        SET_FLAGS( MATERIAL_VAR_MODEL );
        SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
        SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
        if ( !params[TIME]->IsDefined() ) params[TIME]->SetFloatValue( 0.0f );
    }

    SHADER_FALLBACK
    {
        if ( !g_pHardwareConfig->SupportsPixelShaders_2_0() ) return "UnlitGeneric";
        return 0;
    }

    SHADER_INIT
    {
        if ( params[BASETEXTURE]->IsDefined() ) LoadTexture( BASETEXTURE );
        if ( params[BASETEXTURE2]->IsDefined() ) LoadTexture( BASETEXTURE2 );
        if ( params[BASETEXTURE3]->IsDefined() ) LoadTexture( BASETEXTURE3 );
    }

    SHADER_DRAW
    {
        SHADOW_STATE
        {
            SetInitialShadowState();
            pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE0, true );
            pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE1, true );
            pShaderShadow->EnableTexture( SHADER_TEXTURE_STAGE2, true );
            pShaderShadow->EnableSRGBWrite( true );
            EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
            pShaderShadow->EnableAlphaWrites( false );
            const int format = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_BONE_INDEX;
            pShaderShadow->VertexShaderVertexFormat( format, 1, 0, 3, 4 );
            pShaderShadow->SetVertexShader( "volume_clouds_vs20" );
            pShaderShadow->SetPixelShader( static_cast<IHardwareConfigInternal *>(g_pHardwareConfig)->SupportsPixelShaders_2_b() ?
                "volume_clouds_ps20b" : "volume_clouds_ps20", 0 );
        }
        DYNAMIC_STATE
        {
            pShaderAPI->SetDefaultState();
            BindTexture( SHADER_TEXTURE_STAGE0, BASETEXTURE, -1 );
            BindTexture( SHADER_TEXTURE_STAGE1, BASETEXTURE2, -1 );
            BindTexture( SHADER_TEXTURE_STAGE2, BASETEXTURE3, -1 );
            pShaderAPI->EnableSRGBRead( SHADER_TEXTURE_STAGE0, true );
            pShaderAPI->EnableSRGBRead( SHADER_TEXTURE_STAGE1, true );
            pShaderAPI->EnableSRGBRead( SHADER_TEXTURE_STAGE2, true );
            int bones = pShaderAPI->GetCurrentNumBones();
            if ( bones < 0 ) bones = 0;
            if ( bones > 3 ) bones = 3;
            pShaderAPI->SetVertexShaderIndex( bones );
            pShaderAPI->SetPixelShaderIndex( 0 );
            const float time = params[TIME]->GetFloatValue() > 0.0f ?
                params[TIME]->GetFloatValue() : pShaderAPI->CurrentTime();
            float rotations[12];
            for ( int i = 0; i < 3; ++i )
            {
                const float angle = fmodf( time * 0.065f * (1 << i), 6.28318530718f );
                const float c = cosf( angle ), s = sinf( angle );
                rotations[i*4] = c; rotations[i*4+1] = -s;
                rotations[i*4+2] = s; rotations[i*4+3] = c;
            }
            pShaderAPI->SetVertexShaderConstant( 201, rotations, 3 );
            if ( mat_volumeclouds_debug.GetBool() )
            {
                static float lastLogTime = -1000.0f;
                if ( time < lastLogTime || time - lastLogTime >= 2.0f )
                {
                    ITexture *inner = params[BASETEXTURE]->GetTextureValue();
                    ITexture *middle = params[BASETEXTURE2]->GetTextureValue();
                    ITexture *outer = params[BASETEXTURE3]->GetTextureValue();
                    Msg( "VolumeClouds: %s time %.2f, rotation %.3f, textures %s | %s | %s\n",
                        static_cast<IHardwareConfigInternal *>(g_pHardwareConfig)->SupportsPixelShaders_2_b() ? "ps20b" : "ps20", time, rotations[0], inner ? inner->GetName() : "(missing)",
                        middle ? middle->GetName() : "(missing)", outer ? outer->GetName() : "(missing)" );
                    lastLogTime = time;
                }
            }
            FogToFogColor();
        }
        Draw();
    }
END_SHADER
