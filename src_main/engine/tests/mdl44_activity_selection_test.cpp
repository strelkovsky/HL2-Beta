// mdl44_activity_selection_test <retail male_shared.mdl>
#include "../../game_shared/studio44_activity.h"
#include "../mdl44_sequence.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
struct First { int operator()(int max) const { assert(max>=0); return 0; } };
struct Last { int operator()(int max) const { assert(max>=0); return max; } };
int main(int argc,char **argv)
{
    if(argc!=2) return 2;
    struct Entry { int sequence,weight; } entries[]={{3,2},{5,-6},{8,1}};
    assert(Studio44Activity::FindSticky(entries,3,5)==5);
    assert(Studio44Activity::FindSticky(entries,3,3)==-1);
    assert(Studio44Activity::FindSticky(entries,3,-1)==-1);
    Studio44Activity::WeightedSelection first;
    assert(!first.Add(3,2,-1,First())); assert(!first.Add(5,6,-1,First())); assert(first.Result()==5);
    Studio44Activity::WeightedSelection last;
    assert(!last.Add(3,2,-1,Last())); assert(!last.Add(5,6,-1,Last())); assert(last.Result()==3);
    Studio44Activity::WeightedSelection sticky;
    assert(!sticky.Add(3,2,5,First())); assert(sticky.Add(5,-6,5,First())); assert(sticky.Result()==5);
    Studio44Activity::WeightedSelection zero;
    assert(!zero.Add(7,0,-1,First())); assert(!zero.Add(8,0,-1,First())); assert(zero.Result()==8);
    Studio44Activity::WeightedSelection extreme;
    assert(!extreme.Add(1,INT_MIN,-1,Last())); assert(!extreme.Add(2,INT_MAX,-1,Last())); assert(extreme.Result()==1);
    Studio44Activity::HeaviestSelection heaviest;
    heaviest.Add(1,0); assert(heaviest.Result()==-1); heaviest.Add(2,-4); heaviest.Add(3,3); assert(heaviest.Result()==2);
    heaviest.Add(4,INT_MIN); assert(heaviest.Result()==4);
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    Mdl44Sequence::Data sequences; assert(Mdl44Sequence::Parse(data.data(),data.size(),sequences));
    StudioFormat::Header header={}; assert(StudioFormat::ReadHeader(data.data(),data.size(),sizeof(header),header));
    Studio44Activity::WeightedSelection retail; Studio44Activity::HeaviestSelection retailHeavy; int matches=0;
    for(size_t i=0;i<sequences.sequences.size();++i)
    {
        const char *activity=NULL; int weight=0;
        assert(StudioFormat::LocalSequenceString(data.data(),data.size(),header,static_cast<int>(i),true,activity));
        assert(StudioFormat::LocalSequenceActivityWeight(data.data(),data.size(),header,static_cast<int>(i),weight));
        if(!activity || !Mdl44Sequence::EqualName(activity,"ACT_BUSY_QUEUE")) continue;
        ++matches; retail.Add(static_cast<int>(i),weight,-1,First()); retailHeavy.Add(static_cast<int>(i),weight);
    }
    assert(matches==4 && retail.Result()>=0 && retailHeavy.Result()>=0);
    std::printf("%d retail queue activities: weighted %d, heaviest %d\n",matches,retail.Result(),retailHeavy.Result());
}
