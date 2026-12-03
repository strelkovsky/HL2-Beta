#ifndef STUDIO_MESH_MATERIAL_STATE_H
#define STUDIO_MESH_MATERIAL_STATE_H
#include <cstddef>

// Model materials are shared; do not leak an entity's modulation to the next draw.
template<typename Material>
class StudioMeshMaterialState
{
public:
    StudioMeshMaterialState(Material *material, float alpha, const float *color) : m_material(material)
    {
        m_material->AlphaModulate(alpha);
        m_material->ColorModulate(color ? color[0] : 1.0f,color ? color[1] : 1.0f,color ? color[2] : 1.0f);
    }
    ~StudioMeshMaterialState() { m_material->AlphaModulate(1.0f); m_material->ColorModulate(1.0f,1.0f,1.0f); }
private:
    StudioMeshMaterialState(const StudioMeshMaterialState &);
    StudioMeshMaterialState &operator=(const StudioMeshMaterialState &);
    Material *m_material;
};
#endif
