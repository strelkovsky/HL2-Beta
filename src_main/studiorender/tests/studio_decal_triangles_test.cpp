#include "../../public/studio_decal_triangles.h"
#include <cassert>
#include <limits>
int main()
{
    size_t count=99, p[3]={99,99,99};
    assert(StudioDecalTriangles::Count(6,false,count) && count==2);
    assert(StudioDecalTriangles::Positions(10,6,false,1,p) && p[0]==13 && p[1]==14 && p[2]==15);
    assert(!StudioDecalTriangles::Count(5,false,count) && count==2);
    assert(!StudioDecalTriangles::Positions(0,5,false,0,p) && p[0]==13);
    assert(StudioDecalTriangles::Count(5,true,count) && count==3);
    assert(StudioDecalTriangles::Positions(10,5,true,0,p) && p[0]==10 && p[1]==12 && p[2]==11);
    assert(StudioDecalTriangles::Positions(10,5,true,1,p) && p[0]==11 && p[1]==12 && p[2]==13);
    assert(StudioDecalTriangles::Positions(10,5,true,2,p) && p[0]==12 && p[1]==14 && p[2]==13);
    assert(!StudioDecalTriangles::Positions(10,5,true,3,p) && p[0]==12);
    assert(StudioDecalTriangles::Count(2,true,count) && count==0);
    assert(!StudioDecalTriangles::Positions(std::numeric_limits<size_t>::max()-1,3,true,0,p) && p[0]==12);
}
