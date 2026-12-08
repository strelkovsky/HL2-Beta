// Decal-space projection of a studio vertex, following SE2007.
// Matrices transform each bind-pose bone into the decal coordinate system.
#ifndef STUDIO_DECAL_PROJECTION_H
#define STUDIO_DECAL_PROJECTION_H
#include "studio_vertex_view.h"
#include <cmath>
#include <cstddef>

namespace StudioDecalProjection
{
    struct Result { float uv[2], depth; bool frontFacing, insideDepth; };
    inline bool Project(const StudioVertexView::Vertex &vertex,const float *poseToDecal,
                        size_t boneCount,float radius,bool noPokeThru,Result &out)
    {
        if (!poseToDecal || !vertex.boneCount || vertex.boneCount>3 ||
            !std::isfinite(radius) || radius<0) return false;
        for (int j=0;j<3;++j)
            if (!std::isfinite(vertex.position[j]) || !std::isfinite(vertex.normal[j])) return false;
        float point[3]={}, facing=0;
        for (unsigned int i=0;i<vertex.boneCount;++i)
        {
            const int bone=vertex.bones[i];
            if (bone<0 || static_cast<size_t>(bone)>=boneCount) return false;
            const float weight=vertex.boneCount==1 ? 1.0f : vertex.weights[i];
            if (!std::isfinite(weight) || weight<0) return false;
            const float *matrix=poseToDecal+static_cast<size_t>(bone)*12;
            for (int row=0;row<3;++row)
            {
                float value=matrix[row*4+3];
                if (!std::isfinite(value)) return false;
                for (int col=0;col<3;++col)
                {
                    const float component=matrix[row*4+col];
                    if (!std::isfinite(component)) return false;
                    value+=component*vertex.position[col];
                    if (row==2) facing+=weight*component*vertex.normal[col];
                }
                point[row]+=weight*value;
            }
        }
        if (!std::isfinite(point[0]) || !std::isfinite(point[1]) || !std::isfinite(point[2]) || !std::isfinite(facing)) return false;
        const float scale=radius!=0 ? 0.5f/radius : 0.5f;
        Result result={{point[0]*scale+0.5f,point[1]*scale+0.5f},point[2],facing>=0.1f,
                       !noPokeThru || std::fabs(point[2])<radius};
        if (!std::isfinite(result.uv[0]) || !std::isfinite(result.uv[1])) return false;
        out=result; return true;
    }
}
#endif
