#include <cstddef>
#include "../studio_mesh_override.h"
#include "../studio_mesh_pass.h"
#include <cassert>
#include <cstring>
struct Material;
struct Var { Material *value; void SetMaterialValue(Material *m) { value=m; } };
struct Material
{
    bool translucent, alphaTested, hasVar;
    Var var;
    bool IsTranslucent() const { return translucent; }
    bool IsAlphaTested() const { return alphaTested; }
    Var *FindVar(const char *name, bool *found) { assert(!std::strcmp(name,"$translucent_material")); *found=hasVar; return hasVar ? &var : NULL; }
};
struct Materials
{
    int binds; Material *last; void *entity;
    void Bind(Material *m, void *e) { ++binds; last=m; entity=e; }
};
int main()
{
    Material opaque={false,false,true,{}}, cutout={false,true,true,{}}, glass={true,false,true,{}};
    Material shadow={false,false,true,{}}, transparentOverride={true,false,true,{}};
    Materials materials={}; int entity=0;
    assert(StudioMeshOverride::Select(&opaque,(Material *)NULL)==&opaque);
    assert(StudioMeshOverride::Select(&opaque,&transparentOverride)==&transparentOverride);
    assert(!StudioMeshPass::Matches(STUDIO_MESH_OPAQUE,StudioMeshOverride::Select(&opaque,&transparentOverride)->IsTranslucent()));
    assert(StudioMeshPass::Matches(STUDIO_MESH_TRANSLUCENT,StudioMeshOverride::Select(&opaque,&transparentOverride)->IsTranslucent()));
    assert(StudioMeshOverride::Prepare(&glass,&shadow,false,&materials,&entity)==&shadow);
    assert(materials.binds==0);
    assert(StudioMeshOverride::Prepare(&glass,&shadow,true,&materials,&entity)==&shadow);
    assert(materials.binds==1 && materials.last==&glass && materials.entity==&entity && shadow.var.value==&glass);
    StudioMeshOverride::Prepare(&cutout,&shadow,true,&materials,&entity);
    assert(materials.binds==2 && shadow.var.value==&cutout);
    StudioMeshOverride::Prepare(&opaque,&shadow,true,&materials,&entity);
    assert(materials.binds==2 && shadow.var.value==NULL);
    shadow.hasVar=false;
    StudioMeshOverride::Prepare(&glass,&shadow,true,&materials,&entity);
    assert(materials.binds==2);
}
