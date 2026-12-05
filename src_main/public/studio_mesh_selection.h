// Format-independent body group and skin selection for studio meshes.
#ifndef STUDIO_MESH_SELECTION_H
#define STUDIO_MESH_SELECTION_H
namespace StudioMeshSelection
{
    enum SkinningMode { SKIP_SOFTWARE = -1, HARDWARE = 0, SOFTWARE = 1 };
    // Flexes are currently blended on the CPU; StudioRender chooses the path.
    inline SkinningMode Skinning( bool hasHardwareData, bool hasFlex, bool allowSoftware )
    {
        if (hasHardwareData && !hasFlex) return HARDWARE;
        return allowSoftware ? SOFTWARE : SKIP_SOFTWARE;
    }
    // Extended palettes fall back to CPU skinning for older material shaders,
    // including forced shadow and debug materials.
    inline bool RequiresSoftware( bool software, bool extendedPalette, bool shaderSupportsExtended )
    { return software || (extendedPalette && !shaderSupportsExtended); }
    inline bool Selected( int body, int base, unsigned int modelCount, unsigned int model )
    {
        return body >= 0 && base > 0 && modelCount &&
            model == (static_cast<unsigned int>(body / base) % modelCount);
    }
    template<typename Material>
    Material *Skin( Material *const *materials, unsigned int count, unsigned int skin )
    { return materials && count ? materials[skin < count ? skin : 0] : 0; }
}
#endif
