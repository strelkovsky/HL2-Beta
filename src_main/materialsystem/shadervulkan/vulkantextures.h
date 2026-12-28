#pragma once

// Included by vulkanrenderer.cpp in its private Vulkan namespace.
// A single frame is in flight. All cache maintenance runs after its fence.
struct TextureCache
{
    struct Image
    {
        std::weak_ptr<VulkanTexture> source;
        raii::DeviceMemory memory{nullptr};
        raii::Image image{nullptr};
        raii::ImageView view{nullptr}, srgbView{nullptr};
        bool needsSRGB = false;
        raii::DeviceMemory depthMemory{nullptr};
        raii::Image depth{nullptr};
        raii::ImageView depthView{nullptr};
        raii::Framebuffer framebuffer{nullptr};
        bool initialized = false;
        uint32_t mips = 0;
        uint64_t revision = 0;
    };

    const raii::Device &device;
    const raii::PhysicalDevice &gpu;
    raii::DescriptorSetLayout layout{nullptr};
    raii::Sampler depthSampler{nullptr};
    std::shared_ptr<VulkanTexture> white = std::make_shared<VulkanTexture>(1, 1, 1);
    std::shared_ptr<VulkanTexture> blackCube = std::make_shared<VulkanTexture>(1, 1, 1, true);
    std::unordered_map<VulkanTexture *, Image> images;
    std::unordered_map<int, raii::Sampler> samplers;
    std::unique_ptr<HostBuffer> staging, surfaces, bones, lights, shadowData;
    std::unordered_set<VulkanTexture *> targets, copies;
    raii::DescriptorPool pool{nullptr};
    uint32_t capacity = 0;
    std::vector<raii::DescriptorSet> sets;
    // Identical images can be bound simultaneously with different read modes.
    using TextureKey = std::pair<std::array<VulkanTexture *, SlotCount>, uint32_t>;
    std::map<TextureKey, uint32_t> bindings;

    TextureCache(const raii::Device &device, const raii::PhysicalDevice &gpu)
        : device(device), gpu(gpu)
    {
        white->levels.front().assign(4, 255);
        white->revision = 1;
        blackCube->levels.front().assign(6 * 4, 0);
        vk::DescriptorSetLayoutBinding slots[SlotCount + 6];
        for (uint32_t i = 0; i < SlotCount; ++i)
            slots[i] = vk::DescriptorSetLayoutBinding(i, vk::DescriptorType::eCombinedImageSampler, 1,
                                                       vk::ShaderStageFlagBits::eFragment);
        slots[SlotCount] = vk::DescriptorSetLayoutBinding(SlotCount, vk::DescriptorType::eStorageBuffer, 1,
                                                         vk::ShaderStageFlagBits::eVertex);
        slots[SlotCount + 1] = vk::DescriptorSetLayoutBinding(SlotCount + 1, vk::DescriptorType::eStorageBuffer,
                                                             1, vk::ShaderStageFlagBits::eVertex);
        slots[SlotCount + 2] = vk::DescriptorSetLayoutBinding(SlotCount + 2, vk::DescriptorType::eCombinedImageSampler,
                                                             1, vk::ShaderStageFlagBits::eFragment);
        slots[SlotCount + 3] = vk::DescriptorSetLayoutBinding(SlotCount + 3, vk::DescriptorType::eStorageBuffer,
                                      1, vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment);
        slots[SlotCount + 4] = vk::DescriptorSetLayoutBinding(SlotCount + 4, vk::DescriptorType::eCombinedImageSampler,
                                                             1, vk::ShaderStageFlagBits::eFragment);
        slots[SlotCount + 5] = vk::DescriptorSetLayoutBinding(SlotCount + 5, vk::DescriptorType::eStorageBuffer,
                                                             1, vk::ShaderStageFlagBits::eFragment);
        const auto clampEdge = vk::SamplerAddressMode::eClampToEdge;
        depthSampler = device.createSampler(vk::SamplerCreateInfo().setAddressModeU(clampEdge).setAddressModeV(clampEdge));
        layout = device.createDescriptorSetLayout({{}, uint32_t(std::size(slots)), slots});
    }

    vk::Sampler Sampler(const VulkanTexture &t, bool clampEdges, int requested)
    {
        bool s = clampEdges || t.clampS, v = clampEdges || t.clampT;
        const int aniso = t.mipmapped && t.levels.size() > 1 && !t.minPoint && !t.magPoint
            ? requested : 1;
        int key = int(s) | (int(v) << 1) | (int(t.minPoint) << 2) | (int(t.magPoint) << 3)
                | (int(t.mipmapped) << 4) | (int(t.trilinear) << 5) | (aniso << 6);
        auto it = samplers.find(key);
        if (it != samplers.end()) return *it->second;
        vk::SamplerCreateInfo info;
        info.setMagFilter(t.magPoint ? vk::Filter::eNearest : vk::Filter::eLinear)
            .setMinFilter(t.minPoint ? vk::Filter::eNearest : vk::Filter::eLinear)
            .setAnisotropyEnable(aniso > 1).setMaxAnisotropy(float(aniso))
            .setMipmapMode(t.trilinear || aniso > 1 ? vk::SamplerMipmapMode::eLinear : vk::SamplerMipmapMode::eNearest)
            .setAddressModeU(s ? vk::SamplerAddressMode::eClampToEdge : vk::SamplerAddressMode::eRepeat)
            .setAddressModeV(v ? vk::SamplerAddressMode::eClampToEdge : vk::SamplerAddressMode::eRepeat)
            .setMaxLod(t.mipmapped ? VK_LOD_CLAMP_NONE : 0.f);
        return *samplers.emplace(key, device.createSampler(info)).first->second;
    }

    void Upload(const raii::CommandBuffer &cmd, VulkanTexture &t, Image &dst, size_t &offset)
    {
        // The first mip must start on a block boundary. All subsequent
        // mips and cube faces occupy a whole number of the same blocks.
        offset = (offset + 15) & ~size_t(15);
        std::vector<vk::BufferImageCopy> regions;
        for (uint32_t i = 0; i < t.levels.size() && !t.levels[i].empty(); ++i)
        {
            const auto &bytes = t.levels[i];
            memcpy(static_cast<uint8_t *>(staging->mapped) + offset, bytes.data(), bytes.size());
            vk::Extent3D size(std::max(1u, t.width >> i), std::max(1u, t.height >> i), 1);
            vk::ImageSubresourceLayers layer(vk::ImageAspectFlagBits::eColor, i, 0, t.layers);
            regions.emplace_back(offset, 0, 0, layer, vk::Offset3D{}, size);
            offset += bytes.size();
        }

        const uint32_t count = uint32_t(regions.size());
        const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, count, 0, t.layers);
        if (dst.mips != count)
        {
            using C = VulkanTexture::Compression;
            auto format = vk::Format::eB8G8R8A8Unorm;
            auto srgb = vk::Format::eB8G8R8A8Srgb;
            // Preserve signed displacement and the implicit alpha of one for
            // UV88. ImageLoader's BGRA conversion would set that alpha to zero.
            if (t.signedChannels == 2) format = vk::Format::eR8G8Snorm;
            if (t.signedChannels == 4) format = vk::Format::eR8G8B8A8Snorm;
            switch (t.compression)
            {
            case C::BC1: format = vk::Format::eBc1RgbaUnormBlock; srgb = vk::Format::eBc1RgbaSrgbBlock; break;
            case C::BC2: format = vk::Format::eBc2UnormBlock; srgb = vk::Format::eBc2SrgbBlock; break;
            case C::BC3: format = vk::Format::eBc3UnormBlock; srgb = vk::Format::eBc3SrgbBlock; break;
            default: break;
            }
            dst.view.clear();
            dst.srgbView.clear();
            vk::ImageCreateFlags flags;
            if (t.layers == 6) flags = vk::ImageCreateFlagBits::eCubeCompatible;
            if (dst.needsSRGB) flags |= vk::ImageCreateFlagBits::eMutableFormat;
            dst.image = device.createImage({flags, vk::ImageType::e2D, format, {t.width, t.height, 1},
                count, t.layers, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
                vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled});
            dst.memory = Allocate(device, gpu, dst.image.getMemoryRequirements(),
                                  vk::MemoryPropertyFlagBits::eDeviceLocal);
            dst.image.bindMemory(*dst.memory, 0);
            const auto viewType = t.layers == 6 ? vk::ImageViewType::eCube : vk::ImageViewType::e2D;
            dst.view = device.createImageView({{}, *dst.image, viewType, format, {}, range});
            if (dst.needsSRGB)
                dst.srgbView = device.createImageView({{}, *dst.image, viewType, srgb, {}, range});
            dst.mips = count;
        }

        // Every revision replaces all texels, including unchanged parts of patched pages.
        vk::ImageMemoryBarrier barrier({}, vk::AccessFlagBits::eTransferWrite,
            vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *dst.image, range);
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eTransfer,
                            {}, {}, {}, barrier);
        cmd.copyBufferToImage(*staging->buffer, *dst.image, vk::ImageLayout::eTransferDstOptimal, regions);
        barrier.setOldLayout(vk::ImageLayout::eTransferDstOptimal).setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setSrcAccessMask(vk::AccessFlagBits::eTransferWrite).setDstAccessMask(vk::AccessFlagBits::eShaderRead);
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader,
                            {}, {}, {}, barrier);
        dst.revision = t.revision;
    }

    const std::shared_ptr<VulkanTexture> &Resolve(const VulkanDrawState &s, size_t i) const
    {
        const auto &tex = s.textures[i];
        if (tex && tex != s.target && copies.count(tex.get())) return tex;
        // Shadow atlas tiles persist until invalidated by the client.
        if (tex && tex->shadowAtlas && s.target != tex && images.count(tex.get()) &&
            (images.at(tex.get()).initialized || targets.count(tex.get()))) return tex;
        // Never sample the attachment being written or a stale view from a prior frame.
        if (tex && (!tex->renderTarget || (!s.target && targets.count(tex.get())))) return tex;
        return i == Environment ? blackCube : white;
    }

    TextureKey Key(const VulkanDrawState &s) const
    {
        TextureKey key{};
        key.second = s.srgbReads;
        for (size_t i = 0; i < SlotCount; ++i)
        {
            key.first[i] = Resolve(s, i).get();
            if (key.first[i]->signedChannels) key.second &= ~(1u << i);
        }
        return key;
    }

    void CreateTarget(Image &dst, const VulkanTexture &t, vk::RenderPass pass, vk::Format depthFormat)
    {
        const auto format = vk::Format::eB8G8R8A8Unorm;
        const vk::Extent3D size(t.width, t.height, 1);
        dst.image = device.createImage({vk::ImageCreateFlagBits::eMutableFormat, vk::ImageType::e2D,
            format, size, 1, 1, vk::SampleCountFlagBits::e1,
            vk::ImageTiling::eOptimal, vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled |
            vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst});
        dst.memory = Allocate(device, gpu, dst.image.getMemoryRequirements(), vk::MemoryPropertyFlagBits::eDeviceLocal);
        dst.image.bindMemory(*dst.memory, 0);
        dst.view = device.createImageView({{}, *dst.image, vk::ImageViewType::e2D, format, {},
            {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}});
        dst.depth = device.createImage({{}, vk::ImageType::e2D, depthFormat, size, 1, 1, vk::SampleCountFlagBits::e1,
            vk::ImageTiling::eOptimal, vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled});
        dst.depthMemory = Allocate(device, gpu, dst.depth.getMemoryRequirements(), vk::MemoryPropertyFlagBits::eDeviceLocal);
        dst.depth.bindMemory(*dst.depthMemory, 0);
        dst.depthView = device.createImageView({{}, *dst.depth, vk::ImageViewType::e2D, depthFormat, {},
            {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1}});
        vk::ImageView attachments[] = {*dst.view, *dst.depthView};
        dst.framebuffer = device.createFramebuffer({{}, pass, 2, attachments, t.width, t.height, 1});
    }

    void Record(const raii::CommandBuffer &cmd, const VulkanFrame &frame, vk::RenderPass pass, vk::Format depthFormat,
                vk::ImageView shadowView)
    {
        sets.clear();
        bindings.clear();
        targets.clear();
        copies.clear();
        for (auto it = images.begin(); it != images.end(); )
        {
            if (it->second.source.expired()) it = images.erase(it);
            else ++it;
        }
        if (frame.draws.empty()) return;
        auto allocateTarget = [&](const std::shared_ptr<VulkanTexture> &tex) {
            if (!targets.insert(tex.get()).second) return;
            auto &image = images[tex.get()];
            image.source = tex;
            if (!*image.framebuffer) CreateTarget(image, *tex, pass, depthFormat);
        };
        // Cache updates to the shadow atlas even when the receiver is offscreen.
        if (frame.composite != SIZE_MAX) allocateTarget(frame.scene);
        if (frame.postBegin != SIZE_MAX)
        {
            allocateTarget(frame.postScene);
            if (frame.occlusion) allocateTarget(frame.occlusion);
            for (const auto &level : frame.bloom) if (level) allocateTarget(level);
        }
        std::unordered_set<VulkanTexture *> written;
        for (auto &draw : frame.draws)
            if (draw.state.target)
            {
                written.insert(draw.state.target.get());
                if (draw.state.target->shadowAtlas) allocateTarget(draw.state.target);
            }
        for (auto &draw : frame.draws)
        {
            if (draw.state.target || !draw.indexCount) continue;
            for (auto &tex : draw.state.textures)
            {
                if (!tex || !tex->renderTarget || !written.count(tex.get())) continue;
                allocateTarget(tex);
            }
        }
        // A framebuffer copy is an event within a view, never an independent
        // render target. Avoid splitting passes for unused screen captures.
        std::unordered_set<VulkanTexture *> requested;
        for (const auto &draw : frame.draws)
            if (draw.copyTo && !targets.count(draw.copyTo.get())) requested.insert(draw.copyTo.get());
        for (const auto &draw : frame.draws)
        {
            if (requested.empty()) break;
            if (!draw.indexCount || (draw.state.target && !targets.count(draw.state.target.get()))) continue;
            for (const auto &tex : draw.state.textures)
            {
                if (!requested.erase(tex.get())) continue;
                copies.insert(tex.get());
                auto &image = images[tex.get()];
                image.source = tex;
                if (!*image.framebuffer) CreateTarget(image, *tex, pass, depthFormat);
            }
        }
        if (!shadowData) shadowData = std::make_unique<HostBuffer>(device, gpu,
            vk::BufferUsageFlagBits::eStorageBuffer, sizeof(VulkanShadowData));
        memcpy(shadowData->mapped, &frame.shadows, sizeof(frame.shadows));
        size_t lightSize = std::max<size_t>(1, frame.lights.size()) * sizeof(VulkanLighting);
        if (!lights || lights->capacity < lightSize)
            lights = std::make_unique<HostBuffer>(device, gpu, vk::BufferUsageFlagBits::eStorageBuffer, lightSize);
        if (!frame.lights.empty()) memcpy(lights->mapped, frame.lights.data(), lightSize);
        const size_t paletteBytes = frame.palettes.size() * sizeof(VulkanFrame::Matrix);
        const size_t boneSize = std::max(paletteBytes, sizeof(VulkanFrame::Matrix));
        if (!bones || bones->capacity < boneSize)
            bones = std::make_unique<HostBuffer>(device, gpu, vk::BufferUsageFlagBits::eStorageBuffer, boneSize);
        if (paletteBytes) memcpy(bones->mapped, frame.palettes.data(), paletteBytes);
        const size_t size = sizeof(VulkanSurface) * frame.draws.size();
        if (!surfaces || surfaces->capacity < size)
            surfaces = std::make_unique<HostBuffer>(device, gpu, vk::BufferUsageFlagBits::eStorageBuffer, size);
        auto dst = static_cast<uint8_t *>(surfaces->mapped);
        for (auto &draw : frame.draws)
        {
            auto surface = draw.state.surface;
            if (draw.state.useLightmap && frame.shadows.control[0] > 0) surface.flags[1] |= 16;
            if (draw.state.shadow && Resolve(draw.state, Base) == white) surface.flags[2] = 1;
            if (draw.state.water)
            {
                if (targets.count(draw.state.textures[WaterReflection].get())) surface.skin[2] |= 1;
                if (targets.count(draw.state.textures[WaterRefraction].get())) surface.skin[2] |= 2;
                if (draw.state.textures[Environment]) surface.skin[2] |= 4;
            }
            memcpy(dst, &surface, sizeof(surface));
            dst += sizeof(VulkanSurface);
            if (!draw.indexCount || (draw.state.target && !targets.count(draw.state.target.get()))) continue;
            const auto &s = draw.state;
            const auto key = Key(s);
            if (!bindings.emplace(key, uint32_t(bindings.size())).second) continue;
            for (size_t i = 0; i < SlotCount; ++i)
            {
                const auto &tex = Resolve(s, i);
                auto &image = images[tex.get()];
                image.source = tex;
                if (!(key.second & (1u << i)) || image.needsSRGB) continue;
                image.needsSRGB = true;
                if (tex->renderTarget)
                {
                    image.srgbView = device.createImageView({{}, *image.image, vk::ImageViewType::e2D,
                        vk::Format::eB8G8R8A8Srgb, {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}});
                }
                else
                {
                    // A VTF already in use may first need a second view in a
                    // later frame. Re-upload it once with mutable format support.
                    image.mips = 0;
                }
            }
        }
        if (bindings.empty()) return;
        size_t bytes = 0;
        for (auto &[tex, image] : images)
            if (!tex->renderTarget && (image.revision != tex->revision || !image.mips))
            {
                bytes = (bytes + 15) & ~size_t(15);
                for (auto &level : tex->levels) bytes += level.size();
            }
        if (bytes && (!staging || staging->capacity < bytes))
            staging = std::make_unique<HostBuffer>(device, gpu, vk::BufferUsageFlagBits::eTransferSrc, bytes);
        size_t offset = 0;
        for (auto &[tex, image] : images)
            if (!tex->renderTarget && (image.revision != tex->revision || !image.mips))
                Upload(cmd, *tex, image, offset);

        const uint32_t count = uint32_t(bindings.size());
        if (count > capacity)
        {
            capacity = count * 2;
            vk::DescriptorPoolSize sizes[] = {
                {vk::DescriptorType::eCombinedImageSampler, (SlotCount + 2) * capacity},
                {vk::DescriptorType::eStorageBuffer, 4 * capacity}
            };
            pool = device.createDescriptorPool({vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, capacity, 2, sizes});
        }
        std::vector<vk::DescriptorSetLayout> layouts(count, *layout);
        sets = device.allocateDescriptorSets({*pool, count, layouts.data()});
        for (auto &[binding, index] : bindings)
        {
            const auto &[key, srgbReads] = binding;
            const auto read = vk::ImageLayout::eShaderReadOnlyOptimal;
            vk::DescriptorImageInfo views[SlotCount];
            vk::WriteDescriptorSet writes[SlotCount + 6];
            for (uint32_t i = 0; i < SlotCount; ++i)
            {
                const auto &image = images.at(key[i]);
                const auto view = (srgbReads & (1u << i)) ? *image.srgbView : *image.view;
                const bool clampEdges = i == Lightmap || i == Environment || key[i]->renderTarget;
                const auto sampler = Sampler(*key[i], clampEdges, clampEdges ? 1 : frame.anisotropy);
                views[i] = vk::DescriptorImageInfo(sampler, view, read);
                writes[i] = vk::WriteDescriptorSet(*sets[index], i, 0, 1,
                    vk::DescriptorType::eCombinedImageSampler, &views[i]);
            }
            vk::DescriptorBufferInfo buffer(*surfaces->buffer, 0, size);
            writes[SlotCount] = vk::WriteDescriptorSet(*sets[index], SlotCount, 0, 1,
                vk::DescriptorType::eStorageBuffer, nullptr, &buffer);
            vk::DescriptorBufferInfo palette(*bones->buffer, 0, boneSize);
            writes[SlotCount + 1] = vk::WriteDescriptorSet(*sets[index], SlotCount + 1, 0, 1,
                vk::DescriptorType::eStorageBuffer, nullptr, &palette);
            auto &depth = images.at(key[WaterRefraction]);
            vk::DescriptorImageInfo floorDepth(*depthSampler,
                key[WaterRefraction]->renderTarget ? *depth.depthView : *depth.view, read);
            writes[SlotCount + 2] = vk::WriteDescriptorSet(*sets[index], SlotCount + 2, 0, 1,
                vk::DescriptorType::eCombinedImageSampler, &floorDepth);
            vk::DescriptorBufferInfo lightSets(*lights->buffer, 0, lightSize);
            writes[SlotCount + 3] = vk::WriteDescriptorSet(*sets[index], SlotCount + 3, 0, 1,
                vk::DescriptorType::eStorageBuffer, nullptr, &lightSets);
            vk::DescriptorImageInfo maps(*depthSampler, shadowView ? shadowView : *images.at(key[Base]).view, read);
            writes[SlotCount + 4] = vk::WriteDescriptorSet(*sets[index], SlotCount + 4, 0, 1,
                vk::DescriptorType::eCombinedImageSampler, &maps);
            vk::DescriptorBufferInfo sources(*shadowData->buffer, 0, sizeof(VulkanShadowData));
            writes[SlotCount + 5] = vk::WriteDescriptorSet(*sets[index], SlotCount + 5, 0, 1,
                vk::DescriptorType::eStorageBuffer, nullptr, &sources);
            device.updateDescriptorSets(writes, {});
        }
    }

    vk::DescriptorSet Get(const VulkanDrawState &s) const { return *sets[bindings.at(Key(s))]; }
};
