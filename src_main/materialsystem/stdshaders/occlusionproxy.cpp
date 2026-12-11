// Invisible depth-tested proxy for pixel visibility queries.
#include "shaderlib/CShader.h"

BEGIN_SHADER( OcclusionProxy, "Invisible occlusion query proxy" )
 BEGIN_SHADER_PARAMS
  SHADER_PARAM( PIXELVISMARKER, SHADER_PARAM_TYPE_INTEGER, "1", "Pixel visibility proxy marker" )
 END_SHADER_PARAMS
 SHADER_INIT_PARAMS() {}
 SHADER_INIT {}
 SHADER_DRAW
 {
  SHADOW_STATE
  {
   pShaderShadow->EnableColorWrites( false );
   pShaderShadow->EnableAlphaWrites( false );
   pShaderShadow->EnableDepthWrites( false );
   pShaderShadow->EnableCulling( false );
   pShaderShadow->DrawFlags( SHADER_DRAW_POSITION );
  }
  DYNAMIC_STATE { pShaderAPI->FogMode( MATERIAL_FOG_NONE ); }
  Draw();
 }
END_SHADER
// A second pass measures the full proxy area with depth testing disabled.
BEGIN_SHADER( OcclusionProxyCount, "Unoccluded pixel visibility proxy" )
 BEGIN_SHADER_PARAMS
  SHADER_PARAM( PIXELVISMARKER, SHADER_PARAM_TYPE_INTEGER, "1", "Pixel visibility proxy marker" )
 END_SHADER_PARAMS
 SHADER_INIT_PARAMS() {}
 SHADER_INIT {}
 SHADER_DRAW
 {
  SHADOW_STATE
  {
   pShaderShadow->EnableColorWrites( false );
   pShaderShadow->EnableAlphaWrites( false );
   pShaderShadow->EnableDepthWrites( false );
   pShaderShadow->EnableDepthTest( false );
   pShaderShadow->EnableCulling( false );
   pShaderShadow->DrawFlags( SHADER_DRAW_POSITION );
  }
  DYNAMIC_STATE { pShaderAPI->FogMode( MATERIAL_FOG_NONE ); }
  Draw();
 }
END_SHADER
