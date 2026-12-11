// LDR fog colour compatibility rules from SE2007.
#ifndef SHADERDX8_FOGCOMPAT_H
#define SHADERDX8_FOGCOMPAT_H
#include <math.h>

struct FogColorCaps_t
{
    bool specifiedInLinearSpace;
    bool alwaysLinearSpace;
};

inline FogColorCaps_t GetFogColorCaps( unsigned int vendor, bool srgb, bool float32Target,
                                       bool shaderModel3, unsigned int vertexSlots, unsigned int pixelSlots )
{
    FogColorCaps_t result = { false, false };
    if ( srgb && vendor == 0x10de )
    {
        result.specifiedInLinearSpace = true;
        result.alwaysLinearSpace = float32Target;
    }
    else if ( srgb && vendor == 0x1002 && shaderModel3 && vertexSlots > 1024 && pixelSlots > 512 )
    {
        result.specifiedInLinearSpace = true;
        result.alwaysLinearSpace = true;
    }
    return result;
}

inline unsigned char FogGammaToLinear( unsigned char value )
{
    // SE2007 GammaToLinear uses a gamma 2.2 lookup table and clips at 0.95.
    if ( value >= 243 ) return 255;
    return (unsigned char)( pow( value / 255.0f, 2.2f ) * 255.0f );
}

inline unsigned int FogColorForLDR( unsigned int color, FogColorCaps_t caps, bool srgbWrite )
{
    // Legacy LDR shaders write directly to the display's gamma-encoded
    // backbuffer. Converting their fog color to linear makes dark fog black.
    if ( !srgbWrite || !( caps.alwaysLinearSpace || caps.specifiedInLinearSpace ) )
        return color;
    return ( color & 0xff000000u ) |
        ( (unsigned int)FogGammaToLinear( ( color >> 16 ) & 0xff ) << 16 ) |
        ( (unsigned int)FogGammaToLinear( ( color >> 8 ) & 0xff ) << 8 ) |
        FogGammaToLinear( color & 0xff );
}
#endif
