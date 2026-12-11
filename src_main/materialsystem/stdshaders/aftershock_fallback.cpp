// Use the original DX8-compatible refraction path until Aftershock is ported.
#include "BaseVSShader.h"
BEGIN_SHADER( Aftershock, "Aftershock compatibility fallback" )
    BEGIN_SHADER_PARAMS
    END_SHADER_PARAMS
    SHADER_INIT_PARAMS() { SET_FLAGS( MATERIAL_VAR_MODEL ); }
    SHADER_FALLBACK { return "Refract"; }
    SHADER_INIT {}
    SHADER_DRAW {}
END_SHADER
