#pragma once

#include "vulkanrenderer.h"
#include <algorithm>
#include <cmath>

// Conservative world-space bounds for rigid geometry. A skinned mesh
// must not be culled using its bind pose.
struct ShadowCaster
{
    uint32_t draw;
    float center[3]{}, extent[3]{};
    bool skinned;

    ShadowCaster(const VulkanFrame &frame, uint32_t id) : draw(id)
    {
        const auto &d = frame.draws[id];
        skinned = d.state.surface.skin[1] != 0;
        if (skinned) return;
        auto position = [&](uint32_t n) {
            return frame.vertices[d.baseVertex + frame.indices[d.firstIndex + n]].position;
        };
        const auto *p = position(0);
        float lo[3]{p[0], p[1], p[2]}, hi[3]{p[0], p[1], p[2]};
        for (uint32_t n = 1; n < d.indexCount; ++n)
        {
            p = position(n);
            for (int k = 0; k < 3; ++k)
            {
                lo[k] = std::min(lo[k], p[k]);
                hi[k] = std::max(hi[k], p[k]);
            }
        }
        const auto &model = d.state.surface.model;
        for (int k = 0; k < 3; ++k)
        {
            center[k] = model[12 + k];
            for (int n = 0; n < 3; ++n)
            {
                center[k] += model[n * 4 + k] * (lo[n] + hi[n]) * 0.5f;
                extent[k] += std::abs(model[n * 4 + k]) * (hi[n] - lo[n]) * 0.5f;
            }
        }
    }

    bool Visible(const VulkanFrame::Matrix &m) const
    {
        if (skinned) return true;
        // Box support point against each clip plane (-w..w, -w..w, 0..w).
        for (int axis = 0; axis < 3; ++axis)
        for (int sign : {-1, 1})
        {
            auto plane = [&](int row) {
                const int i = row * 4;
                return (axis == 2 && sign > 0 ? 0.f : m[i + 3]) + sign * m[i + axis];
            };
            float farthest = plane(3);
            for (int k = 0; k < 3; ++k)
                farthest += center[k] * plane(k) + extent[k] * std::abs(plane(k));
            if (farthest < -0.01f) return false;
        }
        return true;
    }
};

inline std::vector<ShadowCaster> CollectShadowCasters(const VulkanFrame &frame)
{
    std::vector<ShadowCaster> casters;
    casters.reserve(frame.draws.size());
    for (uint32_t j = 0; j < frame.draws.size(); ++j)
    {
        const auto &draw = frame.draws[j];
        const auto &s = draw.state;
        if (!draw.indexCount || s.target || s.maxDepth < 0.99f ||
            s.depth != VulkanDepth::LessEqual || s.blend != VulkanBlend::Opaque ||
            s.surface.flags[3] != DiffusePass || (!s.useLightmap && !s.lit) ||
            (s.surface.flags[1] & 32) || (s.textures[Base] && s.textures[Base]->renderTarget)) continue;
        if (draw.primitive == VulkanPrimitive::Triangles || draw.primitive == VulkanPrimitive::TriangleStrip)
            casters.emplace_back(frame, j);
    }
    return casters;
}
