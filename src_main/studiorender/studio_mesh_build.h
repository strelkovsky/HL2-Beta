// Common GPU mesh construction; readers adapt each studio/VTX format.
#ifndef STUDIO_MESH_BUILD_H
#define STUDIO_MESH_BUILD_H

namespace StudioMeshBuild
{
    template<typename Builder, typename Mesh, typename Primitive, typename VertexWriter, typename IndexReader>
    bool Build(Builder &builder, Mesh *mesh, Primitive primitive, int vertexCount, int indexCount,
               const VertexWriter &writeVertex, const IndexReader &readIndex)
    {
        if (!mesh || vertexCount<0 || indexCount<0) return false;
        builder.Begin(mesh,primitive,vertexCount,indexCount);
        bool ok=true;
        for (int i=0;i<vertexCount;++i)
            if (!writeVertex(builder,i)) ok=false;
        for (int i=0;i<indexCount;++i)
        {
            builder.Index(readIndex(i));
            builder.AdvanceIndex();
        }
        builder.End();
        return ok;
    }
}
#endif
