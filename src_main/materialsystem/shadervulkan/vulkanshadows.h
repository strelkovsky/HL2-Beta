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

    void Record(const raii::CommandBuffer &cmd, const VulkanFrame &frame, const TextureCache &cache,
                vk::PipelineLayout layout, vk::Buffer vertices, vk::Buffer indices)
    {
        const auto &maps = frame.shadows;
        const auto casters = CollectShadowCasters(frame);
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
