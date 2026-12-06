// Material proxies may change alpha during binding. Classify the material
// only after applying the proxy belonging to the current renderable.
#ifndef STUDIO_MATERIAL_PASS_H
#define STUDIO_MATERIAL_PASS_H
namespace StudioMaterialPass
{
    template <typename Material, typename Bind>
    bool IsTranslucent(Material *material, Bind bind)
    {
        if (material->HasProxy()) bind(material);
        return material->IsTranslucent();
    }
}
#endif
