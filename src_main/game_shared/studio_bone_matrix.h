// Affine rigid-transform operations shared by studio pose and IK code.
#ifndef GAME_SHARED_STUDIO_BONE_MATRIX_H
#define GAME_SHARED_STUDIO_BONE_MATRIX_H
#include <cstring>

namespace StudioBoneMatrix
{
    // Both operations permit output to alias either input.
    inline void Concat(const float a[3][4],const float b[3][4],float out[3][4])
    {
        float result[3][4]={};
        for (int i=0;i<3;++i)
        {
            for (int j=0;j<3;++j) for (int k=0;k<3;++k) result[i][j]+=a[i][k]*b[k][j];
            result[i][3]=a[i][3];
            for (int k=0;k<3;++k) result[i][3]+=a[i][k]*b[k][3];
        }
        std::memcpy(out,result,sizeof(result));
    }
    // Matches MatrixInvert for rigid transforms, not arbitrary scaled matrices.
    inline void InverseRigid(const float in[3][4],float out[3][4])
    {
        float result[3][4]={};
        for (int i=0;i<3;++i)
        {
            for (int j=0;j<3;++j) result[i][j]=in[j][i];
            result[i][3]=-(result[i][0]*in[0][3]+result[i][1]*in[1][3]+result[i][2]*in[2][3]);
        }
        std::memcpy(out,result,sizeof(result));
    }
}
#endif
