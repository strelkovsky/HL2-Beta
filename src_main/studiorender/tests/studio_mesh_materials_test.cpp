#include <cstddef>
#include "../studio_mesh_materials.h"
#include <cassert>
#include <cstring>

int main()
{
    int material=42;
    const auto find=[&](const char *name) -> int * { return std::strcmp(name,"base")==0 ? &material : NULL; };
    const char *names[]={"base","missing"}; int *out[]={NULL,NULL};
    assert(StudioMeshMaterials::ResolveVariants(names,2,out,find));
    assert(out[0]==&material && out[1]==NULL);
    names[0]="missing"; names[1]="base";
    assert(!StudioMeshMaterials::ResolveVariants(names,2,out,find));
    assert(out[0]==NULL && out[1]==&material);
    names[0]="base"; names[1]=NULL;
    assert(StudioMeshMaterials::ResolveVariants(names,2,out,find));
    assert(out[0]==&material && out[1]==NULL);
    assert(!StudioMeshMaterials::ResolveVariants<int>(NULL,2,out,find));
    assert(!StudioMeshMaterials::ResolveVariants(names,0,out,find));
    assert(!StudioMeshMaterials::ResolveVariants<int>(names,2,NULL,find));
}
