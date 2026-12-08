// Exercise SE2007-style pose grid selection against the retail citizen model.
#include "../mdl44_blend_pose.h"
#include "../mdl44_virtual.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
static std::vector<unsigned char> Read(const char *path)
{ std::ifstream f(path,std::ios::binary); return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>()); }
int main(int argc,char **argv)
{
 if(argc!=4) return 2;
 std::vector<unsigned char> bytes=Read(argv[1]); Mdl44Sequence::Data sequences;
 assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),sequences));
 const Mdl44Sequence::Sequence *walk=Mdl44Sequence::Find(sequences,"walk_all"); assert(walk);
 const size_t index=static_cast<size_t>(walk-&sequences.sequences[0]); Mdl44Blend::Grid grid;
 assert(Mdl44Blend::ParseGrid(bytes.data(),bytes.size(),index,grid));
 assert(grid.width==9 && grid.height==1 && grid.axis[0].parameter>=0);
 std::vector<Mdl44Blend::PoseParameter> groupParameters; assert(Mdl44Blend::ParseParameters(bytes.data(),bytes.size(),groupParameters));
 assert(!std::strcmp(groupParameters[grid.axis[0].parameter].name,"move_yaw"));
 std::vector<float> values(grid.parameterCount,0.5f); Mdl44Blend::Weights weights;
 values[grid.axis[0].parameter]=0.0f; assert(Mdl44Blend::Calculate(grid,values.data(),values.size(),weights));
 assert(weights.animation[0]==0 && weights.weight[0]>0.999f);
 values[grid.axis[0].parameter]=0.5f; assert(Mdl44Blend::Calculate(grid,values.data(),values.size(),weights));
 assert(weights.animation[0]==3 || weights.animation[0]==4);
 float middle=0; for(int i=0;i<4;++i) if(weights.animation[i]==4) middle+=weights.weight[i]; assert(middle>0.999f);
 values[grid.axis[0].parameter]=0.5625f; assert(Mdl44Blend::Calculate(grid,values.data(),values.size(),weights));
 float left=0,right=0; for(int i=0;i<4;++i) { if(weights.animation[i]==4) left+=weights.weight[i]; if(weights.animation[i]==5) right+=weights.weight[i]; }
 assert(left>0.49f && left<0.51f && right>0.49f && right<0.51f);
 Mdl44Skeleton::Skeleton skeleton; Mdl44Animation::Animations animations;
 std::vector<unsigned char> ani=Read(argv[2]);
 assert(Mdl44Skeleton::Parse(bytes.data(),bytes.size(),skeleton));
 assert(Mdl44Animation::Parse(bytes.data(),bytes.size(),animations));
 std::vector<int> bones(skeleton.bones.size()); for(size_t i=0;i<bones.size();++i) bones[i]=static_cast<int>(i);
 std::vector<unsigned char> masterBytes=Read(argv[3]);
 Mdl44Skeleton::Skeleton masterSkeleton; Mdl44Sequence::Data masterSeq; Mdl44Animation::Animations masterAnim;
 std::vector<Mdl44Blend::PoseParameter> masterParameters;
 assert(Mdl44Skeleton::Parse(masterBytes.data(),masterBytes.size(),masterSkeleton));
 assert(Mdl44Sequence::Parse(masterBytes.data(),masterBytes.size(),masterSeq));
 assert(Mdl44Animation::Parse(masterBytes.data(),masterBytes.size(),masterAnim));
 assert(Mdl44Blend::ParseParameters(masterBytes.data(),masterBytes.size(),masterParameters));
 StudioVirtual::Model virtualModel;
 assert(virtualModel.Append("master",masterSkeleton,masterAnim,masterSeq,&masterParameters));
 assert(virtualModel.Append("citizen_shared",skeleton,animations,sequences,&groupParameters));
 const std::vector<int> &poseMap=virtualModel.Groups()[1].masterPose;
 assert(poseMap.size()==grid.parameterCount);
 const int mapped=poseMap[grid.axis[0].parameter];
 assert(mapped>=0 && !std::strcmp(virtualModel.PoseParameters()[mapped].name,"move_yaw"));
 Mdl44Pose::Source source={bytes.data(),ani.data(),bytes.size(),ani.size(),&skeleton,&animations,&sequences,&bones};
 std::vector<Mdl44Animation::LocalPose> poseA,poseB,poseMid;
 values[grid.axis[0].parameter]=0.5f; assert(Mdl44Blend::SampleGrid(source,index,0.35f,values.data(),values.size(),poseA));
 values[grid.axis[0].parameter]=0.625f; assert(Mdl44Blend::SampleGrid(source,index,0.35f,values.data(),values.size(),poseB));
 values[grid.axis[0].parameter]=0.5625f; assert(Mdl44Blend::SampleGrid(source,index,0.35f,values.data(),values.size(),poseMid));
 assert(poseA.size()==poseB.size() && poseA.size()==poseMid.size() && !poseA.empty());
 float delta=0; for(size_t i=0;i<poseA.size();++i) for(int k=0;k<3;++k) {
  delta+=std::fabs(poseA[i].position[k]-poseB[i].position[k]);
  assert(std::fabs(poseMid[i].position[k]-(poseA[i].position[k]+poseB[i].position[k])*0.5f)<0.001f);
 }
 assert(delta>0.001f);
 source.localPoseParameters=values.data(); source.localPoseParameterCount=values.size(); source.sampleBlend=&Mdl44Blend::SampleGrid;
 std::vector<Mdl44Animation::LocalPose> composed(skeleton.bones.size());
 for(size_t i=0;i<composed.size();++i) { std::memcpy(composed[i].position,skeleton.bones[i].position,sizeof(composed[i].position)); std::memcpy(composed[i].rotation,skeleton.bones[i].quaternion,sizeof(composed[i].rotation)); }
 assert(Mdl44Pose::Accumulate(source,index,0.35f,1.0f,composed));
 float applied=0; for(size_t i=0;i<composed.size();++i) for(int k=0;k<3;++k) applied+=std::fabs(composed[i].position[k]-skeleton.bones[i].position[k]);
 assert(applied>0.001f);
 // A multi-animation sequence used as an overlay must receive pose parameters.
 // The old collision/attachment path omitted the blend callback and skipped it.
 std::vector<Mdl44Animation::LocalPose> unblended(skeleton.bones.size());
 for(size_t i=0;i<unblended.size();++i) { std::memcpy(unblended[i].position,skeleton.bones[i].position,sizeof(unblended[i].position)); std::memcpy(unblended[i].rotation,skeleton.bones[i].quaternion,sizeof(unblended[i].rotation)); }
 Mdl44Pose::Source withoutBlend=source; withoutBlend.sampleBlend=NULL;
 assert(!Mdl44Pose::Accumulate(withoutBlend,index,0.35f,1.0f,unblended));
 std::vector<Mdl44Animation::LocalPose> another=unblended;
 values[grid.axis[0].parameter]=0.5f;
 assert(Mdl44Pose::Accumulate(source,index,0.35f,1.0f,another));
 float poseDifference=0; for(size_t i=0;i<another.size();++i) for(int k=0;k<3;++k) poseDifference+=std::fabs(another[i].position[k]-composed[i].position[k]);
 assert(poseDifference>0.001f);
 // Retail body pose keys descend. Select intervals as SE2007 does.
 const Mdl44Sequence::Sequence *body=Mdl44Sequence::Find(sequences,"body_rot_z"); assert(body);
 Mdl44Blend::Grid descending;
 assert(Mdl44Blend::ParseGrid(bytes.data(),bytes.size(),static_cast<size_t>(body-&sequences.sequences[0]),descending));
 assert(descending.axis[0].keys.size()==3 && descending.axis[0].keys[0]>descending.axis[0].keys[1] && descending.axis[0].keys[1]>descending.axis[0].keys[2]);
 const int param=descending.axis[0].parameter; assert(param>=0);
 std::vector<float> poseValues(descending.parameterCount,0.0f);
 const Mdl44Blend::PoseParameter &desc=groupParameters[param];
 for(int k=0;k<3;++k)
 {
  poseValues[param]=(descending.axis[0].keys[k]-desc.start)/(desc.end-desc.start);
  Mdl44Blend::Weights result; assert(Mdl44Blend::Calculate(descending,poseValues.data(),poseValues.size(),result));
  float selected=0; for(int j=0;j<4;++j) if(result.animation[j]==static_cast<unsigned>(k)) selected+=result.weight[j];
  assert(selected>0.999f);
 }
 // Cached one-frame samples and grids must reproduce the uncached result.
 std::unordered_map<size_t,std::vector<Mdl44Animation::LocalPose> > staticCache;
 std::unordered_map<size_t,Mdl44Blend::Grid> gridCache;
 source.staticPoseCache=&staticCache; source.blendGridCache=&gridCache;
 const size_t bodyIndex=static_cast<size_t>(body-&sequences.sequences[0]);
 std::vector<Mdl44Animation::LocalPose> first,again,reference;
 assert(Mdl44Blend::SampleGrid(source,bodyIndex,0.0f,poseValues.data(),poseValues.size(),first));
 assert(!gridCache.empty() && !staticCache.empty());
 assert(Mdl44Blend::SampleGrid(source,bodyIndex,0.0f,poseValues.data(),poseValues.size(),again));
 Mdl44Pose::Source uncached=source; uncached.staticPoseCache=NULL; uncached.blendGridCache=NULL;
 assert(Mdl44Blend::SampleGrid(uncached,bodyIndex,0.0f,poseValues.data(),poseValues.size(),reference));
 assert(first.size()==reference.size() && first.size()==again.size());
 for(size_t i=0;i<first.size();++i)
 {
  for(int j=0;j<3;++j) assert(std::fabs(first[i].position[j]-reference[i].position[j])<1e-6f && std::fabs(again[i].position[j]-reference[i].position[j])<1e-6f);
  for(int j=0;j<4;++j) assert(std::fabs(first[i].rotation[j]-reference[i].rotation[j])<1e-6f && std::fabs(again[i].rotation[j]-reference[i].rotation[j])<1e-6f);
 }
 // Exercise the two-dimensional case independently of the 9x1 retail walk grid.
 Mdl44Blend::Grid two; two.width=2; two.height=2;
 Mdl44Blend::PoseParameter px={"x",0.0f,1.0f,0.0f}, py={"y",0.0f,1.0f,0.0f};
 two.parameterCount=2; two.axis[0].poseStart=px.start; two.axis[0].poseEnd=px.end; two.axis[0].poseLoop=px.loop;
 two.axis[1].poseStart=py.start; two.axis[1].poseEnd=py.end; two.axis[1].poseLoop=py.loop;
 for(int axis=0;axis<2;++axis) { two.axis[axis].parameter=axis; two.axis[axis].start=0.0f; two.axis[axis].end=1.0f; }
 float xy[2]={0.25f,0.75f}; Mdl44Blend::Weights bilinear;
 assert(Mdl44Blend::Calculate(two,xy,2,bilinear));
 const float expected[4]={0.1875f,0.0625f,0.5625f,0.1875f};
 for(int i=0;i<4;++i) { assert(bilinear.animation[i]==static_cast<unsigned int>(i)); assert(std::fabs(bilinear.weight[i]-expected[i])<0.0001f); }
 assert(!Mdl44Blend::Calculate(two,xy,1,bilinear));
 Mdl44Blend::Grid unchanged=grid; std::vector<unsigned char> broken=bytes;
 const size_t start=static_cast<size_t>(Mdl44Skeleton::ReadI32(broken.data(),192))+index*212;
 int32_t invalid=0x7fffffff; std::memcpy(broken.data()+start+160,&invalid,4);
 assert(!Mdl44Blend::ParseGrid(broken.data(),broken.size(),index,grid)); assert(grid.width==unchanged.width);
 std::printf("%s: %dx%d, pose %s; midpoint and interpolation verified\n",argv[1],grid.width,grid.height,groupParameters[grid.axis[0].parameter].name);
}
