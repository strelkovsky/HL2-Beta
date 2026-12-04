// Standalone: mdl44_ik_rules_test <retail humans/male_shared.mdl>
#include "../mdl44_ik_rules.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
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
