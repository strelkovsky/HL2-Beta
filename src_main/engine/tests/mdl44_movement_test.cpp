#include "../mdl44_movement.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int argc,char **argv)
{
 if(argc!=2) return 2;
 std::ifstream f(argv[1],std::ios::binary); std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
 Mdl44Animation::Animations clips; assert(Mdl44Animation::Parse(data.data(),data.size(),clips));
 const Mdl44Animation::Descriptor *walk=NULL;
 for(size_t i=0;i<clips.clips.size();++i) if(!std::strcmp(clips.clips[i].name,"a_WalkN")) { walk=&clips.clips[i]; break; }
 assert(walk); Mdl44Movement::Motion full,half,reverse,loop; bool found;
 assert(Mdl44Movement::Delta(data.data(),data.size(),*walk,0,1,full,found) && found);
 assert(full.position[0]>50 && std::fabs(full.position[1])<0.01f);
 assert(Mdl44Movement::Delta(data.data(),data.size(),*walk,0,0.5f,half,found) && found);
 assert(half.position[0]>0 && half.position[0]<full.position[0]);
 assert(Mdl44Movement::Delta(data.data(),data.size(),*walk,1,0,reverse,found) && found);
 assert(std::fabs(full.position[0]+reverse.position[0])<0.01f);
 assert(Mdl44Movement::Delta(data.data(),data.size(),*walk,0,2,loop,found) && found);
 assert(std::fabs(loop.position[0]-2*full.position[0])<0.01f);
 Mdl44Sequence::Data sequences; assert(Mdl44Sequence::Parse(data.data(),data.size(),sequences));
 const Mdl44Sequence::Sequence *seq=Mdl44Sequence::Find(sequences,"walk_all"); assert(seq);
 size_t index=static_cast<size_t>(seq-&sequences.sequences[0]); Mdl44Blend::Grid grid;
 assert(Mdl44Blend::ParseGrid(data.data(),data.size(),index,grid));
 StudioVirtual::Group group; group.animations=clips;
 for(size_t i=0;i<grid.parameterCount;++i) group.masterPose.push_back(static_cast<int>(i));
 std::vector<float> pose(grid.parameterCount,0.5f); Mdl44Movement::Motion center,adjacent,blended;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,center));
 pose[grid.axis[0].parameter]=0.625f;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,adjacent));
 pose[grid.axis[0].parameter]=0.5625f;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,blended));
 for(int i=0;i<3;++i) assert(std::fabs(blended.position[i]-(center.position[i]+adjacent.position[i])*0.5f)<0.01f);
 // Synthetic multi-block data exercises SE2007 velocity and distance math.
 std::vector<unsigned char> synthetic(28+2*44,0);
 int tableCount=2,tableOffset=28,endA=5,endB=10; float v0=10,v1=20,v2=0,one=1;
 std::memcpy(synthetic.data()+20,&tableCount,4);std::memcpy(synthetic.data()+24,&tableOffset,4);
 std::memcpy(synthetic.data()+28,&endA,4);std::memcpy(synthetic.data()+36,&v0,4);std::memcpy(synthetic.data()+40,&v1,4);std::memcpy(synthetic.data()+48,&one,4);
 std::memcpy(synthetic.data()+72,&endB,4);std::memcpy(synthetic.data()+80,&v1,4);std::memcpy(synthetic.data()+84,&v2,4);std::memcpy(synthetic.data()+92,&one,4);
 Mdl44Animation::Descriptor test={};test.offset=0;test.frames=11;test.fps=10;
 // Motion ends before the sequence. Crossing the last key must not drop
 // the final displacement, and the following frames must remain stationary.
 float first=15, last=25;
 std::memcpy(synthetic.data()+60,&first,4);
 std::memcpy(synthetic.data()+104,&last,4);
 Mdl44Animation::Descriptor hold=test; hold.frames=21;
 Mdl44Movement::Motion tail;
 assert(Mdl44Movement::Delta(synthetic.data(),synthetic.size(),hold,0.25f,0.75f,tail,found) && found && tail.position[0]==10);
 assert(Mdl44Movement::Delta(synthetic.data(),synthetic.size(),hold,0.5f,1,tail,found) && found && tail.position[0]==0);
 assert(Mdl44Movement::Delta(synthetic.data(),synthetic.size(),hold,0,1.75f,tail,found) && found && tail.position[0]==50);
 float velocity[3],phase; bool moving=false;
 assert(Mdl44Movement::Velocity(synthetic.data(),synthetic.size(),test,0.25f,velocity,moving) && moving && std::fabs(velocity[0]-30)<0.001f);
 assert(Mdl44Movement::Velocity(synthetic.data(),synthetic.size(),test,0.75f,velocity,moving) && moving && std::fabs(velocity[0]-20)<0.001f);
 assert(Mdl44Movement::DistanceCycle(synthetic.data(),synthetic.size(),test,0,phase) && phase==0);
 assert(Mdl44Movement::DistanceCycle(synthetic.data(),synthetic.size(),test,15,phase) && std::fabs(phase-0.5f)<0.001f);
 assert(Mdl44Movement::DistanceCycle(synthetic.data(),synthetic.size(),test,25,phase) && std::fabs(phase-1.0f)<0.001f);
 assert(Mdl44Movement::DistanceCycle(synthetic.data(),synthetic.size(),test,30,phase) && phase==1);
 phase=0.25f;assert(!Mdl44Movement::DistanceCycle(synthetic.data(),synthetic.size()-1,test,5,phase) && phase==0.25f);
 std::vector<unsigned char> constant=synthetic;std::memcpy(constant.data()+40,&v0,4);
 assert(Mdl44Movement::DistanceCycle(constant.data(),constant.size(),test,5,phase) && std::fabs(phase-0.25f)<0.001f);
 std::vector<unsigned char> stationary=synthetic;int zero=0;std::memcpy(stationary.data()+20,&zero,4);
 assert(Mdl44Movement::DistanceCycle(stationary.data(),stationary.size(),test,5,phase) && phase==1);
 assert(Mdl44Movement::Velocity(stationary.data(),stationary.size(),test,0.5f,velocity,moving) && !moving && velocity[0]==0);
 // The mixed sequence uses the same pose weights for velocity and distance as movement.
 float centerV[3],adjacentV[3],blendedV[3],centerT,adjacentT,blendedT;
 pose[grid.axis[0].parameter]=0.5f;
 assert(Mdl44Movement::SequenceVelocity(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0.25f,centerV));
 assert(Mdl44Movement::SequenceDistanceCycle(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),10,centerT));
 pose[grid.axis[0].parameter]=0.625f;
 assert(Mdl44Movement::SequenceVelocity(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0.25f,adjacentV));
 assert(Mdl44Movement::SequenceDistanceCycle(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),10,adjacentT));
 pose[grid.axis[0].parameter]=0.5625f;
 assert(Mdl44Movement::SequenceVelocity(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0.25f,blendedV));
 assert(Mdl44Movement::SequenceDistanceCycle(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),10,blendedT));
 for(int i=0;i<3;++i) assert(std::fabs(blendedV[i]-(centerV[i]+adjacentV[i])*0.5f)<0.01f);
 assert(std::fabs(blendedT-(centerT+adjacentT)*0.5f)<0.001f);
 std::vector<unsigned char> broken=data; int bad=0x7fffffff; std::memcpy(broken.data()+walk->offset+24,&bad,4);
 assert(!Mdl44Movement::Delta(broken.data(),broken.size(),*walk,0,1,loop,found));
 assert(!Mdl44Movement::Velocity(broken.data(),broken.size(),*walk,0.5f,velocity,moving));
 assert(!Mdl44Movement::DistanceCycle(broken.data(),broken.size(),*walk,10,phase));
 std::printf("%s: walk distance %.3f, half %.3f, looping and bounds verified\n",argv[1],full.position[0],half.position[0]);
}
