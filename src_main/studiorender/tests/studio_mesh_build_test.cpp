#include "../studio_mesh_build.h"
#include <cassert>
#include <vector>

struct Mesh {};
struct Builder
{
    int vertices=0, indices=0, ends=0, pending=0;
    std::vector<int> written;
    void Begin(Mesh *,int,int v,int i) { vertices=v; indices=i; }
    void Index(int i) { pending=i; }
    void AdvanceIndex() { written.push_back(pending); }
    void End() { ++ends; }
};

int main()
{
    Mesh mesh; Builder builder; std::vector<int> vertices;
    auto write=[&](Builder &,int i) { vertices.push_back(i); return i!=1; };
    auto index=[](int i) { const int values[]={2,0,1}; return values[i]; };
    assert(!StudioMeshBuild::Build(builder,&mesh,0,3,3,write,index));
    assert(builder.vertices==3 && builder.indices==3 && builder.ends==1);
    assert(vertices.size()==3 && builder.written.size()==3);
    assert(builder.written[0]==2 && builder.written[1]==0 && builder.written[2]==1);
    Builder empty;
    assert(StudioMeshBuild::Build(empty,&mesh,0,0,0,write,index) && empty.ends==1);
    assert(!StudioMeshBuild::Build(empty,&mesh,0,-1,0,write,index) && empty.ends==1);
    assert(!StudioMeshBuild::Build(empty,static_cast<Mesh *>(0),0,0,0,write,index) && empty.ends==1);
}
