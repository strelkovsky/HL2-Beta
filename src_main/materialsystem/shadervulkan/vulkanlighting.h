#pragma once

inline void SetupVulkanShadows(VulkanShadowData &data, const VulkanLightSource *lights,
                               int count, int quality, float radius)
{
    using namespace DirectX;
    static_assert(int(VulkanShadowData::Rows) == IVulkanLights::MaxLights);
    data = {};
    data.control = {0, float(std::clamp(quality, 0, 2)), std::clamp(radius, 0.f, 6.f),
                    float(VulkanShadowData::Tile)};
    if (!lights) return;
    for (int i = 0; i < std::min(count, int(IVulkanLights::MaxLights)); ++i)
    {
        const auto &l = lights[i];
        if (l.range <= 0.1f || (!l.models && !l.world)) continue;
        auto direction = XMVectorSet(l.direction[0], l.direction[1], l.direction[2], 0);
        const bool cone = l.outerCos > 0 && XMVectorGetX(XMVector3LengthSq(direction)) > 1e-6f;
        const int row = int(data.control[0]++);
        auto &s = data.sources[row];
        s.originRange = {l.position[0], l.position[1], l.position[2], l.range};
        s.colorAttenuation = {l.color[0], l.color[1], l.color[2], l.attenuation};
        if (cone) direction = XMVector3Normalize(direction);
        s.directionCone = {XMVectorGetX(direction), XMVectorGetY(direction), XMVectorGetZ(direction), l.outerCos};
        s.params = {l.innerCos, float(l.world), float(l.models), cone ? 1.f : 0.f};
        if (!quality) continue;
        const auto origin = XMVectorSet(l.position[0], l.position[1], l.position[2], 1);
        const float fov = cone ? std::clamp(2.f * acosf(std::min(1.f, l.outerCos)), 0.02f, XM_PI - 0.01f) : XM_PIDIV2;
        const auto projection = XMMatrixPerspectiveFovRH(fov, 1, std::min(0.5f, l.range * 0.05f), l.range);
        for (int face = 0; face < (cone ? 1 : 6); ++face)
        {
            // Major axis order must agree with shadowVisibility in mesh.frag.
            float axis[3]{};
            axis[face / 2] = face % 2 ? -1.f : 1.f;
            const auto look = cone ? direction : XMVectorSet(axis[0], axis[1], axis[2], 0);
            const auto up = fabsf(XMVectorGetZ(look)) > 0.99f ? XMVectorSet(0, 1, 0, 0) : XMVectorSet(0, 0, 1, 0);
            XMFLOAT4X4 matrix;
            XMStoreFloat4x4(&matrix, XMMatrixLookToRH(origin, look, up) * projection);
            memcpy(data.projection[row * 6 + face].data(), &matrix, sizeof(matrix));
        }
    }
}

// MaterialSystem supplies independent lighting and fog state. A draw must keep
// the lights that were active before StudioRender advanced to the next model.
struct VulkanSceneState
{
    LightDesc_t lights[4]{};
    MaterialFogMode_t mode = MATERIAL_FOG_NONE;
    float start = 0, end = 0, height = 0;
    bool waterPlane = false;
    std::array<unsigned char, 3> color{};
    size_t first = 0;

    void SetLight(VulkanFrame &frame, int i, const LightDesc_t &src)
    {
        if (unsigned(i) >= frame.lighting.lights.size()) return;
        auto &out = frame.lighting.lights[i];
        out = {};
        // Disabled lights in Source only initialize m_Type.
        lights[i].m_Type = src.m_Type;
        if (src.m_Type == MATERIAL_LIGHT_DISABLE) return;
        memcpy(&lights[i], &src, sizeof(src));
        const auto &c = src.m_Color;
        out.colorType = {c.x, c.y, c.z, float(src.m_Type)};
        if (src.m_Type != MATERIAL_LIGHT_DIRECTIONAL)
        {
            const auto &p = src.m_Position;
            out.originRange = {p.x, p.y, p.z, src.m_Range};
            out.attenuationCone = {src.m_Attenuation0, src.m_Attenuation1, src.m_Attenuation2, 0};
        }
        if (src.m_Type != MATERIAL_LIGHT_POINT)
        {
            const auto &d = src.m_Direction;
            out.directionPower = {d.x, d.y, d.z, 0};
        }
        if (src.m_Type == MATERIAL_LIGHT_SPOT)
        {
            out.directionPower[3] = src.m_Falloff;
            out.attenuationCone[3] = src.m_ThetaDot;
            out.outer[0] = src.m_PhiDot;
        }
    }

    // End the underwater view before view models and VGUI. The renderer draws
    // everything before this triangle into a color/depth pair, then samples it.
    void Composite(VulkanFrame &frame, int w, int h, double time)
    {
        if (w <= 0 || h <= 0 || frame.composite != SIZE_MAX) return;
        for (size_t i = first; i < frame.draws.size(); ++i)
        {
            const auto &draw = frame.draws[i];
            const auto &view = draw.state;
            if (view.target || !view.perspective || !draw.indexCount || view.surface.eye[2] > height) continue;
            if (!frame.scene || frame.scene->width != uint32_t(w) || frame.scene->height != uint32_t(h))
            {
                frame.scene = std::make_shared<VulkanTexture>(w, h, 0);
                frame.scene->renderTarget = true;
            }
            VulkanDrawState post;
            post.width = w;
            post.height = h;
            post.depth = VulkanDepth::Disabled;
            post.textures[WaterRefraction] = frame.scene;
            auto &s = post.surface;
            s.flags[3] = UnderwaterPass;
            s.clip = {0, 0, view.surface.clip[2], view.surface.clip[3]};
            s.waterFog = {color[0] / 255.f, color[1] / 255.f, color[2] / 255.f, start};
            s.viewport = {float(w), float(h), float(fmod(time, 4096.0)), std::max(end, start + 1.f)};
            frame.composite = frame.draws.size();
            frame.draws.push_back({VulkanPrimitive::Triangles, int(frame.vertices.size()),
                                   uint32_t(frame.indices.size()), 3, post});
            frame.vertices.resize(frame.vertices.size() + 3);
            frame.indices.insert(frame.indices.end(), {0, 1, 2});
            return;
        }
    }
};
