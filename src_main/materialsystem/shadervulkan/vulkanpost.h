#pragma once

#include <algorithm>
#include "vulkanrenderer.h"

// Temporarily splice fullscreen passes between the last 3D draw and VGUI.
// ReadPixels may run repeatedly before Present, or before more draws arrive.
class VulkanPostProcess
{
    VulkanFrame &frame;
    size_t passes = 0;

    static void Target(std::shared_ptr<VulkanTexture> &image, uint32_t w, uint32_t h)
    {
        if (image && image->width == w && image->height == h) return;
        image = std::make_shared<VulkanTexture>(w, h, 0);
        image->renderTarget = image->postTarget = true;
    }

public:
    VulkanPostProcess(const VulkanPostProcess &) = delete;
    VulkanPostProcess &operator=(const VulkanPostProcess &) = delete;

    VulkanPostProcess(VulkanFrame &f, int w, int h, bool fxaa, float ssao, float bloom) : frame(f)
    {
        if (w < 4 || h < 4 || (!fxaa && ssao <= 0 && bloom <= 0)) return;

        const VulkanDrawState *world = nullptr;
        size_t end = 0;
        for (size_t i = f.draws.size(); i > 0; --i)
        {
            const auto &draw = f.draws[i - 1];
            const auto &s = draw.state;
            if (s.target || !draw.indexCount || !s.perspective) continue;
            if (!end) end = i;
            // The weapon uses another projection and depth range [0,0.3].
            if (s.maxDepth < 1 || s.minDepth > 0) continue;
            if (s.x || s.y || s.width != w || s.height != h) return;
            world = &s;
            break;
        }
        if (!world) return;

        // Experimental underwater fog already flattened the world depth.
        if (!world->projectionX || !world->projectionY) ssao = 0;
        if (f.composite != SIZE_MAX)
        {
            end = std::max(end, f.composite + 1);
            ssao = 0;
        }
        if (!fxaa && ssao <= 0 && bloom <= 0) return;
        Target(f.postScene, w, h);
        if (ssao > 0) Target(f.occlusion, (w + 1) / 2, (h + 1) / 2);
        else f.occlusion.reset();

        VulkanDrawState post;
        post.depth = VulkanDepth::Disabled;
        post.textures[WaterRefraction] = f.postScene;
        post.surface.viewport = {float(w), float(h), world->projectionX, world->projectionY};
        post.surface.clip = world->surface.clip;
        post.surface.flags[0] = fxaa ? 1 : 0;
        post.surface.waterFog = {ssao, bloom, 0, 0};

        VulkanFrame::Draw list[5];
        auto append = [&](VulkanPass pass, int width, int height) {
            post.width = width;
            post.height = height;
            post.surface.flags[3] = pass;
            list[passes++] = {VulkanPrimitive::Triangles, int(f.vertices.size()),
                               uint32_t(f.indices.size()), 3, post};
        };
        if (f.occlusion)
        {
            append(OcclusionPass, f.occlusion->width, f.occlusion->height);
            post.textures[Mask] = f.occlusion;
        }
        // Keep each input alive until its final sample. No read/write aliasing.
        if (bloom > 0)
        {
            const int bw = (w + 3) / 4, bh = (h + 3) / 4;
            for (auto &level : f.bloom) Target(level, bw, bh);
            append(BloomExtractPass, bw, bh);
            post.textures[SecondBase] = f.bloom[0];
            append(BloomHorizontalPass, bw, bh);
            post.textures[SecondBase] = f.bloom[1];
            append(BloomVerticalPass, bw, bh);
            post.textures[SecondBase] = f.bloom[2];
        }
        else f.bloom = {};
        append(ResolvePass, w, h);

        f.vertices.reserve(f.vertices.size() + 3);
        f.indices.reserve(f.indices.size() + 3);
        f.draws.insert(f.draws.begin() + end, list, list + passes);
        f.vertices.resize(f.vertices.size() + 3);
        f.indices.insert(f.indices.end(), {0, 1, 2});
        f.postBegin = end;
    }

    ~VulkanPostProcess()
    {
        if (!passes) return;
        auto at = frame.draws.begin() + frame.postBegin;
        frame.draws.erase(at, at + passes);
        frame.vertices.resize(frame.vertices.size() - 3);
        frame.indices.resize(frame.indices.size() - 3);
        frame.postBegin = SIZE_MAX;
    }
};
