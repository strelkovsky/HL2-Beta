#include "../studio_mesh_face_apply.h"
#include <cassert>
#include <map>
#include <string>
struct Var {
 int calls=0, size=0; float values[4]={};
 void SetVecValue(const float *v,int n) { ++calls;size=n;for(int i=0;i<n;++i)values[i]=v[i]; }
 void SetFloatValue(float v) { ++calls;size=1;values[0]=v; }
};
struct Material {
 std::map<std::string,Var> vars;
 Var *FindVar(const char *name,bool *found,bool) { auto i=vars.find(name);*found=i!=vars.end();return *found?&i->second:0; }
};
int main() {
 Material mat; const char *names[]={"$eyeorigin","$eyeup","$irisu","$irisv","$glintu","$glintv","$forward","$illumfactor"};
 for(auto name:names) mat.vars[name]=Var();
 StudioMeshFace face={};face.eye=true;face.glint=true;face.mouth=true;face.eyeOrigin[0]=2;face.irisU[3]=3;face.glintV[2]=4;face.mouthForward[1]=5;face.mouthIllumination=0.75f;
 StudioMeshFaceApply::Apply(&mat,face);
 assert(mat.vars["$eyeorigin"].values[0]==2 && mat.vars["$irisu"].values[3]==3 && mat.vars["$glintv"].values[2]==4);
 assert(mat.vars["$forward"].values[1]==5 && mat.vars["$illumfactor"].values[0]==0.75f);
 for(auto name:names) assert(mat.vars[name].calls==1);
 mat.vars.erase("$illumfactor"); face.eye=false; face.glint=false;
 StudioMeshFaceApply::Apply(&mat,face);
 assert(mat.vars["$forward"].calls==1 && mat.vars["$glintu"].calls==1);
 StudioMeshFaceApply::Apply(static_cast<Material *>(0),face);
}
