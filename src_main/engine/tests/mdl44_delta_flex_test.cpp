// Run with a matching MDL 44, VVD and VTX containing real delta-flex groups.
#include "../mdl44_model.h"
#include "../mdl44_flex.h"
#include "../../studiorender/studio_mesh_flex_blend.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cmath>

static std::vector<unsigned char> Read(const char *path)
{
    std::ifstream f(path,std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
}
struct FlexSource : IStudioMeshFlexSource
{
    const Mdl44Flex::Mesh &mesh;
    const std::vector<float> &weights;
    FlexSource(const Mdl44Flex::Mesh &m,const std::vector<float> &w) : mesh(m),weights(w) {}
    unsigned int VertexCount() const { return mesh.vertexCount; }
    unsigned int FlexCount() const { return static_cast<unsigned int>(mesh.flexes.size()); }
    bool Flex(unsigned int i,StudioMeshFlex &out) const
    {
        if(i>=mesh.flexes.size()) return false;
        const Mdl44Flex::Flex &f=mesh.flexes[i];
        std::memcpy(out.target,f.target,sizeof(out.target));
        out.leftWeight=weights[f.desc]; out.rightWeight=f.pair ? weights[f.pair] : out.leftWeight;
        out.deltas=f.deltas.empty() ? NULL : &f.deltas[0]; out.deltaCount=static_cast<unsigned int>(f.deltas.size());
        return true;
    }
};
int main(int argc,char **argv)
{
    if(argc!=4) return 2;
    std::vector<unsigned char> mdl=Read(argv[1]),vvd=Read(argv[2]),vtx=Read(argv[3]);
    Mdl44::StudioModel model; Mdl44Flex::Data flex;
    if(!model.Load(mdl.data(),mdl.size(),vvd.data(),vvd.size(),vtx.data(),vtx.size(),false) ||
       !Mdl44Flex::Parse(mdl.data(),mdl.size(),flex)) return 3;
    int jaw=-1;
    for(size_t i=0;i<flex.controllers.size();++i)
        if(flex.controllers[i].name=="jaw_drop") jaw=static_cast<int>(i);
    if(jaw<0) return 4;
    std::vector<float> controls(flex.controllers.size(),0),neutral,open;
    if(!Mdl44Flex::Evaluate(flex,controls.data(),controls.size(),neutral)) return 5;
    controls[jaw]=1;
    if(!Mdl44Flex::Evaluate(flex,controls.data(),controls.size(),open)) return 6;
    unsigned int groups=0, flexed=0, moved=0; float maxDisplacement=0;
    for(const auto &mesh:flex.meshes)
    {
        std::vector<StudioMeshVertexDelta> a,b;
        FlexSource sa(mesh,neutral),sb(mesh,open);
        if(!StudioMeshFlexBlend::Build(sa,a) || !StudioMeshFlexBlend::Build(sb,b)) return 7;
        for(size_t g=0;;++g)
        {
            Mdl44::GroupView group;
            if(!model.Group(mesh.body,mesh.model,0,mesh.mesh,g,group)) break;
            if(!(group.Flags() & Vtx7::STRIPGROUP_IS_DELTA_FLEXED)) continue;
            ++groups;
            for(size_t v=0;v<group.VertexCount();++v)
            {
                Mdl44::OptimizedVertex vertex;
                if(!group.Vertex(v,vertex) || vertex.meshVertex>=a.size()) return 8;
                const unsigned int index=vertex.meshVertex;
                float squared=0;
                for(int axis=0;axis<3;++axis) { float d=b[index].position[axis]-a[index].position[axis]; squared+=d*d; }
                if(squared>1e-10f) { ++moved; if(squared>maxDisplacement) maxDisplacement=squared; }
                ++flexed;
            }
        }
    }
    std::printf("%s: %u delta-flex groups, %u vertices, %u moved by jaw_drop, max %.4f\n",argv[1],groups,flexed,moved,std::sqrt(maxDisplacement));
    return groups && moved ? 0 : 9;
}
