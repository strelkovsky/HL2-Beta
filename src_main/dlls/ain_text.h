// Bounded parser for the textual AI node graphs used by the beta and 2004 release.
#ifndef AIN_TEXT_H
#define AIN_TEXT_H
#include <vector>
#include <string>
#include <cstdlib>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cctype>
#include <cstring>

namespace AINText
{
    enum { HullCount=9, MaxNodes=1500, MaxLinks=100000 };
    struct Node { float origin[3],yaw,offset[HullCount]; int type,info,zone,linkCount; };
    struct Link { int source,destination,move[HullCount]; };
    struct Graph { int version; std::vector<Node> nodes; std::vector<Link> links; std::vector<int> editorIds; };
    class Reader
    {
    public:
        Reader(const char *data,size_t size) : text(data,size),p(text.c_str()),end(p+text.size()) {}
        void Skip() { while(p<end && std::isspace(static_cast<unsigned char>(*p))) ++p; }
        bool Label(const char *label) {
            Skip(); size_t n=std::strlen(label); if(size_t(end-p)<n || std::memcmp(p,label,n)) return false;
            p+=n; return p==end || std::isspace(static_cast<unsigned char>(*p));
        }
        bool Integer(int &out) {
            Skip(); if(p==end) return false; errno=0; char *next=NULL; long value=std::strtol(p,&next,10);
            if(next==p || errno==ERANGE || value<INT_MIN || value>INT_MAX || next>end) return false;
            p=next; out=static_cast<int>(value); return true;
        }
        bool Float(float &out) {
            Skip(); if(p==end) return false; errno=0; char *next=NULL; double value=std::strtod(p,&next);
            if(next==p || errno==ERANGE || !std::isfinite(value) || next>end) return false;
            float result=static_cast<float>(value); if(!std::isfinite(result)) return false;
            p=next; out=result; return true;
        }
        bool Comma() { if(p==end || *p!=',') return false; ++p; return true; }
        bool Finished() { Skip(); return p==end; }
    private:
        std::string text; const char *p,*end;
    };
    inline bool Parse(const char *data,size_t size,Graph &out)
    {
        if(!data || !size || size>32u*1024u*1024u || std::memchr(data,0,size)) return false;
        Reader r(data,size); Graph graph={}; int nodeCount=0,linkCount=0;
        if(!r.Label("Version") || !r.Integer(graph.version) || (graph.version!=25 && graph.version!=27) ||
           !r.Label("NumNodes:") || !r.Integer(nodeCount) || nodeCount<0 || nodeCount>MaxNodes) return false;
        graph.nodes.resize(nodeCount);
        for(int i=0;i<nodeCount;++i)
        {
            Node &n=graph.nodes[i];
            if(!r.Float(n.origin[0]) || !r.Comma() || !r.Float(n.origin[1]) || !r.Comma() || !r.Float(n.origin[2]) || !r.Float(n.yaw)) return false;
            for(int j=0;j<HullCount;++j) if(!r.Float(n.offset[j])) return false;
            if(!r.Integer(n.type) || !r.Integer(n.info) || !r.Integer(n.zone) || !r.Integer(n.linkCount) ||
               n.type<1 || n.type>5 || n.zone<=0 || n.linkCount<0 || n.linkCount>MaxLinks) return false;
        }
        if(!r.Label("TotalNumLinks") || !r.Integer(linkCount) || linkCount<0 || linkCount>MaxLinks) return false;
        graph.links.resize(linkCount); std::vector<int> degrees(nodeCount,0);
        for(int i=0;i<linkCount;++i)
        {
            Link &l=graph.links[i];
            if(!r.Integer(l.source) || !r.Integer(l.destination) || l.source<0 || l.destination<0 ||
               l.source>=nodeCount || l.destination>=nodeCount || l.source==l.destination) return false;
            ++degrees[l.source]; ++degrees[l.destination];
            for(int j=0;j<HullCount;++j) if(!r.Integer(l.move[j]) || l.move[j]<0) return false;
        }
        graph.editorIds.resize(nodeCount);
        for(int i=0;i<nodeCount;++i) if(!r.Integer(graph.editorIds[i]) || degrees[i]!=graph.nodes[i].linkCount) return false;
        if(!r.Finished()) return false;
        out=graph; return true;
    }
}
#endif
