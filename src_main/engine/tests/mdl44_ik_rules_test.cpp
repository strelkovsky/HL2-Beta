// Standalone: mdl44_ik_rules_test <retail humans/male_shared.mdl> <retail Police_animations.mdl>
#include "../mdl44_ik_rules.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<unsigned char> mdl((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    Mdl44Animation::Animations animations;
    assert(Mdl44Animation::Parse(mdl.data(),mdl.size(),animations));
    assert(!animations.clips.empty());
    const Mdl44Animation::Descriptor clip=animations.clips[0];
    assert(clip.name == "@idle_subtle" && clip.ikRuleCount == 4 && clip.ikRuleOffset > 0);
    std::vector<Mdl44IK::Rule> rules;
    assert(Mdl44IK::ParseRules(mdl.data(),mdl.size(),NULL,0,animations,clip,rules));
    assert(rules.size()==4 && rules[0].type==3 && rules[0].chain==3);
    assert(rules[0].height==20.0f && rules[0].radius==2.5f);
    assert(rules[1].type==3 && rules[1].chain==2 && rules[2].type==4);
    int frame=0; float fraction=0,weight=0;
    assert(Mdl44IK::RuleFrame(rules[0],clip.frames,0.5f,frame,fraction,weight));
    assert(frame==139 && std::fabs(fraction-0.5f)<0.0001f && weight==1.0f);
    Mdl44IK::ErrorPose error={};
    assert(Mdl44IK::SampleError(mdl.data(),mdl.size(),NULL,0,rules[0],0,0,error));
    assert(std::fabs(error.position[0]-(-839.0f*0.003906369209f))<0.0001f);
    assert(std::fabs(error.position[1]-(-157.0f*0.003906369209f))<0.0001f);
    assert(Mdl44IK::SampleError(mdl.data(),mdl.size(),NULL,0,rules[0],frame,fraction,error));
    std::vector<unsigned char> constantMdl=mdl;
    const size_t compressed=rules[0].sourceOffset+static_cast<size_t>(rules[0].compressedErrorOffset);
    const int16_t stream=Mdl44Animation::ReadI16(constantMdl.data(),compressed+24);
    assert(stream>=36);
    constantMdl[compressed+stream]=1; constantMdl[compressed+stream+1]=1;
    assert(Mdl44IK::SampleError(constantMdl.data(),constantMdl.size(),NULL,0,rules[0],139,0.5f,error));
    assert(std::fabs(error.position[0]-(-839.0f*0.003906369209f))<0.0001f);
    Mdl44IK::Rule invalid=rules[0]; invalid.compressedErrorOffset=0x7fffffff;
    assert(!Mdl44IK::SampleError(mdl.data(),mdl.size(),NULL,0,invalid,0,0,error));
    invalid=rules[0]; invalid.start=0.8f; invalid.peak=0.2f;
    assert(!Mdl44IK::RuleFrame(invalid,clip.frames,0.5f,frame,fraction,weight));

    std::ifstream policeFile(argv[2],std::ios::binary);
    std::vector<unsigned char> police((std::istreambuf_iterator<char>(policeFile)),std::istreambuf_iterator<char>());
    Mdl44Animation::Animations policeAnimations;
    assert(Mdl44Animation::Parse(police.data(),police.size(),policeAnimations));
    assert(policeAnimations.clips.size()>17 && policeAnimations.clips[17].name=="@batonidle1");
    std::vector<Mdl44IK::Rule> policeRules;
    assert(Mdl44IK::ParseRules(police.data(),police.size(),NULL,0,policeAnimations,policeAnimations.clips[17],policeRules));
    assert(policeRules[0].errorOffset>0 && policeRules[0].compressedErrorOffset==0);
    assert(Mdl44IK::SampleError(police.data(),police.size(),NULL,0,policeRules[0],0,0,error));
    assert(std::fabs(error.position[0]-(-3.057f))<0.001f);
    float raw0,raw1;
    const size_t rawStart=policeRules[0].sourceOffset+static_cast<size_t>(policeRules[0].errorOffset);
    std::memcpy(&raw0,police.data()+rawStart,4); std::memcpy(&raw1,police.data()+rawStart+28,4);
    assert(Mdl44IK::SampleError(police.data(),police.size(),NULL,0,policeRules[0],0,0.5f,error));
    assert(std::fabs(error.position[0]-(raw0+raw1)*0.5f)<0.0001f);
    invalid=policeRules[0]; invalid.errorOffset=0x7fffffff;
    const Mdl44IK::ErrorPose previous=error;
    assert(!Mdl44IK::SampleError(police.data(),police.size(),NULL,0,invalid,0,0,error));
    assert(error.position[0]==previous.position[0]);

    Mdl44Animation::Descriptor bad=clip;
    bad.ikRuleOffset=0x7fffffff;
    assert(!Mdl44IK::ParseRules(mdl.data(),mdl.size(),NULL,0,animations,bad,rules));
    assert(rules.size()==4 && rules[0].type==3);
    bad=clip; bad.ikRuleCount=-1;
    assert(!Mdl44IK::ParseRules(mdl.data(),mdl.size(),NULL,0,animations,bad,rules));
    std::vector<unsigned char> corrupt=mdl;
    corrupt[0]='X';
    assert(!Mdl44IK::ParseRules(corrupt.data(),corrupt.size(),NULL,0,animations,clip,rules));

    // Exercise SE2007's external animblock-relative path independently of
    // whether the retail sample happens to store its rules in the MDL.
    std::vector<unsigned char> ani(8+16+152,0);
    std::memcpy(ani.data(),"IDAG",4); int32_t version=44; std::memcpy(ani.data()+4,&version,4);
    const size_t localRule=clip.offset+static_cast<size_t>(clip.ikRuleOffset);
    std::memcpy(ani.data()+24,mdl.data()+localRule,152);
    int32_t noAttachment=0; std::memcpy(ani.data()+24+120,&noAttachment,4);
    Mdl44Animation::Animations external=animations;
    external.blocks.resize(2); external.blocks[1].begin=8; external.blocks[1].end=static_cast<uint32_t>(ani.size());
    bad=clip; bad.block=1; bad.ikRuleCount=1; bad.ikRuleOffset=0; bad.blockIkRuleOffset=16;
    assert(Mdl44IK::ParseRules(mdl.data(),mdl.size(),ani.data(),ani.size(),external,bad,rules));
    assert(rules.size()==1 && rules[0].type==3 && rules[0].chain==3);
    external.blocks[1].end--;
    assert(!Mdl44IK::ParseRules(mdl.data(),mdl.size(),ani.data(),ani.size(),external,bad,rules));
    assert(rules.size()==1 && rules[0].chain==3);
    external.blocks[1].end++;
    ani[0]='X';
    assert(!Mdl44IK::ParseRules(mdl.data(),mdl.size(),ani.data(),ani.size(),external,bad,rules));
    std::puts("MDL 44 IK rules: retail and external block validation passed");
}
