// Shared vertex writing for legacy and VVD-backed studio meshes.
#ifndef STUDIO_MESH_UPLOAD_H
#define STUDIO_MESH_UPLOAD_H
#include "studio_mesh_weights.h"
#include "materialsystem/imesh.h"

namespace StudioMeshUpload
{
    template<typename BoneIndex>
    bool Write(CMeshBuilder &builder, const StudioVertexView::Vertex &vertex, const float *tangent,
               const unsigned char *weightIndex, const BoneIndex *boneIndex, unsigned int count,
               bool hardware, bool strict)
    {
        StudioMeshWeights::Result weights;
        if (!tangent || !StudioMeshWeights::Prepare(vertex,weightIndex,boneIndex,count,hardware,strict,weights)) return false;
        builder.Position3fv(vertex.position);
        builder.Normal3fv(vertex.normal);
        builder.TexCoord2fv(0,vertex.texcoord);
        builder.UserData(tangent);
        builder.Color4ub(255,255,255,255);
        for (int i=0;i<4;++i)
        {
            builder.BoneWeight(i,weights.weights[i]);
            builder.BoneMatrix(i,weights.bones[i] == -1 ? BONE_MATRIX_INDEX_INVALID : weights.bones[i]);
        }
        builder.AdvanceVertex();
        return weights.valid;
    }
}
#endif
