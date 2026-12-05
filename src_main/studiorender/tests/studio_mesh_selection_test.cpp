#include "../../public/studio_mesh_selection.h"
#include <cassert>

int main()
{
    using namespace StudioMeshSelection;
    assert(Skinning(true,false,false)==HARDWARE);
    assert(Skinning(true,false,true)==HARDWARE);
    assert(Skinning(true,true,false)==SKIP_SOFTWARE);
    assert(Skinning(true,true,true)==SOFTWARE);
    assert(Skinning(false,false,false)==SKIP_SOFTWARE);
    assert(Skinning(false,false,true)==SOFTWARE);
    assert(Skinning(false,true,false)==SKIP_SOFTWARE);
    assert(Skinning(false,true,true)==SOFTWARE);
    assert(!RequiresSoftware(false,false,false));
    assert(!RequiresSoftware(false,true,true));
    assert(RequiresSoftware(false,true,false));
    assert(RequiresSoftware(true,false,true));
    // Two body groups: body = group0 + 2 * group1.
    assert( StudioMeshSelection::Selected(0,1,2,0) );
    assert( StudioMeshSelection::Selected(1,1,2,1) );
    assert( StudioMeshSelection::Selected(2,2,3,1) );
    assert( StudioMeshSelection::Selected(4,2,3,2) );
    assert( !StudioMeshSelection::Selected(4,2,3,1) );
    assert( !StudioMeshSelection::Selected(-1,1,2,0) );
    assert( !StudioMeshSelection::Selected(0,0,2,0) );
    assert( !StudioMeshSelection::Selected(0,1,0,0) );
    int a=1,b=2; int *variants[]={&a,&b,0};
    assert( StudioMeshSelection::Skin(variants,3,0)==&a );
    assert( StudioMeshSelection::Skin(variants,3,1)==&b );
    assert( StudioMeshSelection::Skin(variants,3,2)==0 );
    assert( StudioMeshSelection::Skin(variants,3,100)==&a );
    assert( StudioMeshSelection::Skin(static_cast<int **>(0),0,0)==0 );
}
