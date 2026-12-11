#include "../mdl44_flex.h"
#include "../../studiorender/studio_mesh_flex_blend.h"
#include "../../studiorender/studio_eye_eyelids.h"
static StudioEyelidInput EyelidInput(const Mdl44Flex::Eye &eye) {
 StudioEyelidInput input={};input.radius=eye.radius;input.nonFACS=eye.nonFACS;
 std::memcpy(input.up,eye.up,sizeof(input.up));std::memcpy(input.upper,eye.upper,sizeof(input.upper));std::memcpy(input.lower,eye.lower,sizeof(input.lower));
 std::memcpy(input.upperTarget,eye.upperTarget,sizeof(input.upperTarget));std::memcpy(input.lowerTarget,eye.lowerTarget,sizeof(input.lowerTarget));
 input.upperLid=eye.upperLid;input.lowerLid=eye.lowerLid;return input;
}
struct TestFlexSource : IStudioMeshFlexSource {
 const Mdl44Flex::Mesh &mesh; const std::vector<float> &weights;
 TestFlexSource(const Mdl44Flex::Mesh &m,const std::vector<float> &w):mesh(m),weights(w) {}
 unsigned int VertexCount() const { return mesh.vertexCount; }
 unsigned int FlexCount() const { return static_cast<unsigned int>(mesh.flexes.size()); }
 bool Flex(unsigned int i,StudioMeshFlex &out) const {
  if(i>=mesh.flexes.size())return false; const Mdl44Flex::Flex &f=mesh.flexes[i];
  std::memcpy(out.target,f.target,sizeof(out.target));out.leftWeight=weights[f.desc];out.rightWeight=f.pair?weights[f.pair]:out.leftWeight;
  out.deltas=f.deltas.empty()?NULL:&f.deltas[0];out.deltaCount=static_cast<unsigned int>(f.deltas.size());return true;
 }
};
#include <fstream>
#include <cstdio>
#include <cassert>
int main(int argc,char **argv) {
 if(argc!=2)return 2;std::ifstream file(argv[1],std::ios::binary);std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
 Mdl44Flex::Data data; if(!Mdl44Flex::Parse(bytes.data(),bytes.size(),data)){std::puts("parse failed");return 1;}
 std::printf("controllers=%zu descriptions=%zu rules=%zu flex_meshes=%zu\n",data.controllers.size(),data.descriptions.size(),data.rules.size(),data.meshes.size());
 assert(data.controllers.size()==54 && data.descriptions.size()==71 && data.rules.size()==63 && !data.meshes.empty());
 std::printf("eyes=%zu eye_meshes=%zu\n",data.eyes.size(),data.eyeMeshes.size());assert(data.eyes.size()==2 && data.eyeMeshes.size()==2);
 int eyeBone=-1;float eyeOrigin[3]={};
 for (size_t i=0;i<data.eyes.size();++i) {
  assert(Mdl44Flex::Eyeball(data,static_cast<int>(i),eyeBone,eyeOrigin));
  assert(eyeBone==data.eyes[i].bone && !std::memcmp(eyeOrigin,data.eyes[i].origin,sizeof(eyeOrigin)));
 }
 eyeBone=-7; eyeOrigin[0]=91;
 assert(!Mdl44Flex::Eyeball(data,-1,eyeBone,eyeOrigin));
 assert(!Mdl44Flex::Eyeball(data,static_cast<int>(data.eyes.size()),eyeBone,eyeOrigin));
 assert(!Mdl44Flex::Eyeball(data,0,eyeBone,NULL));
 assert(eyeBone==-7 && eyeOrigin[0]==91);

 // Header-backed description names agree with the SE2007 flex parser and
 // remain valid independently of whether meshes and rules are decoded.
 StudioFormat::Header header={};assert(StudioFormat::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header));
 for(size_t i=0;i<data.descriptions.size();++i) { const char *name=NULL;assert(StudioFormat::FlexDescription(bytes.data(),bytes.size(),header,static_cast<int>(i),name));assert(data.descriptions[i]==name); }
 const char *name="unchanged";assert(!StudioFormat::FlexDescription(bytes.data(),bytes.size(),header,-1,name));assert(!std::strcmp(name,"unchanged"));
 assert(!StudioFormat::FlexDescription(bytes.data(),bytes.size(),header,header.numflexdesc,name));
 StudioFormat::Header badDesc=header;badDesc.flexdescindex=header.length-1;
 assert(!StudioFormat::FlexDescription(bytes.data(),bytes.size(),badDesc,0,name));
 auto badName=bytes;int32_t invalidOffset=INT32_MAX;std::memcpy(badName.data()+header.flexdescindex,&invalidOffset,sizeof(invalidOffset));
 assert(!StudioFormat::FlexDescription(badName.data(),badName.size(),header,0,name));
 assert(data.mouths.size()==1 && data.mouths[0].bone==6 && data.descriptions[data.mouths[0].flexdesc]=="mouth");
 auto invalidMouth=bytes; std::memset(invalidMouth.data()+292,0xff,4); Mdl44Flex::Data rejected; assert(!Mdl44Flex::Parse(invalidMouth.data(),invalidMouth.size(),rejected));
 std::vector<float> controls(data.controllers.size(),0),output; assert(Mdl44Flex::Evaluate(data,controls.data(),controls.size(),output));
 int jaw=-1;for(size_t i=0;i<data.controllers.size();++i)if(data.controllers[i].name=="jaw_drop")jaw=(int)i;assert(jaw>=0);auto baseline=output;
 controls[jaw]=1;assert(Mdl44Flex::Evaluate(data,controls.data(),controls.size(),output));int changed=0;for(size_t i=0;i<output.size();++i)if(std::fabs(output[i]-baseline[i])>0.0001f)++changed;std::printf("jaw_drop changes %d flex outputs\n",changed);assert(changed>0);
 size_t moved=0;
 for(const auto &mesh:data.meshes) for(const auto &flex:mesh.flexes) {
  float before=Mdl44Flex::Ramp(flex,baseline[flex.desc]);
  float after=Mdl44Flex::Ramp(flex,output[flex.desc]);
  if(std::fabs(after-before)>0.0001f) for(const auto &delta:flex.deltas)
   if(std::fabs(delta.position[0])+std::fabs(delta.position[1])+std::fabs(delta.position[2])>0.0001f) ++moved;
 }
 std::printf("jaw_drop changes %zu vertex deltas\n",moved);assert(moved>0);
 // The renderer's generic blend must match the former MDL 44 calculation.
 for(const auto &mesh:data.meshes) {
  TestFlexSource source(mesh,output);std::vector<StudioMeshVertexDelta> actual,expected(mesh.vertexCount);
  assert(StudioMeshFlexBlend::Build(source,actual));
  for(const auto &flex:mesh.flexes) {
   const float left=Mdl44Flex::Ramp(flex,output[flex.desc]);
   const float right=flex.pair?Mdl44Flex::Ramp(flex,output[flex.pair]):left;
   for(const auto &delta:flex.deltas) {
    const float side=delta.side/255.0f,weight=left*(1-side)+right*side;
    for(int axis=0;axis<3;++axis) { expected[delta.index].position[axis]+=weight*delta.position[axis];expected[delta.index].normal[axis]+=weight*delta.normal[axis]; }
   }
  }
  assert(actual.size()==expected.size());
  for(size_t i=0;i<actual.size();++i) for(int axis=0;axis<3;++axis) {
   assert(std::fabs(actual[i].position[axis]-expected[i].position[axis])<0.00001f);
   assert(std::fabs(actual[i].normal[axis]-expected[i].normal[axis])<0.00001f);
  }
 }
 // A neutral lid controller must move the eyelid outputs, as in SE2007.
 const Mdl44Flex::Eye &eye=data.eyes[0];std::vector<float> face(data.descriptions.size(),0);
 face[eye.upper[1]]=1;face[eye.lower[1]]=1;const float up[3]={eye.up[0],eye.up[1],eye.up[2]};
 const float forward[3]={eye.forward[0],eye.forward[1],eye.forward[2]};
 const StudioEyelidInput eyelids=EyelidInput(eye);
 assert(StudioEyeEyelids::Compute(eyelids,up,forward,face.data(),static_cast<unsigned int>(face.size())));
 // Baseline from the previous engine implementation on the retail model.
 assert(std::fabs(face[eye.upperLid]-0.1493f)<0.0001f);
 assert(std::fabs(face[eye.lowerLid]+0.2398f)<0.0001f);
 auto invalidEye=eyelids;invalidEye.upperLid=static_cast<int>(face.size());auto unchanged=face;
 assert(!StudioEyeEyelids::Compute(invalidEye,up,forward,face.data(),static_cast<unsigned int>(face.size())) && face==unchanged);
 invalidEye=eyelids;invalidEye.nonFACS=true;assert(StudioEyeEyelids::Compute(invalidEye,NULL,NULL,NULL,0));
 std::printf("neutral eyelids: %.4f %.4f\n",face[eye.upperLid],face[eye.lowerLid]);
 assert(std::fabs(face[eye.upperLid])+std::fabs(face[eye.lowerLid])>0.001f);
 auto invalid=bytes; std::memset(invalid.data()+276,0xff,4); Mdl44Flex::Data parsed;assert(!Mdl44Flex::Parse(invalid.data(),invalid.size(),parsed));return 0;
}
