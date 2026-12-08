#include "../studio_decal_clip.h"
#include <cassert>

int main()
{
    using namespace StudioDecalClip;
    assert(Flags(0,0)==0 && Flags(1,1)==0);
    assert(Flags(-0.1f,1.1f)==(MinusU|PlusV));
    assert(Flags(1.1f,-0.1f)==(PlusU|MinusV));
    assert(Classify(0,0,0,true)==Accept);
    assert(Classify(MinusU,MinusU|PlusV,MinusU|MinusV,true)==Reject);
    assert(Classify(0,MinusU,PlusU,true)==Clip);
    assert(Classify(0,MinusU,PlusU,false)==Accept);
    assert(Classify(MinusU,PlusU,PlusV,false)==Clip);

    // Check equivalence with the SE2007 early-out rules for all UV regions.
    const int regions[]={0,MinusU,PlusU,MinusV,PlusV,
                         MinusU|MinusV,MinusU|PlusV,PlusU|MinusV,PlusU|PlusV};
    for (unsigned int i=0;i<9;++i) for (unsigned int j=0;j<9;++j)
        for (unsigned int k=0;k<9;++k) for (int clipped=0;clipped<2;++clipped)
        {
            const int a=regions[i],b=regions[j],c=regions[k];
            const Decision expected=(a & b & c) ? Reject :
                (!(a | b | c) || (!clipped && (!a || !b || !c))) ? Accept : Clip;
            assert(Classify(a,b,c,clipped!=0)==expected);
        }
}
