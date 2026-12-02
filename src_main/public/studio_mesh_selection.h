// Format-independent body group and skin selection for studio meshes.
#ifndef STUDIO_MESH_SELECTION_H
#define STUDIO_MESH_SELECTION_H
namespace StudioMeshSelection
{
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
