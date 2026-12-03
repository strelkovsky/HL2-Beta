#include "../studio_mesh_material_state.h"
#include <cassert>
struct Material
{
    float alpha, red, green, blue;
    void AlphaModulate(float value) { alpha=value; }
    void ColorModulate(float r,float g,float b) { red=r;green=g;blue=b; }
};
static bool DrawWithEarlyFailure(Material &material)
{
    const float color[]={0.2f,0.4f,0.8f};
    StudioMeshMaterialState<Material> state(&material,0.3f,color);
    assert(material.alpha==0.3f && material.red==0.2f && material.green==0.4f && material.blue==0.8f);
    return false;
}
int main()
{
    Material material={};
    assert(!DrawWithEarlyFailure(material));
    assert(material.alpha==1 && material.red==1 && material.green==1 && material.blue==1);
    { StudioMeshMaterialState<Material> state(&material,0.5f,NULL);
      assert(material.alpha==0.5f && material.red==1 && material.green==1 && material.blue==1); }
    assert(material.alpha==1 && material.red==1 && material.green==1 && material.blue==1);
}
