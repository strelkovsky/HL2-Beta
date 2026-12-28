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
        raii::ImageView view{nullptr};
        uint32_t mips = 0;
        uint64_t revision = 0;
    };

    const raii::Device &device;
    const raii::PhysicalDevice &gpu;
    raii::DescriptorSetLayout layout{nullptr};
    std::shared_ptr<VulkanTexture> white = std::make_shared<VulkanTexture>(1, 1, 1);
    std::unordered_map<VulkanTexture *, Image> images;
    std::unordered_map<int, raii::Sampler> samplers;
    std::unique_ptr<HostBuffer> staging;
    raii::DescriptorPool pool{nullptr};
    uint32_t capacity = 0;
    std::vector<raii::DescriptorSet> sets;
    using Pair = std::pair<VulkanTexture *, VulkanTexture *>;
    std::map<Pair, uint32_t> bindings;

    TextureCache(const raii::Device &device, const raii::PhysicalDevice &gpu)
        : device(device), gpu(gpu)
    {
        white->levels.front().assign(4, 255);
        white->revision = 1;
        vk::DescriptorSetLayoutBinding slots[] = {
            {0, vk::DescriptorType::eCombinedImageSampler, 1, vk::ShaderStageFlagBits::eFragment},
            {1, vk::DescriptorType::eCombinedImageSampler, 1, vk::ShaderStageFlagBits::eFragment}
        };
        layout = device.createDescriptorSetLayout({{}, 2, slots});
    }

    vk::Sampler Sampler(const VulkanTexture &t, bool lightmap)
    {
        bool s = lightmap || t.clampS, v = lightmap || t.clampT;
        int key = int(s) | (int(v) << 1) | (int(t.minPoint) << 2) | (int(t.magPoint) << 3)
                | (int(t.mipmapped) << 4) | (int(t.trilinear) << 5);
        auto it = samplers.find(key);
        if (it != samplers.end()) return *it->second;
        vk::SamplerCreateInfo info;
        info.setMagFilter(t.magPoint ? vk::Filter::eNearest : vk::Filter::eLinear)
            .setMinFilter(t.minPoint ? vk::Filter::eNearest : vk::Filter::eLinear)
            .setMipmapMode(t.trilinear ? vk::SamplerMipmapMode::eLinear : vk::SamplerMipmapMode::eNearest)
            .setAddressModeU(s ? vk::SamplerAddressMode::eClampToEdge : vk::SamplerAddressMode::eRepeat)
            .setAddressModeV(v ? vk::SamplerAddressMode::eClampToEdge : vk::SamplerAddressMode::eRepeat)
            .setMaxLod(t.mipmapped ? VK_LOD_CLAMP_NONE : 0.f);
        return *samplers.emplace(key, device.createSampler(info)).first->second;
    }

    void Upload(const raii::CommandBuffer &cmd, VulkanTexture &t, Image &dst, size_t &offset)
    {
        std::vector<vk::BufferImageCopy> regions;
        for (uint32_t i = 0; i < t.levels.size() && !t.levels[i].empty(); ++i)
        {
            const auto &bytes = t.levels[i];
            memcpy(static_cast<uint8_t *>(staging->mapped) + offset, bytes.data(), bytes.size());
            vk::Extent3D size(std::max(1u, t.width >> i), std::max(1u, t.height >> i), 1);
            vk::ImageSubresourceLayers layer(vk::ImageAspectFlagBits::eColor, i, 0, 1);
            regions.emplace_back(offset, 0, 0, layer, vk::Offset3D{}, size);
            offset += bytes.size();
        }

        const uint32_t count = uint32_t(regions.size());
        const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, count, 0, 1);
        if (dst.mips != count)
        {
            const auto format = vk::Format::eB8G8R8A8Unorm;
            dst.view.clear();
            dst.image = device.createImage({{}, vk::ImageType::e2D, format, {t.width, t.height, 1},
                count, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
                vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled});
            dst.memory = Allocate(device, gpu, dst.image.getMemoryRequirements(),
                                  vk::MemoryPropertyFlagBits::eDeviceLocal);
            dst.image.bindMemory(*dst.memory, 0);
            dst.view = device.createImageView({{}, *dst.image, vk::ImageViewType::e2D, format, {}, range});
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

    Pair Key(const VulkanDrawState &s) const
    {
        return {s.base ? s.base.get() : white.get(), s.lightmap ? s.lightmap.get() : white.get()};
    }

    void Record(const raii::CommandBuffer &cmd, const VulkanFrame &frame)
    {
        sets.clear();
        bindings.clear();
        for (auto it = images.begin(); it != images.end(); )
        {
            if (it->second.source.expired()) it = images.erase(it);
            else ++it;
        }
        for (auto &draw : frame.draws)
        {
            if (!draw.indexCount) continue;
            const auto &s = draw.state;
            if (!bindings.emplace(Key(s), uint32_t(bindings.size())).second) continue;
            for (const auto &tex : {s.base ? s.base : white, s.lightmap ? s.lightmap : white})
                images[tex.get()].source = tex;
        }
        if (bindings.empty()) return;
        size_t bytes = 0;
        for (auto &[tex, image] : images)
            if (image.revision != tex->revision || !image.mips)
                for (auto &level : tex->levels) bytes += level.size();
        if (bytes && (!staging || staging->capacity < bytes))
            staging = std::make_unique<HostBuffer>(device, gpu, vk::BufferUsageFlagBits::eTransferSrc, bytes);
        size_t offset = 0;
        for (auto &[tex, image] : images)
            if (image.revision != tex->revision || !image.mips)
                Upload(cmd, *tex, image, offset);

        const uint32_t count = uint32_t(bindings.size());
        if (count > capacity)
        {
            capacity = count * 2;
            vk::DescriptorPoolSize size(vk::DescriptorType::eCombinedImageSampler, 2 * capacity);
            pool = device.createDescriptorPool({vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, capacity, 1, &size});
        }
        std::vector<vk::DescriptorSetLayout> layouts(count, *layout);
        sets = device.allocateDescriptorSets({*pool, count, layouts.data()});
        for (auto &[key, index] : bindings)
        {
            const auto read = vk::ImageLayout::eShaderReadOnlyOptimal;
            vk::DescriptorImageInfo base(Sampler(*key.first, false), *images.at(key.first).view, read);
            vk::DescriptorImageInfo light(Sampler(*key.second, true), *images.at(key.second).view, read);
            vk::WriteDescriptorSet writes[] = {
                {*sets[index], 0, 0, 1, vk::DescriptorType::eCombinedImageSampler, &base},
                {*sets[index], 1, 0, 1, vk::DescriptorType::eCombinedImageSampler, &light}
            };
            device.updateDescriptorSets(writes, {});
        }
    }

    vk::DescriptorSet Get(const VulkanDrawState &s) const { return *sets[bindings.at(Key(s))]; }
};
