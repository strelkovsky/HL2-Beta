#include "../../game_shared/studio_bone_matrix.h"
#include "../../game_shared/studio_bone_contact.h"
#include <cassert>
#include <cmath>
#include <cstring>

int main()
{
    float transform[3][4]={{0,-1,0,2},{1,0,0,3},{0,0,1,4}};
    float inverse[3][4],result[3][4];
    StudioBoneMatrix::InverseRigid(transform,inverse);
    StudioBoneMatrix::Concat(transform,inverse,result);
    for (int i=0;i<3;++i) for (int j=0;j<4;++j)
        assert(std::fabs(result[i][j]-(i==j ? 1.0f : 0.0f))<1e-6f);
    float alias[3][4]; std::memcpy(alias,transform,sizeof(alias));
    StudioBoneMatrix::Concat(alias,inverse,alias);
    assert(!std::memcmp(alias,result,sizeof(alias)));
    std::memcpy(alias,transform,sizeof(alias));
    StudioBoneMatrix::InverseRigid(alias,alias);
    assert(!std::memcmp(alias,inverse,sizeof(alias)));
    assert(StudioBoneContact::ReuseTimed(true,2.0f,2.0f,2.05f,.1));
    assert(!StudioBoneContact::ReuseTimed(false,2.0f,2.0f,2.05f,.1));
    assert(!StudioBoneContact::ReuseTimed(true,1.9f,2.0f,2.05f,.1));
    assert(!StudioBoneContact::ReuseTimed(true,2.0f,2.0f,2.2f,.1));
}
