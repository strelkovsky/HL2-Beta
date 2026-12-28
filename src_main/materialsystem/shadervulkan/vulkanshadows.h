#pragma once

// A sampled depth-only attachment independent of Source's projected silhouette
// atlas. All light views are recorded before reflection and main camera draws.
struct ShadowMaps
{
    static constexpr uint32_t Tile = VulkanShadowData::Tile;
    static constexpr uint32_t Width = Tile * VulkanShadowData::Columns;
    static constexpr uint32_t Height = Tile * VulkanShadowData::Rows;

    raii::DeviceMemory memory{nullptr};
    raii::Image image{nullptr};
    raii::ImageView view{nullptr};
    raii::RenderPass pass{nullptr};
    raii::Framebuffer framebuffer{nullptr};
    raii::Pipeline triangles{nullptr}, strips{nullptr};

    void Create(const raii::Device &device, const raii::PhysicalDevice &gpu,
                vk::Format format, vk::PipelineLayout layout)
    {
        image = device.createImage({{}, vk::ImageType::e2D, format, {Width, Height, 1}, 1, 1,
            vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
            vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled});
        memory = Allocate(device, gpu, image.getMemoryRequirements(), vk::MemoryPropertyFlagBits::eDeviceLocal);
        image.bindMemory(*memory, 0);
        view = device.createImageView({{}, *image, vk::ImageViewType::e2D, format, {},
                                       {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1}});
        vk::AttachmentDescription depth;
        depth.setFormat(format).setSamples(vk::SampleCountFlagBits::e1)
            .setLoadOp(vk::AttachmentLoadOp::eClear).setStoreOp(vk::AttachmentStoreOp::eStore)
            .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare).setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
            .setFinalLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
        vk::AttachmentReference ref(0, vk::ImageLayout::eDepthStencilAttachmentOptimal);
        vk::SubpassDescription subpass;
        subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics).setPDepthStencilAttachment(&ref);
        const auto tests = vk::PipelineStageFlagBits::eEarlyFragmentTests | vk::PipelineStageFlagBits::eLateFragmentTests;
        const auto shader = vk::PipelineStageFlagBits::eFragmentShader;
        const auto write = vk::AccessFlagBits::eDepthStencilAttachmentWrite;
        const auto read = vk::AccessFlagBits::eShaderRead;
        vk::SubpassDependency deps[] = {
            {VK_SUBPASS_EXTERNAL, 0, shader, tests, read, write | vk::AccessFlagBits::eDepthStencilAttachmentRead},
            {0, VK_SUBPASS_EXTERNAL, tests, shader, write, read}
        };
        pass = device.createRenderPass(vk::RenderPassCreateInfo().setAttachments(depth)
                                        .setSubpasses(subpass).setDependencies(deps));
        vk::ImageView attachment = *view;
        framebuffer = device.createFramebuffer({{}, *pass, 1, &attachment, Width, Height, 1});
        triangles = CreatePipeline(device, layout, *pass, vk::PrimitiveTopology::eTriangleList,
                                   VulkanDepth::LessEqual, VulkanBlend::Opaque, true);
        strips = CreatePipeline(device, layout, *pass, vk::PrimitiveTopology::eTriangleStrip,
                                VulkanDepth::LessEqual, VulkanBlend::Opaque, true);
    }

    // Conservative world-space bounds for rigid geometry. A skinned mesh
    // must not be culled using its bind pose.
    struct Caster
    {
        uint32_t draw;
        float center[3]{}, extent[3]{};
        bool skinned;

        Caster(const VulkanFrame &frame, uint32_t id) : draw(id)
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

    void Record(const raii::CommandBuffer &cmd, const VulkanFrame &frame, const TextureCache &cache,
                vk::PipelineLayout layout, vk::Buffer vertices, vk::Buffer indices)
    {
        const auto &maps = frame.shadows;
        std::vector<Caster> casters;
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
        vk::ClearValue clear = vk::ClearDepthStencilValue(1.f, 0);
        cmd.beginRenderPass({*pass, *framebuffer, {{}, {Width, Height}}, 1, &clear}, vk::SubpassContents::eInline);
        const vk::DeviceSize offset = 0;
        cmd.bindVertexBuffers(0, vertices, offset);
        cmd.bindIndexBuffer(indices, 0, vk::IndexType::eUint16);
        VulkanPrimitive bound = VulkanPrimitive::Count;
        for (int i = 0; i < int(maps.control[0]); ++i)
        {
            const int faces = maps.sources[i].params[3] > 0 ? 1 : 6;
            for (int face = 0; face < faces; ++face)
            {
                const int x = int(Tile) * face, y = int(Tile) * i;
                cmd.setViewport(0, vk::Viewport(float(x), float(y), float(Tile), float(Tile), 0, 1));
                cmd.setScissor(0, vk::Rect2D({x, y}, {Tile, Tile}));
                const auto &projection = maps.projection[i * 6 + face];
                for (const auto &caster : casters)
                {
                    if (!caster.Visible(projection)) continue;
                    const auto j = caster.draw;
                    const auto &draw = frame.draws[j];
                    const auto &s = draw.state;
                    if (draw.primitive != bound)
                    {
                        bound = draw.primitive;
                        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,
                            bound == VulkanPrimitive::Triangles ? *triangles : *strips);
                    }
                    cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 0, cache.Get(s), {});
                    auto constants = s.constants;
                    constants.mvp = projection;
                    constants.params[0] = -1; // world -> light clip space in mesh.vert
                    cmd.pushConstants(layout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(constants), &constants);
                    cmd.drawIndexed(draw.indexCount, 1, draw.firstIndex, draw.baseVertex, j);
                }
            }
        }
        cmd.endRenderPass();
    }
};
