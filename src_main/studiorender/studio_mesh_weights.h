// Common hardware-skinning weights for studio mesh upload.
#ifndef STUDIO_MESH_WEIGHTS_H
#define STUDIO_MESH_WEIGHTS_H
#include "studio_vertex_view.h"
#include <cmath>

namespace StudioMeshWeights
{
    struct Result { float weights[4]; int bones[4]; bool valid; };

    template<typename BoneIndex>
    bool Prepare(const StudioVertexView::Vertex &vertex, const unsigned char *weightIndex,
                 const BoneIndex *boneIndex, unsigned int count, bool hardware, bool strict, Result &out)
    {
        Result result = {{0,0,0,0},{-1,-1,-1,-1},true};
        if (!hardware) { result.weights[0]=1.0f; out=result; return true; }
        if (count>4 || vertex.boneCount>4 || (count && (!weightIndex || !boneIndex))) return false;
        float total=0;
        for (unsigned int i=0;i<count;++i)
        {
            if (weightIndex[i]>=vertex.boneCount || !std::isfinite(vertex.weights[weightIndex[i]]) || vertex.weights[weightIndex[i]]<0) return false;
            total+=vertex.weights[weightIndex[i]];
        }
        if (!std::isfinite(total)) return false;
        if (strict && count && vertex.boneCount<=3 && std::fabs(total-1.0f)>1e-5f) { result.valid=false; total=1.0f; }
        if (total==0.0f) total=1.0f;
        for (unsigned int i=0;i<count;++i)
        {
            result.bones[i]=boneIndex[i];
            if (result.bones[i]!=-1) result.weights[i]=vertex.weights[weightIndex[i]]/total;
        }
        out=result;
        return true;
    }
}
#endif
