#include "BaseVSShader.h"
#include "HDRLuminance_ps20.inc"
BEGIN_VS_SHADER( HDRLuminance, "HDR luminance histogram query" )
 BEGIN_SHADER_PARAMS
  SHADER_PARAM( FBTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "Current frame" )
  SHADER_PARAM( LUMINANCEMIN, SHADER_PARAM_TYPE_FLOAT, "0", "Lower luminance bound" )
  SHADER_PARAM( LUMINANCEMAX, SHADER_PARAM_TYPE_FLOAT, "1", "Upper luminance bound" )
 END_SHADER_PARAMS
 SHADER_INIT { if (params[FBTEXTURE]->IsDefined()) LoadTexture(FBTEXTURE); }
 SHADER_DRAW
 {
  SHADOW_STATE
  {
   pShaderShadow->EnableColorWrites(false);
   pShaderShadow->EnableAlphaWrites(false);
   pShaderShadow->EnableDepthWrites(false);
   pShaderShadow->EnableDepthTest(false);
   pShaderShadow->EnableTexture(SHADER_TEXTURE_STAGE0,true);
   pShaderShadow->VertexShaderVertexFormat(VERTEX_POSITION,1,0,0,0);
   pShaderShadow->SetVertexShader("ScreenSpaceEffect_VS20");
   pShaderShadow->SetPixelShader("HDRLuminance_ps20");
  }
  DYNAMIC_STATE
  {
   BindTexture(SHADER_TEXTURE_STAGE0,FBTEXTURE,-1);
   float range[4]={params[LUMINANCEMIN]->GetFloatValue(),params[LUMINANCEMAX]->GetFloatValue(),0,0};
   pShaderAPI->SetPixelShaderConstant(0,range,1);
  }
  Draw();
 }
END_SHADER
