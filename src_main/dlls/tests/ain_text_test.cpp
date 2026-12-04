#include "../ain_text.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int argc,char **argv)
{
    assert(argc>1); unsigned int total=0;
    const std::string node="0,0,0 0 0 0 0 0 0 0 0 0 0 2 0 4 1 ";
    const std::string tail="TotalNumLinks 1 0 1 1 1 1 1 1 1 1 1 1 0 1 ";
    const std::string sample="Version 27 NumNodes: 2 "+node+node+tail;
    AINText::Graph synthetic={}; assert(AINText::Parse(sample.data(),sample.size(),synthetic));
    assert(synthetic.version==27 && synthetic.nodes.size()==2 && synthetic.links.size()==1);
    std::string bad=sample; size_t at=bad.find("TotalNumLinks 1 0 1 "); assert(at!=std::string::npos);
    bad.replace(at,20,"TotalNumLinks 1 0 9 ");
    assert(!AINText::Parse(bad.data(),bad.size(),synthetic) && synthetic.links.size()==1);
    bad=sample+"junk"; assert(!AINText::Parse(bad.data(),bad.size(),synthetic));
    bad=sample; bad.replace(bad.find("Version 27"),10,"Version 37");
    assert(!AINText::Parse(bad.data(),bad.size(),synthetic));
    for(int i=1;i<argc;++i)
    {
        std::ifstream file(argv[i],std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        AINText::Graph graph={};
        if(!AINText::Parse(bytes.data(),bytes.size(),graph)) { std::fprintf(stderr,"Failed to parse %s\n",argv[i]); return 1; }
        AINText::Graph saved=graph;
        assert(!AINText::Parse(bytes.data(),bytes.size()/2,graph));
        assert(graph.nodes.size()==saved.nodes.size());
        std::string corrupted=bytes; corrupted[0]='X';
        assert(!AINText::Parse(corrupted.data(),corrupted.size(),graph));
        ++total;
    }
    std::printf("AIN text: %u retail and legacy graphs parsed; malformed input rejected\n",total);
}
