#include "../studio_mesh_pass.h"
#include "../../public/studio_material_pass.h"
#include <cassert>
struct TestMaterial
{
    bool proxy, translucent;
    bool HasProxy() const { return proxy; }
    bool IsTranslucent() const { return translucent; }
};
int main()
{
    TestMaterial material={true,false}; int binds=0;
    assert(StudioMaterialPass::IsTranslucent(&material,[&](TestMaterial *m) { ++binds; m->translucent=true; }));
    assert(binds==1);
    assert(!StudioMaterialPass::IsTranslucent(&material,[&](TestMaterial *m) { ++binds; m->translucent=false; }));
    assert(binds==2);
    material.proxy=false;
    assert(!StudioMaterialPass::IsTranslucent(&material,[&](TestMaterial *) { ++binds; }));
    assert(binds==2);
    assert(StudioMeshPass::Matches(STUDIO_MESH_ALL,false));
    assert(StudioMeshPass::Matches(STUDIO_MESH_ALL,true));
    assert(StudioMeshPass::Matches(STUDIO_MESH_OPAQUE,false));
    assert(!StudioMeshPass::Matches(STUDIO_MESH_OPAQUE,true));
    assert(!StudioMeshPass::Matches(STUDIO_MESH_TRANSLUCENT,false));
    assert(StudioMeshPass::Matches(STUDIO_MESH_TRANSLUCENT,true));
    assert(StudioMeshPass::StageCount(STUDIO_MESH_ALL)==2);
    assert(StudioMeshPass::Stage(STUDIO_MESH_ALL,0)==STUDIO_MESH_OPAQUE);
    assert(StudioMeshPass::Stage(STUDIO_MESH_ALL,1)==STUDIO_MESH_TRANSLUCENT);
    assert(StudioMeshPass::StageCount(STUDIO_MESH_OPAQUE)==1 && StudioMeshPass::Stage(STUDIO_MESH_OPAQUE,0)==STUDIO_MESH_OPAQUE);
    assert(StudioMeshPass::StageCount(STUDIO_MESH_TRANSLUCENT)==1 && StudioMeshPass::Stage(STUDIO_MESH_TRANSLUCENT,0)==STUDIO_MESH_TRANSLUCENT);
    assert(StudioMeshPass::Handled(true,false,false)); // valid model, empty pass
    assert(!StudioMeshPass::Handled(false,false,false)); // no selected model
    assert(!StudioMeshPass::Handled(true,true,false)); // selected draw failed
    assert(StudioMeshPass::Handled(true,true,true));
}
