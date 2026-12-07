#ifndef STUDIO_MESH_MODEL_LOAD_H
#define STUDIO_MESH_MODEL_LOAD_H
#include "studio_mesh_model_source.h"
#include "studio_material_replacement.h"
#include "studio_native_mesh_source.h"
#include <vector>
#include <limits>

namespace StudioMeshModelLoad
{
    // Build in a temporary owner: failures must not leave partial GPU data or
    // change the active collection. Swapping transfers old resources to the
    // temporary owner for destruction after a successful load.
    template<typename Collection, typename Loader>
    bool Replace(Collection &current, Collection &candidate, unsigned int &skipped, const Loader &load)
    {
        unsigned int nextSkipped=0;
        if (!load(candidate,nextSkipped) || nextSkipped>(std::numeric_limits<unsigned int>::max)()-skipped) return false;
        current.Swap(candidate);
        skipped+=nextSkipped;
        return true;
    }
    template<typename Collection, typename Material, typename MaterialName>
    bool LoadWithNames(IStudioMeshModelSource &source, Collection &collection, bool allowSoftware, unsigned int &skipped, const MaterialName &materialName,
                       IStudioMeshModelSource4 *counted = NULL, IStudioMeshModelSource5 *native = NULL)
    {
        unsigned int bodies, skins, lods;
        if (!source.Counts(bodies,skins,lods)) return false;
        collection.ClearBodyParts();
        for (unsigned int b=0;b<bodies;++b)
        {
            int base; unsigned int models;
            if (!source.BodyPart(b,base,models) || !collection.AddBodyPart(base,models)) return false;
        }
        for (unsigned int b=0;b<bodies;++b)
        {
            int base; unsigned int models;
            if (!source.BodyPart(b,base,models)) return false;
            for (unsigned int m=0;m<models;++m)
            {
                unsigned int meshes;
                if (!source.MeshCount(b,m,meshes)) return false;
                for (unsigned int k=0;k<meshes;++k)
                {
                    if (!source.PrepareMesh(b,m,k)) return false;
                    for (unsigned int lod=0;lod<lods;++lod)
                    {
                        std::vector<const char *> names(skins);
                        for (unsigned int skin=0;skin<skins;++skin)
                            if (!materialName(skin,lod,names[skin])) return false;
                        if (names.empty()) return false;
                        std::vector<Material *> materials(skins);
                        if (!collection.ResolveModelMaterials(source.Materials(),&names[0],skins,lod,&materials[0])) return false;
                        unsigned int groupCount=0;
                        if (counted && !counted->GroupCount(lod,groupCount)) return false;
                        for (unsigned int group=0;!counted || group<groupCount;++group)
                        {
                            bool hardware=false, flex=false;
                            StudioNativeMeshSource nativeMesh;
                            const IStudioMeshSource *mesh=NULL;
                            if (native)
                            {
                                StudioNativeMeshView view;
                                if (!native->NativeGroup(lod,group,view,hardware,flex) || !nativeMesh.Set(view)) return false;
                                mesh=&nativeMesh;
                            }
                            else mesh=source.Group(lod,group,hardware,flex);
                            if (!mesh) { if (counted) return false; break; }
                            if (!mesh->VertexCount() || !mesh->IndexCount()) continue;
                            bool groupSkipped=false;
                            if (!collection.AddModelGroup(&materials[0],skins,*mesh,b,m,k,lod,hardware,flex,allowSoftware,groupSkipped)) return false;
                            if (groupSkipped) ++skipped;
                        }
                    }
                }
            }
        }
        return collection.Count()!=0;
    }
    template<typename Collection, typename Material>
    bool Load(IStudioMeshModelSource &source, Collection &collection, bool allowSoftware, unsigned int &skipped)
    {
        return LoadWithNames<Collection,Material>(source,collection,allowSoftware,skipped,
            [&](unsigned int skin,unsigned int lod,const char *&name) { return source.MaterialName(skin,lod,name); });
    }
    template<typename Collection, typename Material>
    bool LoadWithReplacements(IStudioMeshModelSource2 &source, Collection &collection, bool allowSoftware, unsigned int &skipped,
                              IStudioMeshModelSource4 *counted = NULL, IStudioMeshModelSource5 *native = NULL)
    {
        return LoadWithNames<Collection,Material>(source,collection,allowSoftware,skipped,
            [&](unsigned int skin,unsigned int lod,const char *&name) {
                unsigned int material,count;
                if (!source.MaterialIndex(skin,material) || !source.ReplacementCount(lod,count)) return false;
                return StudioMaterialReplacement::Select(source.Materials(),material,count,
                    [&](unsigned int entry,unsigned int &index,const char *&replacement) {
                        return source.Replacement(lod,entry,index,replacement);
                    },name);
            },counted,native);
    }
}
#endif
