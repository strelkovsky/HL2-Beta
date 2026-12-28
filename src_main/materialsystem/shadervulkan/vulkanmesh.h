#pragma once

#include "vulkanrenderer.h"
#include "materialsystem/imesh.h"
#include "shaderapi.h"

class VulkanMesh final : public IMesh, public std::enable_shared_from_this<VulkanMesh>
{
public:
    VulkanMesh(VulkanFrame &frame, IShaderAPI &api, bool dynamic, VertexFormat_t format = 0);
    void Configure(IMaterial *material, VulkanMesh *vertices, VulkanMesh *indices);
    void Detach(VulkanMesh *mesh);

    void LockMesh(int nv, int ni, MeshDesc_t &desc) override;
    void UnlockMesh(int nv, int ni, MeshDesc_t &desc) override;
    void ModifyBegin(int firstVertex, int nv, int firstIndex, int ni, MeshDesc_t &desc) override;
    void ModifyEnd() override;
    int NumVertices() const override;
    void GenerateSequentialIndexBuffer(unsigned short *dst, int n, int base) override;
    void GenerateQuadIndexBuffer(unsigned short *dst, int n, int base) override;
    void GeneratePolygonIndexBuffer(unsigned short *dst, int n, int base) override;
    void GenerateLineStripIndexBuffer(unsigned short *dst, int n, int base) override;
    void GenerateLineLoopIndexBuffer(unsigned short *dst, int n, int base) override;
    void SetPrimitiveType(MaterialPrimitiveType_t type) override { primitive = type; }
    void SetColorMesh(IMesh *mesh) override;
    void Draw(int first, int count) override;
    void Draw(CPrimList *lists, int count) override;
    void CopyToMeshBuilder(int v, int nv, int i, int ni, int offset, CMeshBuilder &builder) override;
    void CallSoftwareVertexShader(CMeshBuilder *builder) override;
    void Spew(int nv, int ni, const MeshDesc_t &desc) override;
    void ValidateData(int nv, int ni, const MeshDesc_t &desc) override;

private:
    // CPU-only attributes are accessible to software shaders and mesh edits.
    // Snapshot packs the texture coordinates and tangent basis used by the GPU.
    struct Attributes
    {
        float normal[3], uv[VERTEX_MAX_TEXTURE_COORDINATES][4];
        float tangentS[3], tangentT[3], tangentST[3], user[4], weights[4];
        unsigned char bones[4], specular[4];
    };

    void Describe(MeshDesc_t &desc, int firstVertex, int nv, int firstIndex, int ni);
    void Discard(MeshDesc_t &desc, int ni);
    void Queue(int first, int count);
    int Snapshot(VulkanMesh *colors);

    VulkanFrame &frame;
    IShaderAPI &api;
    bool dynamic, specularOnly;
    int boneWeights;
    IMaterial *material = nullptr;
    VulkanMesh *vertexOverride = nullptr, *indexOverride = nullptr;
    std::weak_ptr<VulkanMesh> colorMesh;
    MaterialPrimitiveType_t primitive = MATERIAL_TRIANGLES;
    std::vector<VulkanVertex> vertices;
    std::vector<Attributes> attributes;
    std::vector<unsigned short> indices;
    std::vector<unsigned short> discardIndices;
    VulkanVertex dummyVertex{};
    Attributes dummyAttributes{};
    enum class Lock { None, Write, Modify };
    Lock lock = Lock::None;
    int firstV = 0, firstI = 0;
    bool keepIndices = false, drawn = false;
    uint64_t snapshotSerial = 0;
    int snapshotBase = 0;
};
