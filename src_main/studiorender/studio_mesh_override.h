#ifndef STUDIO_MESH_OVERRIDE_H
#define STUDIO_MESH_OVERRIDE_H

// Shared material override policy for legacy and model-44 meshes.
namespace StudioMeshOverride
{
    template<typename Material>
    Material *Select( Material *original, Material *forced )
    { return forced ? forced : original; }

    template<typename Material, typename MaterialSystem>
    Material *Prepare( Material *original, Material *forced, bool buildShadows,
                       MaterialSystem *materials, void *clientEntity )
    {
        Material *effective = Select( original, forced );
        if ( forced && buildShadows )
        {
            bool found = false;
            auto *translucent = forced->FindVar( "$translucent_material", &found );
            if ( found && translucent )
            {
                if ( original && ( original->IsTranslucent() || original->IsAlphaTested() ) )
                {
                    materials->Bind( original, clientEntity );
                    translucent->SetMaterialValue( original );
                }
                else
                {
                    translucent->SetMaterialValue( NULL );
                }
            }
        }
        return effective;
    }
}
#endif
