#include <algorithm>
#include <cstring>
#include "vulkanmesh.h"
#include "imaterialinternal.h"

namespace
{
bool Range(int first, int count, size_t size)
{
    return first >= 0 && count >= 0 && size_t(first) <= size && size_t(count) <= size - first;
}
}

VulkanMesh::VulkanMesh(VulkanFrame &frame, IShaderAPI &api, bool dynamic, VertexFormat_t format)
    : frame(frame), api(api), dynamic(dynamic), specularOnly(format == VERTEX_SPECULAR),
      boneWeights(format ? (std::min)(NumBoneWeights(format), 4) : 2)
{
}

void VulkanMesh::Configure(IMaterial *mat, VulkanMesh *vb, VulkanMesh *ib)
{
    material = mat;
    vertexOverride = vb;
    indexOverride = ib;
    colorMesh.reset();
    primitive = MATERIAL_TRIANGLES;
    vertices.clear();
    attributes.clear();
    indices.clear();
    snapshotSerial = 0;
    drawn = false;
    lock = Lock::None;
}

void VulkanMesh::Detach(VulkanMesh *mesh)
{
    if (vertexOverride == mesh) vertexOverride = nullptr;
    if (indexOverride == mesh) indexOverride = nullptr;
}

int VulkanMesh::NumVertices() const
{
    return int((vertexOverride ? vertexOverride : this)->vertices.size());
}

void VulkanMesh::Describe(MeshDesc_t &d, int v, int nv, int i, int ni)
{
    d = {};
    auto &vertex = nv ? vertices[v] : dummyVertex;
    auto &a = nv && !specularOnly ? attributes[v] : dummyAttributes;
    const int stride = nv && !specularOnly ? sizeof(Attributes) : 0;
    d.m_FirstVertex = v;
    d.m_ActualVertexSize = sizeof(VulkanVertex);
    d.m_pPosition = vertex.position;
    d.m_pColor = vertex.bgra;
    d.m_VertexSize_Position = d.m_VertexSize_Color = nv ? sizeof(VulkanVertex) : 0;
    d.m_pNormal = a.normal;
    d.m_pSpecular = a.specular;
    d.m_pBoneMatrixIndex = a.bones;
    d.m_pBoneWeight = a.weights;
    d.m_NumBoneWeights = boneWeights;
    d.m_pTangentS = a.tangentS;
    d.m_pTangentT = a.tangentT;
    d.m_pTangentSxT = a.tangentST;
    d.m_pUserData = a.user;
    d.m_VertexSize_Normal = d.m_VertexSize_Specular = stride;
    d.m_VertexSize_BoneMatrixIndex = d.m_VertexSize_BoneWeight = stride;
    d.m_VertexSize_TangentS = d.m_VertexSize_TangentT = stride;
    d.m_VertexSize_TangentSxT = d.m_VertexSize_UserData = stride;
    for (int stage = 0; stage < VERTEX_MAX_TEXTURE_COORDINATES; ++stage)
    {
        d.m_pTexCoord[stage] = a.uv[stage];
        d.m_VertexSize_TexCoord[stage] = stride;
    }
    // MATERIAL_VERTEX_FORMAT_COLOR stores baked studio lighting in SPECULAR.
    if (specularOnly)
    {
        d.m_pSpecular = d.m_pColor;
        d.m_VertexSize_Specular = d.m_VertexSize_Color;
    }
    d.m_pIndices = ni ? indices.data() + i : nullptr;
}

void VulkanMesh::Discard(MeshDesc_t &d, int ni)
{
    // CMeshBuilder::FastIndex writes even when a lock failed. Give it scratch
    // storage while all vertex fields point to zero-stride dummy attributes.
    Describe(d, 0, 0, 0, 0);
    if (ni > 0)
    {
        discardIndices.resize(ni);
        d.m_pIndices = discardIndices.data();
    }
}

void VulkanMesh::LockMesh(int nv, int ni, MeshDesc_t &d)
{
    const bool append = dynamic && !drawn;
    const int v = append ? int(vertices.size()) : 0;
    const int i = append ? int(indices.size()) : 0;
    if (lock != Lock::None || !Range(v, nv, 65536) || ni < -1 || ni > INT_MAX - i)
    {
        Warning(FRAME_API_NAME ": invalid mesh lock (%d vertices, %d indices)\n", nv, ni);
        Discard(d, ni);
        return;
    }
    firstV = v;
    firstI = i;
    keepIndices = ni == -1;
    if (!append)
    {
        vertices.clear();
        attributes.clear();
        if (!keepIndices) indices.clear();
    }
    vertices.resize(v + nv);
    if (!specularOnly) attributes.resize(v + nv);
    if (!keepIndices) indices.resize(i + ni);
    snapshotSerial = 0;
    lock = Lock::Write;
    drawn = false;
    Describe(d, v, nv, i, keepIndices ? 0 : ni);
}

void VulkanMesh::UnlockMesh(int nv, int ni, MeshDesc_t &)
{
    if (lock != Lock::Write)
        return;
    if (!Range(firstV, nv, vertices.size()) || (!keepIndices && !Range(firstI, ni, indices.size())))
    {
        Warning(FRAME_API_NAME ": mesh unlock exceeds reservation\n");
        nv = ni = 0;
    }
    vertices.resize(firstV + nv);
    if (!specularOnly) attributes.resize(firstV + nv);
    if (!keepIndices) indices.resize(firstI + ni);
    lock = Lock::None;
}

void VulkanMesh::ModifyBegin(int v, int nv, int i, int ni, MeshDesc_t &d)
{
    if (nv == -1 && Range(v, 0, vertices.size())) nv = int(vertices.size()) - v;
    if (lock != Lock::None || !Range(v, nv, vertices.size()) || !Range(i, ni, indices.size()))
    {
        Warning(FRAME_API_NAME ": mesh modification out of range\n");
        Discard(d, ni);
        return;
    }
    lock = Lock::Modify;
    if (nv) snapshotSerial = 0;
    Describe(d, v, nv, i, ni);
}

void VulkanMesh::ModifyEnd()
{
    if (lock == Lock::Modify) lock = Lock::None;
}

void VulkanMesh::GenerateSequentialIndexBuffer(unsigned short *dst, int n, int base)
{
    if (!dst || !Range(base, n, 65536)) return;
    for (int i = 0; i < n; ++i) dst[i] = static_cast<unsigned short>(base + i);
}

void VulkanMesh::GenerateQuadIndexBuffer(unsigned short *dst, int n, int base)
{
    if (!dst || n % 6 || !Range(base, n / 6 * 4, 65536)) return;
    constexpr int quad[] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < n; ++i)
        dst[i] = static_cast<unsigned short>(base + i / 6 * 4 + quad[i % 6]);
}

void VulkanMesh::GeneratePolygonIndexBuffer(unsigned short *dst, int n, int base)
{
    if (!dst || n % 3 || !Range(base, n / 3 + 2, 65536)) return;
    for (int i = 0; i < n; i += 3)
    {
        dst[i] = static_cast<unsigned short>(base);
        dst[i + 1] = static_cast<unsigned short>(base + i / 3 + 1);
        dst[i + 2] = static_cast<unsigned short>(base + i / 3 + 2);
    }
}

void VulkanMesh::GenerateLineStripIndexBuffer(unsigned short *dst, int n, int base)
{
    if (!dst || n % 2 || !Range(base, n / 2 + 1, 65536)) return;
    for (int i = 0; i < n; ++i)
        dst[i] = static_cast<unsigned short>(base + (i + 1) / 2);
}

void VulkanMesh::GenerateLineLoopIndexBuffer(unsigned short *dst, int n, int base)
{
    if (!dst || n < 2 || n % 2 || !Range(base, n / 2, 65536)) return;
    dst[0] = static_cast<unsigned short>(base + n / 2 - 1);
    dst[1] = static_cast<unsigned short>(base);
    GenerateLineStripIndexBuffer(dst + 2, n - 2, base);
}

void VulkanMesh::SetColorMesh(IMesh *mesh)
{
    auto source = dynamic_cast<VulkanMesh *>(mesh);
    colorMesh = source ? source->weak_from_this() : std::weak_ptr<VulkanMesh>{};
}

// Draw captures the current data. Subsequent edits, destruction or reuse of the
// dynamic mesh cannot change a previously queued draw. Reuse shared world vertices.
int VulkanMesh::Snapshot(VulkanMesh *colors)
{
    if (!colors && snapshotSerial == frame.serial)
        return snapshotBase;
    const int base = int(frame.vertices.size());
    frame.vertices.insert(frame.vertices.end(), vertices.begin(), vertices.end());
    for (size_t i = 0; i < attributes.size(); ++i)
    {
        auto &out = frame.vertices[base + i];
        memcpy(out.uv, attributes[i].uv[0], sizeof(out.uv));
        memcpy(out.lightUV, attributes[i].uv[1], sizeof(out.lightUV));
        out.lightStep = attributes[i].uv[2][0];
        memcpy(out.weights, attributes[i].weights, sizeof(out.weights));
        memcpy(out.bones, attributes[i].bones, sizeof(out.bones));
        memcpy(out.normal, attributes[i].normal, sizeof(out.normal));
        // Studio supplies tangent.xyz and the sign for the *deformed*
        // bitangent. BSP geometry supplies an independent S/T pair.
        const auto &t = attributes[i].user;
        if (t[3] == 1.f || t[3] == -1.f)
            memcpy(out.tangent, t, sizeof(out.tangent));
        else
        {
            memcpy(out.tangent, attributes[i].tangentS, sizeof(attributes[i].tangentS));
            out.tangent[3] = 0;
            memcpy(out.bitangent, attributes[i].tangentT, sizeof(out.bitangent));
        }
    }
    if (colors)
    {
        for (size_t i = 0; i < vertices.size(); ++i)
            memcpy(frame.vertices[base + i].bgra, colors->vertices[i].bgra, 4);
    }
    else
    {
        snapshotSerial = frame.serial;
        snapshotBase = base;
    }
    return base;
}

void VulkanMesh::Queue(int first, int count)
{
    if (!frame.validTarget || frame.skipMaterial || (frame.state.target && frame.state.water)) return;
    VulkanMesh &vb = vertexOverride ? *vertexOverride : *this;
    VulkanMesh &ib = indexOverride ? *indexOverride : *this;
    const auto colors = colorMesh.lock();
    if (lock != Lock::None || vb.lock != Lock::None || ib.lock != Lock::None ||
        (colors && (colors->lock != Lock::None || colors->vertices.size() < vb.vertices.size())))
    {
        Warning(FRAME_API_NAME ": incompatible or locked mesh streams\n");
        return;
    }
    VulkanPrimitive topology;
    switch (primitive)
    {
    case MATERIAL_POINTS: topology = VulkanPrimitive::Points; break;
    case MATERIAL_LINES: topology = VulkanPrimitive::Lines; break;
    case MATERIAL_TRIANGLES: topology = VulkanPrimitive::Triangles; break;
    case MATERIAL_TRIANGLE_STRIP: topology = VulkanPrimitive::TriangleStrip; break;
    default: Warning(FRAME_API_NAME ": select a concrete primitive type before Draw\n"); return;
    }

    // CMeshBuilder leaves the index array unwritten for points.
    const bool sequential = primitive == MATERIAL_POINTS || ib.indices.empty();
    const size_t available = sequential ? vb.vertices.size() : ib.indices.size();
    if (first == -1) { first = 0; count = int(available); }
    if (!count) return;
    if (!Range(first, count, available) || (primitive == MATERIAL_TRIANGLES && count % 3) ||
        (primitive == MATERIAL_LINES && count % 2) || (primitive == MATERIAL_TRIANGLE_STRIP && count < 3))
    {
        Warning(FRAME_API_NAME ": invalid draw range %d + %d\n", first, count);
        return;
    }

    const uint32_t start = uint32_t(frame.indices.size());
    if (sequential)
    {
        frame.indices.resize(start + count);
        GenerateSequentialIndexBuffer(frame.indices.data() + start, count, first);
    }
    else
    {
        auto begin = ib.indices.begin() + first;
        if (*std::max_element(begin, begin + count) >= vb.vertices.size())
        {
            Warning(FRAME_API_NAME ": index outside vertex stream\n");
            return;
        }
        frame.indices.insert(frame.indices.end(), begin, begin + count);
    }
    // The engine can change the lightmap page without rebinding the material.
    if (frame.state.useLightmap) api.BindLightmap(SHADER_TEXTURE_STAGE1);
    auto state = frame.state;
    state.surface.clip = {frame.clipHeight, frame.clipDirection, frame.projectionZ, frame.projectionW};
    if (frame.influences && vb.boneWeights)
    {
        // StudioRender can reuse the same VB with different hardware slots per strip.
        state.surface.skin[0] = uint32_t(frame.palettes.size());
        state.surface.skin[1] = frame.influences;
        state.constants.mvp = frame.viewProjection;
        frame.palettes.insert(frame.palettes.end(), frame.bones.begin(), frame.bones.end());
    }
    const int base = vb.Snapshot(colors.get());
    auto emit = [&](VulkanPass pass, VulkanBlend blend) {
        state.surface.flags[3] = pass;
        state.blend = blend;
        // Fog belongs to this view and pass, not the last material bound.
        if (state.perspective && !state.noFog && !state.caster && !frame.underwater)
        {
            state.surface.fogParams = frame.fogParams;
            state.surface.fogColor = frame.fogColor;
            if (blend == VulkanBlend::Additive) state.surface.fogColor = {};
            if (blend == VulkanBlend::Modulate2x) state.surface.fogColor = {0.5f, 0.5f, 0.5f, 0};
        }
        frame.draws.push_back({topology, base, start, uint32_t(count), state});
        VulkanMeshSubmitted(topology, count);
    };

    if (state.caster)
    {
        if (!state.target) return;
        state.target->shadowAtlas = true;
        state.depth = VulkanDepth::Disabled;
        emit(ShadowBuildPass, VulkanBlend::Opaque);
        drawn = true;
        return;
    }
    if (state.shadow)
    {
        if (!state.textures[Base]) return;
        if (state.textures[Base]->renderTarget) state.textures[Base]->shadowAtlas = true;
        emit(state.modelShadow ? ModelShadowPass : ShadowPass, VulkanBlend::Modulate2x);
        drawn = true;
        return;
    }
    if (state.refract)
    {
        if (!state.textures[Base]) return;
        // Refract_vs20 projects the world-space normal for silhouette fading.
        state.constants.mvp = frame.viewProjection;
        emit(RefractPass, VulkanBlend::Opaque);
        drawn = true;
        return;
    }
    if (state.water)
    {
        if (frame.experimental) state.surface.skin[2] |= 8;
        if (frame.enhancedWater) state.surface.skin[2] |= 16;
        emit(WaterPass, VulkanBlend::Opaque);
        drawn = true;
        return;
    }
    if (state.lit)
    {
        // A separate color stream carries baked static prop illumination.
        if (colors)
        {
            state.surface.flags[1] |= 8;
            state.constants.params[2] = 0;
        }
        // Both variants of VertexLitGeneric interpolate lighting. Bumped
        // models carry three directional colors instead of one flat color.
        if (!frame.experimental) state.surface.flags[1] |= 64;
        state.surface.skin[3] = uint32_t(frame.lights.size() + 1);
        frame.lights.push_back(frame.lighting);
    }
    if (state.spriteBlend > 0)
    {
        const float fade = state.constants.tint[0];
        auto layer = [&](float weight) {
            const float value = fade * weight;
            state.constants.tint = {value, value, value, 1};
            emit(DiffusePass, VulkanBlend::Additive);
        };
        layer(1.f - state.spriteBlend);
        state.textures[Base] = state.textures[SecondBase];
        layer(state.spriteBlend);
        drawn = true;
        return;
    }
    // Transparent detail has to modulate the source, not the background.
    const bool opaque = state.blend == VulkanBlend::Opaque;
    if (!state.textures[Detail]) state.surface.detail[3] = 0;
    else if (!opaque && state.surface.detail[3] == 0) state.surface.detail[3] = 1;
    if (!state.textures[SecondBase]) state.surface.flags[2] = 0;
    if (!state.textures[Bump]) state.surface.flags[0] = 0;
    if (!opaque) state.surface.flags[1] |= 4; // scale reflections by source opacity
    emit(DiffusePass, state.blend);
    // Reuse the same vertex/index ranges. Only the base pass writes depth.
    if (opaque && state.depth == VulkanDepth::LessEqual) state.depth = VulkanDepth::Equal;
    const bool showNormals = state.surface.envControl[3] != 0;
    if (!showNormals && opaque && state.textures[Detail] && state.surface.detail[3] == 0)
        emit(DetailPass, VulkanBlend::Modulate2x);
    if (!showNormals && state.textures[Environment]) emit(ReflectionPass, VulkanBlend::Additive);
    drawn = true;
}

void VulkanMesh::Draw(int first, int count)
{
    Queue(count ? first : -1, count);
}

void VulkanMesh::Draw(CPrimList *lists, int count)
{
    if (!lists) return;
    for (int i = 0; i < count; ++i)
        Queue(lists[i].m_FirstIndex, lists[i].m_NumIndices);
}

void VulkanMesh::CopyToMeshBuilder(int v, int nv, int i, int ni, int offset, CMeshBuilder &builder)
{
    if (!Range(v, nv, vertices.size()) || !Range(i, ni, indices.size()))
        return;
    for (int j = 0; j < ni; ++j)
        if (offset < -int(indices[i + j]) || offset > 65535 - indices[i + j])
            return;
    for (int j = v; j < v + nv; ++j)
    {
        const auto &a = specularOnly ? dummyAttributes : attributes[j];
        const auto &src = vertices[j];
        builder.Position3fv(src.position);
        builder.Color4ub(src.bgra[2], src.bgra[1], src.bgra[0], src.bgra[3]);
        builder.Normal3fv(a.normal);
        for (int k = 0; k < VERTEX_MAX_TEXTURE_COORDINATES; ++k)
            builder.TexCoord3fv(k, a.uv[k]);
        builder.TangentS3fv(a.tangentS);
        builder.TangentT3fv(a.tangentT);
        builder.TangentSxT3fv(a.tangentST);
        builder.UserData(a.user);
        const auto specular = specularOnly ? src.bgra : a.specular;
        builder.Specular3ub(specular[2], specular[1], specular[0]);
        for (int k = 0; k < boneWeights; ++k) builder.BoneWeight(k, a.weights[k]);
        for (int k = 0; k < 4; ++k) builder.BoneMatrix(k, a.bones[k]);
        builder.AdvanceVertex();
    }
    for (int j = i; j < i + ni; ++j)
        builder.FastIndex(static_cast<unsigned short>(indices[j] + offset));
}

void VulkanMesh::CallSoftwareVertexShader(CMeshBuilder *builder)
{
    if (!dynamic || !material || !builder || lock != Lock::Write) return;
    auto shader = static_cast<IMaterialInternal *>(material)->GetSoftwareVertexShader();
    if (shader)
    {
        builder->Reset();
        shader(*builder, material->GetShaderParams(), &api);
    }
}

void VulkanMesh::Spew(int nv, int ni, const MeshDesc_t &d)
{
    Msg(FRAME_API_NAME " mesh: primitive %d, first vertex %d, %d vertices, %d indices\n",
        int(primitive), d.m_FirstVertex, nv, ni);
}

void VulkanMesh::ValidateData(int nv, int ni, const MeshDesc_t &d)
{
    if (lock == Lock::None || !Range(d.m_FirstVertex, nv, vertices.size()) ||
        (ni > 0 && !d.m_pIndices && primitive != MATERIAL_POINTS))
        Warning(FRAME_API_NAME ": invalid mesh descriptor\n");
}
