// mdl44_lod_layout_test <model.mdl> <model.vvd> <model.dx80.vtx>
#include "../mdl44_model.h"
#include <cstdio>
#include <fstream>
#include <iterator>

static std::vector<unsigned char> Read(const char *name)
{
    std::ifstream file(name,std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
}
int main(int argc,char **argv)
{
    if (argc!=4) return 2;
    const std::vector<unsigned char> mdl=Read(argv[1]),vvd=Read(argv[2]),vtx=Read(argv[3]);
    if (mdl.size()<12) return 3;
    Mdl44::StudioModel model;
    if (!model.Load(mdl.data(),mdl.size(),vvd.data(),vvd.size(),vtx.data(),vtx.size(),false)) return 4;
    const uint32_t checksum=static_cast<uint32_t>(model.Header()->checksum);
    Vvd4Native::Vertices root;
    if (!Vvd4Native::Load(vvd.data(),vvd.size(),checksum,0,root)) return 5;
    const StudioFormat::Header *header=model.Header();
    for (size_t lod=0;lod<model.LodCount();++lod)
    {
        Vvd4Native::Vertices reduced;
        if (!Vvd4Native::Load(vvd.data(),vvd.size(),checksum,static_cast<unsigned int>(lod),reduced)) return 6;
        size_t target=0;
        for (int b=0;b<header->numbodyparts;++b)
        {
            StudioFormat::bodypart_t part;
            if (!model.BodyPart(b,part)) return 7;
            for (int m=0;m<part.modelCount;++m)
            {
                StudioFormat::model_t submodel;
                if (!model.SubModel(b,m,submodel)) return 8;
                for (int k=0;k<submodel.meshCount;++k)
                {
                    StudioFormat::mesh_t mesh;
                    if (!StudioFormat::GeometryMesh(mdl.data(),mdl.size(),*header,b,m,k,mesh) || lod>=8 ||
                        mesh.lodVertexCount[lod]<0 || mesh.lodVertexCount[lod]>mesh.vertexCount) return 9;
                    const size_t start=static_cast<size_t>(submodel.vertexOffset/48)+mesh.vertexOffset;
                    const size_t count=static_cast<size_t>(mesh.lodVertexCount[lod]);
                    if (start>root.vertices.size() || count>root.vertices.size()-start ||
                        target>reduced.vertices.size() || count>reduced.vertices.size()-target) return 10;
                    for (size_t i=0;i<count;++i)
                    {
                        if (std::memcmp(&root.vertices[start+i],&reduced.vertices[target+i],sizeof(Vvd4Native::Vertex)) ||
                            (!root.tangents.empty() && std::memcmp(&root.tangents[start+i],&reduced.tangents[target+i],sizeof(Vvd4Native::Tangent))))
                        {
                            std::fprintf(stderr,"LOD %zu body %d model %d mesh %d vertex %zu differs\n",lod,b,m,k,i);
                            return 11;
                        }
                    }
                    for (size_t g=0;;++g)
                    {
                        Mdl44::GroupView group;
                        if (!model.Group(b,m,lod,k,g,group)) break;
                        for (size_t i=0;i<group.VertexCount();++i)
                        {
                            Mdl44::OptimizedVertex vertex;
                            if (!group.Vertex(i,vertex) || vertex.meshVertex>=count) return 12;
                        }
                    }
                    target+=count;
                }
            }
        }
        if (target!=reduced.vertices.size()) return 13;
    }
    std::printf("%s: %zu LODs, vertex/tangent prefixes and VTX indices verified\n",argv[1],model.LodCount());
    return 0;
}
