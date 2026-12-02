#include "../../public/studio_mesh_selection.h"
#include <cassert>

int main()
{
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
