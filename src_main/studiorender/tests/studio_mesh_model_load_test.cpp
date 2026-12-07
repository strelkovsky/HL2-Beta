#include "../studio_mesh_model_load.h"
#include <cassert>
#include <cstring>
#include <utility>
#include <limits>

class Mesh : public IStudioMeshSource
{
public:
    virtual unsigned int VertexCount() const { return 3; }
    virtual unsigned int IndexCount() const { return 3; }
    virtual bool Vertex(unsigned int, StudioMeshVertex &) const { return false; }
    virtual bool Index(unsigned int, uint16_t &) const { return false; }
    virtual unsigned int StripCount() const { return 0; }
    virtual bool Strip(unsigned int, StudioMeshStrip &) const { return false; }
    virtual bool BoneState(unsigned int, unsigned int, int32_t &, int32_t &) const { return false; }
};
class Model : public IStudioMeshModelSource4
{
public:
    bool invalidMaterial=false, invalidReplacement=false, missingGroup=false, invalidGroupCount=false; Mesh mesh;
    static const char *Lookup(const void *,size_t i) { return i==0 ? "lod0" : "alternate"; }
    virtual bool Counts(unsigned int &b, unsigned int &s, unsigned int &l) const { b=1;s=2;l=2;return true; }
    virtual bool BodyPart(unsigned int b,int &base,unsigned int &m) const { base=1;m=1;return b==0; }
    virtual bool MeshCount(unsigned int,unsigned int,unsigned int &m) const { m=1;return true; }
    virtual bool PrepareMesh(unsigned int,unsigned int,unsigned int) { return true; }
    virtual StudioMaterialView Materials() const { return StudioMaterialView(NULL,2,0,Lookup,NULL); }
    virtual bool MaterialName(unsigned int skin,unsigned int lod,const char *&name) const
    { if (invalidMaterial) return false; name=skin==0 ? (lod ? "lod1" : "lod0") : "alternate"; return true; }
    virtual bool MaterialIndex(unsigned int skin,unsigned int &material) const
    { if (invalidMaterial) return false; material=skin; return true; }
    virtual bool ReplacementCount(unsigned int lod,unsigned int &count) const { count=lod ? 2 : 0;return true; }
    virtual bool Replacement(unsigned int,unsigned int entry,unsigned int &material,const char *&name) const
    { if(invalidReplacement) return false; material=0;name=entry==0 ? "lod1" : "ignored_duplicate";return true; }
    virtual bool LodSwitchPoint(unsigned int,float &out) const { out=0; return true; }
    virtual bool GroupCount(unsigned int,unsigned int &count) const { count=2; return !invalidGroupCount; }
    virtual const IStudioMeshSource *Group(unsigned int,unsigned int i,bool &hardware,bool &flex)
    { hardware=(i==0); flex=false; return i<2 && !(missingGroup && i==1) ? &mesh : NULL; }
};
class Collection
{
public:
    unsigned int added=0, parts=0, resolved=0; int material=1;
    void Swap(Collection &other) { std::swap(added,other.added); std::swap(parts,other.parts); std::swap(resolved,other.resolved); }
    void ClearBodyParts() { parts=0; }
    bool AddBodyPart(int base,unsigned int models) { ++parts;return base==1 && models==1; }
    bool ResolveModelMaterials(const StudioMaterialView &,const char *const *names,unsigned int count,unsigned int lod,int **out)
    {
        ++resolved; assert(count==2 && !std::strcmp(names[0],lod ? "lod1" : "lod0"));
        assert(!std::strcmp(names[1],"alternate")); out[0]=&material;out[1]=&material;return true;
    }
    bool AddModelGroup(int *const *,unsigned int,const IStudioMeshSource &,unsigned int,unsigned int,unsigned int,unsigned int,
                       bool hardware,bool,bool allowSoftware,bool &skipped)
    { skipped=!hardware && !allowSoftware; if(!skipped) ++added; return true; }
    unsigned int Count() const { return added; }
};
class GeometryModel : public IStudioGeometrySource
{
public:
    Model base; bool invalidView=false, missingGroup=false;
    unsigned char bytes[3*sizeof(Vtx7::Vertex)+3*sizeof(uint16_t)]={};
    virtual bool Counts(unsigned int &b,unsigned int &s,unsigned int &l) const { return base.Counts(b,s,l); }
    virtual bool BodyPart(unsigned int b,int &n,unsigned int &m) const { return base.BodyPart(b,n,m); }
    virtual bool MeshCount(unsigned int b,unsigned int m,unsigned int &n) const { return base.MeshCount(b,m,n); }
    virtual bool PrepareMesh(unsigned int b,unsigned int m,unsigned int k) { return base.PrepareMesh(b,m,k); }
    virtual StudioMaterialView Materials() const { return base.Materials(); }
    virtual bool MaterialIndex(unsigned int skin,unsigned int &material) const { return base.MaterialIndex(skin,material); }
    virtual bool ReplacementCount(unsigned int lod,unsigned int &count) const { return base.ReplacementCount(lod,count); }
    virtual bool Replacement(unsigned int lod,unsigned int entry,unsigned int &material,const char *&name) const
    { return base.Replacement(lod,entry,material,name); }
    virtual bool LodSwitchPoint(unsigned int lod,float &out) const { return base.LodSwitchPoint(lod,out); }
    virtual bool GroupCount(unsigned int lod,unsigned int &count) const { return base.GroupCount(lod,count); }
    virtual bool NativeGroup(unsigned int,unsigned int group,StudioNativeMeshView &out,bool &hardware,bool &flex) const
    {
        if (missingGroup && group==1) return false;
        out.vtx=bytes; out.vtxSize=sizeof(bytes); out.vertexCount=3;
        out.indexStart=3*sizeof(Vtx7::Vertex); out.indexCount=3;
        if (invalidView && group==1) out.vertexStart=sizeof(bytes);
        hardware=group==0; flex=false; return true;
    }
};
int main()
{
    Model model; Collection hardware; unsigned int skipped=0;
    assert((StudioMeshModelLoad::Load<Collection,int>(model,hardware,false,skipped)));
    assert(hardware.parts==1 && hardware.resolved==2 && hardware.added==2 && skipped==2);
    Collection software; skipped=0;
    assert((StudioMeshModelLoad::Load<Collection,int>(model,software,true,skipped)));
    assert(software.added==4 && skipped==0);
    Collection replacement; skipped=0;
    assert((StudioMeshModelLoad::LoadWithReplacements<Collection,int>(model,replacement,true,skipped)));
    assert(replacement.resolved==2 && replacement.added==4 && skipped==0);
    Collection badReplacement; model.invalidReplacement=true;
    assert((!StudioMeshModelLoad::LoadWithReplacements<Collection,int>(model,badReplacement,true,skipped)));
    assert(badReplacement.added==2); model.invalidReplacement=false;
    Collection invalid; model.invalidMaterial=true;
    assert((!StudioMeshModelLoad::Load<Collection,int>(model,invalid,true,skipped)));
    assert(invalid.added==0);
    // A replacement failing after the first LOD leaves the old collection and
    // the caller's skipped count intact; a fresh retry commits atomically.
    Collection current,failed; current.added=11; current.parts=3; skipped=7;
    model.invalidMaterial=false; model.invalidReplacement=true;
    const auto loadReplacement=[&](Collection &target,unsigned int &count) {
        return StudioMeshModelLoad::LoadWithReplacements<Collection,int>(model,target,false,count);
    };
    assert(!StudioMeshModelLoad::Replace(current,failed,skipped,loadReplacement));
    assert(current.added==11 && current.parts==3 && skipped==7 && failed.added==1);
    Collection retry; model.invalidReplacement=false;
    assert(StudioMeshModelLoad::Replace(current,retry,skipped,loadReplacement));
    assert(current.added==2 && current.parts==1 && skipped==9);
    assert(retry.added==11 && retry.parts==3);
    Collection overflow; skipped=(std::numeric_limits<unsigned int>::max)();
    assert(!StudioMeshModelLoad::Replace(current,overflow,skipped,loadReplacement));
    assert(current.added==2 && skipped==(std::numeric_limits<unsigned int>::max)());

    // A group missing within the declared range must reject the entire upload,
    // without replacing previously usable geometry or changing skipped count.
    Collection countedCurrent,countedFailed; countedCurrent.added=9; skipped=3;
    model.missingGroup=true;
    const auto loadCounted=[&](Collection &target,unsigned int &count) {
        return StudioMeshModelLoad::LoadWithReplacements<Collection,int>(model,target,true,count,&model);
    };
    assert(!StudioMeshModelLoad::Replace(countedCurrent,countedFailed,skipped,loadCounted));
    assert(countedCurrent.added==9 && countedFailed.added==1 && skipped==3);
    model.missingGroup=false; model.invalidGroupCount=true;
    Collection invalidCount;
    assert(!StudioMeshModelLoad::Replace(countedCurrent,invalidCount,skipped,loadCounted));
    assert(countedCurrent.added==9 && invalidCount.added==0 && skipped==3);
    model.invalidGroupCount=false;
    Collection countedRetry;
    assert(StudioMeshModelLoad::Replace(countedCurrent,countedRetry,skipped,loadCounted));
    assert(countedCurrent.added==4 && countedRetry.added==9 && skipped==3);

    GeometryModel geometry; Collection geometryCurrent,geometryCandidate; geometryCurrent.added=7; skipped=0;
    const auto loadGeometry=[&](Collection &target,unsigned int &count) {
        return StudioMeshModelLoad::LoadGeometry<Collection,int>(geometry,target,true,count);
    };
    geometry.invalidView=true;
    assert(!StudioMeshModelLoad::Replace(geometryCurrent,geometryCandidate,skipped,loadGeometry));
    assert(geometryCurrent.added==7 && geometryCandidate.added==1 && skipped==0);
    geometry.invalidView=false; geometry.missingGroup=true;
    Collection missingCandidate;
    assert(!StudioMeshModelLoad::Replace(geometryCurrent,missingCandidate,skipped,loadGeometry));
    assert(geometryCurrent.added==7 && missingCandidate.added==1 && skipped==0);
    geometry.missingGroup=false; Collection validCandidate;
    assert(StudioMeshModelLoad::Replace(geometryCurrent,validCandidate,skipped,loadGeometry));
    assert(geometryCurrent.added==4 && validCandidate.added==7);
}
