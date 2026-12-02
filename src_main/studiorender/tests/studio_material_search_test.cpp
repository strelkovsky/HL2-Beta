#include "../../public/studio_material_search.h"
#include <cassert>
#include <string>
#include <vector>

struct Names { std::vector<std::string> paths, materials; };
static const char *MaterialName(const void *p,size_t i) { return static_cast<const Names *>(p)->materials[i].c_str(); }
static const char *Path(const void *p,size_t i) { return static_cast<const Names *>(p)->paths[i].c_str(); }
int main()
{
    Names names; names.paths.push_back("models/first/"); names.paths.push_back("models/second/"); names.paths.push_back("models/third/");
    StudioMaterialView view(&names,0,names.paths.size(),0,Path);
    std::vector<std::string> tried;
    assert(StudioMaterialSearch::Visit(view,"skin",false,[&](const char *name) { tried.push_back(name); return tried.size()==2; }));
    assert(tried.size()==2 && tried[0]=="models/first/skin" && tried[1]=="models/second/skin");
    tried.clear();
    assert(!StudioMaterialSearch::Visit(view,"missing",false,[&](const char *name) { tried.push_back(name); return false; }));
    assert(tried.size()==3 && tried[2]=="models/third/missing");
    StudioMaterialView empty(&names,0,0,0,Path);
    tried.clear();
    assert(StudioMaterialSearch::Visit(empty,"bare",true,[&](const char *name) { tried.push_back(name); return true; }));
    assert(tried.size()==1 && tried[0]=="bare");
    assert(!StudioMaterialSearch::Visit(empty,"bare",false,[&](const char *) { return true; }));
    assert(!StudioMaterialSearch::Visit(view,0,true,[&](const char *) { return true; }));
    assert(!StudioMaterialSearch::Visit(view,"",true,[&](const char *) { return true; }));
    Names catalog; catalog.materials = { "first", "missing", "alias", "second" };
    StudioMaterialView list(&catalog,catalog.materials.size(),0,MaterialName,Path);
    int first=1, second=2, sentinel=3;
    int *out[3]={&sentinel,&sentinel,&sentinel};
    const auto resolve = [&](const char *name) -> int * {
        if (std::string(name)=="first" || std::string(name)=="alias") return &first;
        return std::string(name)=="second" ? &second : nullptr;
    };
    assert(StudioMaterialSearch::Collect(list,3,out,resolve)==2);
    assert(out[0]==&first && out[1]==&second && out[2]==&sentinel);
    out[0]=out[1]=&sentinel;
    assert(StudioMaterialSearch::Collect(list,1,out,resolve)==1 && out[0]==&first && out[1]==&sentinel);
    assert(StudioMaterialSearch::Collect(list,0,out,resolve)==0);
    assert(StudioMaterialSearch::Collect(list,3,static_cast<int **>(nullptr),resolve)==0);
    Names longPath; longPath.paths.push_back(std::string(300,'x')+"/");
    StudioMaterialView longView(&longPath,0,1,0,Path);
    assert(StudioMaterialSearch::Visit(longView,"skin",false,[&](const char *name) { return std::string(name)==longPath.paths[0]+"skin"; }));
}
