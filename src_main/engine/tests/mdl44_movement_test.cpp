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
 for(size_t i=0;i<clips.clips.size();++i) if(clips.clips[i].name=="a_WalkN") { walk=&clips.clips[i]; break; }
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
 Mdl44Virtual::Group group; group.animations=clips;
 for(size_t i=0;i<grid.parameters.size();++i) group.masterPose.push_back(static_cast<int>(i));
 std::vector<float> pose(grid.parameters.size(),0.5f); Mdl44Movement::Motion center,adjacent,blended;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,center));
 pose[grid.axis[0].parameter]=0.625f;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,adjacent));
 pose[grid.axis[0].parameter]=0.5625f;
 assert(Mdl44Movement::Sequence(data.data(),data.size(),group,*seq,grid,pose.data(),pose.size(),0,1,blended));
 for(int i=0;i<3;++i) assert(std::fabs(blended.position[i]-(center.position[i]+adjacent.position[i])*0.5f)<0.01f);
 std::vector<unsigned char> broken=data; int bad=0x7fffffff; std::memcpy(broken.data()+walk->offset+24,&bad,4);
 assert(!Mdl44Movement::Delta(broken.data(),broken.size(),*walk,0,1,loop,found));
 std::printf("%s: walk distance %.3f, half %.3f, looping and bounds verified\n",argv[1],full.position[0],half.position[0]);
}
