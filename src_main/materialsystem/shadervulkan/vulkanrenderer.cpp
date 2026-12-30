#include "vulkanrenderer.h"
#include "shadowcaster.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define VK_USE_PLATFORM_WIN32_KHR
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0
#include <windows.h>
#include <vulkan/vulkan_raii.hpp>
#include <algorithm>
#include <cmath>
#include <climits>
#include <stdexcept>
#include <vector>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace
{
namespace raii = vk::raii;

const uint32_t vertexCode[] =
#include "mesh.vert.inc"
;
const uint32_t shadowCode[] =
#include "shadow.frag.inc"
;
const uint32_t fragmentCode[] =
#include "mesh.frag.inc"
;

// The game is Win32. Only the SDK headers and host shader compiler are needed.
struct Loader
{
    HMODULE module = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    ~Loader() { if (module) FreeLibrary(module); }

    PFN_vkGetInstanceProcAddr Entry() const
    {
        auto proc = module ? GetProcAddress(module, "vkGetInstanceProcAddr") : nullptr;
        if (!proc)
            throw std::runtime_error("Win32 Vulkan loader unavailable");
        return reinterpret_cast<PFN_vkGetInstanceProcAddr>(proc);
    }
};

constexpr vk::PrimitiveTopology topologies[] = {
    vk::PrimitiveTopology::ePointList, vk::PrimitiveTopology::eLineList,
    vk::PrimitiveTopology::eTriangleList, vk::PrimitiveTopology::eTriangleStrip
};
static_assert(std::size(topologies) == size_t(VulkanPrimitive::Count));

raii::Pipeline CreatePipeline(const raii::Device &device, vk::PipelineLayout layout,
                              vk::RenderPass pass, vk::PrimitiveTopology topology, VulkanDepth depth,
                              VulkanBlend mode, bool depthOnly = false,
                              vk::CullModeFlags cull = {})
{
    auto vert = device.createShaderModule({{}, sizeof(vertexCode), vertexCode});
    auto frag = depthOnly ? device.createShaderModule({{}, sizeof(shadowCode), shadowCode}) :
                            device.createShaderModule({{}, sizeof(fragmentCode), fragmentCode});
    vk::PipelineShaderStageCreateInfo stages[] = {
        {{}, vk::ShaderStageFlagBits::eVertex, *vert, "main"},
        {{}, vk::ShaderStageFlagBits::eFragment, *frag, "main"}
    };
    vk::VertexInputBindingDescription binding(0, sizeof(VulkanVertex), vk::VertexInputRate::eVertex);
    vk::VertexInputAttributeDescription attributes[] = {
        {0, 0, vk::Format::eR32G32B32Sfloat, offsetof(VulkanVertex, position)},
        {1, 0, vk::Format::eB8G8R8A8Unorm, offsetof(VulkanVertex, bgra)},
        {2, 0, vk::Format::eR32G32Sfloat, offsetof(VulkanVertex, uv)},
        {3, 0, vk::Format::eR32G32Sfloat, offsetof(VulkanVertex, lightUV)},
        {4, 0, vk::Format::eR32G32B32Sfloat, offsetof(VulkanVertex, normal)},
        {5, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(VulkanVertex, tangent)},
        {6, 0, vk::Format::eR32G32B32Sfloat, offsetof(VulkanVertex, bitangent)},
        {7, 0, vk::Format::eR32Sfloat, offsetof(VulkanVertex, lightStep)},
        {8, 0, vk::Format::eR32G32Sfloat, offsetof(VulkanVertex, weights)},
        {9, 0, vk::Format::eR8G8B8A8Uint, offsetof(VulkanVertex, bones)}
    };
    vk::PipelineVertexInputStateCreateInfo input({}, 1, &binding, 10, attributes);
    vk::PipelineInputAssemblyStateCreateInfo assembly({}, topology);
    vk::DynamicState dynamicStates[] = {vk::DynamicState::eViewport, vk::DynamicState::eScissor,
                                        vk::DynamicState::eDepthBias};
    vk::PipelineDynamicStateCreateInfo dynamic({}, depthOnly ? 2 : 3, dynamicStates);
    vk::PipelineViewportStateCreateInfo view({}, 1, nullptr, 1, nullptr);
    vk::PipelineDepthStencilStateCreateInfo depthState;
    depthState.setDepthTestEnable(depth != VulkanDepth::Disabled)
        .setDepthWriteEnable(depth == VulkanDepth::LessEqual && mode == VulkanBlend::Opaque)
        .setDepthCompareOp(depth == VulkanDepth::Equal ? vk::CompareOp::eEqual : vk::CompareOp::eLessOrEqual);
    vk::PipelineRasterizationStateCreateInfo raster;
    // After the viewport Y flip the visible side of a Source model is clockwise.
    raster.setLineWidth(1.0f).setDepthBiasEnable(!depthOnly)
          .setFrontFace(vk::FrontFace::eClockwise).setCullMode(cull);
    vk::PipelineMultisampleStateCreateInfo samples;
    vk::PipelineColorBlendAttachmentState color;
    color.setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
    if (mode == VulkanBlend::Modulate2x)
        color.setBlendEnable(true).setSrcColorBlendFactor(vk::BlendFactor::eDstColor)
             .setDstColorBlendFactor(vk::BlendFactor::eSrcColor)
             .setSrcAlphaBlendFactor(vk::BlendFactor::eZero).setDstAlphaBlendFactor(vk::BlendFactor::eOne);
    else if (mode != VulkanBlend::Opaque)
        color.setBlendEnable(true)
             .setSrcColorBlendFactor(mode == VulkanBlend::Premultiplied ? vk::BlendFactor::eOne : vk::BlendFactor::eSrcAlpha)
             .setDstColorBlendFactor(mode == VulkanBlend::Additive ? vk::BlendFactor::eOne : vk::BlendFactor::eOneMinusSrcAlpha)
             .setSrcAlphaBlendFactor(vk::BlendFactor::eOne).setDstAlphaBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha);
    vk::PipelineColorBlendStateCreateInfo blend;
    if (!depthOnly) blend.setAttachments(color);

    vk::GraphicsPipelineCreateInfo pipeline;
    pipeline.setStages(stages).setPVertexInputState(&input).setPInputAssemblyState(&assembly)
        .setPViewportState(&view).setPRasterizationState(&raster).setPMultisampleState(&samples)
        .setPDepthStencilState(&depthState).setPDynamicState(&dynamic)
        .setPColorBlendState(&blend).setLayout(layout).setRenderPass(pass);
    return device.createGraphicsPipeline(nullptr, pipeline);
}

raii::DeviceMemory Allocate(const raii::Device &device, const raii::PhysicalDevice &gpu,
                            vk::MemoryRequirements req, vk::MemoryPropertyFlags flags)
{
    const auto properties = gpu.getMemoryProperties();
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i)
    {
        if ((req.memoryTypeBits & (1u << i)) &&
            (properties.memoryTypes[i].propertyFlags & flags) == flags)
            return device.allocateMemory({req.size, i});
    }
    throw std::runtime_error("No compatible Vulkan memory type");
}

// One persistently mapped pair per display. Only rewrite or replace after the
// previous submission's fence signals. Coherent memory requires no explicit flush.
struct HostBuffer
{
    raii::DeviceMemory memory{nullptr};
    raii::Buffer buffer{nullptr};
    vk::DeviceSize capacity;
    void *mapped;

    HostBuffer(const raii::Device &device, const raii::PhysicalDevice &gpu,
               vk::BufferUsageFlags usage, vk::DeviceSize size) : capacity(size)
    {
        buffer = device.createBuffer({{}, size, usage});
        memory = Allocate(device, gpu, buffer.getMemoryRequirements(),
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
        buffer.bindMemory(*memory, 0);
        mapped = memory.mapMemory(0, size);
    }

    ~HostBuffer() { memory.unmapMemory(); }
};

#include "vulkantextures.h"
#include "vulkanshadows.h"

// Resources are destroyed in reverse order after the device has gone idle.
struct BackBuffers
{
    vk::Extent2D extent;
    raii::SwapchainKHR swapchain{nullptr};
    raii::RenderPass pass{nullptr};
    vk::Format depthFormat = vk::Format::eUndefined;
    TextureCache textures;
    raii::PipelineLayout layout{nullptr};
    raii::RenderPass readPass{nullptr}, atlasPass{nullptr}, resumePass{nullptr};
    std::vector<vk::Image> swapImages;
    bool canCopy = false;
    static constexpr size_t pipelineCount = std::size(topologies) * size_t(VulkanDepth::Count) * size_t(VulkanBlend::Count);
    std::vector<raii::Pipeline> pipelines;
    ShadowMaps shadows;
    raii::DeviceMemory depthMemory{nullptr};
    raii::Image depthImage{nullptr};
    raii::ImageView depthView{nullptr};
    std::vector<raii::ImageView> views;
    std::vector<raii::Framebuffer> frames;
    std::vector<raii::Semaphore> rendered;

    BackBuffers(const raii::Device &device, const raii::PhysicalDevice &gpu,
                vk::SurfaceKHR surface, const vk::SurfaceCapabilitiesKHR &caps, vk::Extent2D size)
        : extent(size), textures(device, gpu)
    {
        const vk::Format format = vk::Format::eB8G8R8A8Unorm;
        const auto formats = gpu.getSurfaceFormatsKHR(surface);
        const auto supported = std::find_if(formats.begin(), formats.end(), [=](auto f) {
            return (f.format == format || f.format == vk::Format::eUndefined)
                && f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;
        });
        if (supported == formats.end())
            throw std::runtime_error("BGRA8 swapchain unsupported");

        uint32_t count = caps.minImageCount + 1;
        if (caps.maxImageCount)
            count = std::min(count, caps.maxImageCount);
        auto usage = vk::ImageUsageFlags(vk::ImageUsageFlagBits::eColorAttachment);
        canCopy = bool(caps.supportedUsageFlags & vk::ImageUsageFlagBits::eTransferSrc);
        if (canCopy) usage |= vk::ImageUsageFlagBits::eTransferSrc;
        vk::SwapchainCreateInfoKHR info;
        info.setSurface(surface).setMinImageCount(count).setImageFormat(format)
            .setImageColorSpace(supported->colorSpace).setImageExtent(extent).setImageArrayLayers(1)
            .setImageUsage(usage).setPreTransform(caps.currentTransform)
            .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
            .setPresentMode(vk::PresentModeKHR::eFifo).setClipped(true);
        swapchain = device.createSwapchainKHR(info);

        // Only one submission is in flight. Prepare waits for its fence before
        // either the onscreen or readback pass can reuse this depth image.
        for (auto candidate : {vk::Format::eD32Sfloat, vk::Format::eD16Unorm})
        {
            const auto required = vk::FormatFeatureFlagBits::eDepthStencilAttachment |
                                  vk::FormatFeatureFlagBits::eSampledImage;
            if ((gpu.getFormatProperties(candidate).optimalTilingFeatures & required) == required)
            {
                depthFormat = candidate;
                break;
            }
        }
        if (depthFormat == vk::Format::eUndefined)
            throw std::runtime_error("No supported Vulkan depth format");
        depthImage = device.createImage({{}, vk::ImageType::e2D, depthFormat, {size.width, size.height, 1},
            1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
            vk::ImageUsageFlagBits::eDepthStencilAttachment});
        depthMemory = Allocate(device, gpu, depthImage.getMemoryRequirements(),
                               vk::MemoryPropertyFlagBits::eDeviceLocal);
        depthImage.bindMemory(*depthMemory, 0);
        vk::ImageSubresourceRange depthRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1);
        depthView = device.createImageView({{}, *depthImage, vk::ImageViewType::e2D, depthFormat, {}, depthRange});

        vk::AttachmentDescription attachments[2];
        attachments[0].setFormat(format).setSamples(vk::SampleCountFlagBits::e1)
            .setLoadOp(vk::AttachmentLoadOp::eClear).setStoreOp(vk::AttachmentStoreOp::eStore)
            .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
            .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
            .setFinalLayout(vk::ImageLayout::ePresentSrcKHR);
        attachments[1] = attachments[0];
        attachments[1].setFormat(depthFormat).setStoreOp(vk::AttachmentStoreOp::eDontCare)
            .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);
        vk::AttachmentReference ref(0, vk::ImageLayout::eColorAttachmentOptimal);
        vk::AttachmentReference depthRef(1, vk::ImageLayout::eDepthStencilAttachmentOptimal);
        vk::SubpassDescription subpass;
        subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics).setColorAttachments(ref)
            .setPDepthStencilAttachment(&depthRef);
        const auto stages = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                            vk::PipelineStageFlagBits::eEarlyFragmentTests |
                            vk::PipelineStageFlagBits::eLateFragmentTests;
        vk::SubpassDependency dependency(VK_SUBPASS_EXTERNAL, 0, stages, stages, {},
            vk::AccessFlagBits::eColorAttachmentRead | vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eDepthStencilAttachmentWrite |
            vk::AccessFlagBits::eDepthStencilAttachmentRead);
        vk::RenderPassCreateInfo renderInfo;
        renderInfo.setAttachments(attachments).setSubpasses(subpass).setDependencies(dependency);
        pass = device.createRenderPass(renderInfo);
        attachments[0].setFinalLayout(vk::ImageLayout::eColorAttachmentOptimal);
        // Refraction reads the depth of the submerged scene to estimate water thickness.
        attachments[1].setStoreOp(vk::AttachmentStoreOp::eStore);
        readPass = device.createRenderPass(renderInfo);
        attachments[0].setLoadOp(vk::AttachmentLoadOp::eLoad)
            .setInitialLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
        atlasPass = device.createRenderPass(renderInfo);
        attachments[0].setInitialLayout(vk::ImageLayout::eColorAttachmentOptimal);
        attachments[1].setLoadOp(vk::AttachmentLoadOp::eLoad)
            .setInitialLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);
        resumePass = device.createRenderPass(renderInfo);
        vk::PushConstantRange constants(vk::ShaderStageFlagBits::eVertex, 0, sizeof(VulkanConstants));
        layout = device.createPipelineLayout(vk::PipelineLayoutCreateInfo()
            .setSetLayouts(*textures.layout).setPushConstantRanges(constants));
        for (auto topology : topologies)
            for (int i = 0; i < int(VulkanDepth::Count); ++i)
                for (int j = 0; j < int(VulkanBlend::Count); ++j)
                    pipelines.push_back(CreatePipeline(device, *layout, *pass, topology, VulkanDepth(i), VulkanBlend(j)));

        // Reserve both winding variants. Only compile combinations actually
        // used by one-sided studio materials, including in the water views.
        while (pipelines.size() < 3 * pipelineCount) pipelines.emplace_back(nullptr);

        swapImages = swapchain.getImages();
        for (auto image : swapImages)
        {
            vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
            views.push_back(device.createImageView({{}, image, vk::ImageViewType::e2D, format, {}, range}));
            vk::ImageView targets[] = {*views.back(), *depthView};
            frames.push_back(device.createFramebuffer(
                {{}, *pass, 2, targets, extent.width, extent.height, 1}));
            // Presentation may still be waiting on this semaphore after the submit fence signals.
            rendered.push_back(device.createSemaphore({}));
        }
    }
};

struct Display
{
    HWND window;
    const raii::PhysicalDevice &gpu;
    raii::SurfaceKHR surface{nullptr};
    raii::Device device{nullptr};
    raii::Queue queue{nullptr};
    raii::CommandPool pool{nullptr};
    raii::CommandBuffer commands{nullptr};
    raii::Semaphore acquired{nullptr};
    raii::Fence done{nullptr};
    std::unique_ptr<HostBuffer> vertexBuffer, indexBuffer;
    std::unique_ptr<BackBuffers> buffers;
    vk::Extent2D windowSize{};
    bool dirty = true;

    Display(const raii::Instance &instance, const raii::PhysicalDevice &adapter, HWND hwnd)
        : window(hwnd), gpu(adapter)
    {
        surface = instance.createWin32SurfaceKHR({{}, GetModuleHandleW(nullptr), window});
        auto families = gpu.getQueueFamilyProperties();
        uint32_t family = 0;
        for (; family < families.size(); ++family)
            if ((families[family].queueFlags & vk::QueueFlagBits::eGraphics)
                && gpu.getSurfaceSupportKHR(family, *surface))
                break;
        if (family == families.size())
            throw std::runtime_error("No graphics queue with Win32 presentation support");

        const float priority = 1;
        vk::DeviceQueueCreateInfo queueInfo({}, family, 1, &priority);
        const char *extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        vk::PhysicalDeviceFeatures enabled;
        const auto features = gpu.getFeatures();
        enabled.textureCompressionBC = features.textureCompressionBC;
        enabled.samplerAnisotropy = features.samplerAnisotropy;
        device = gpu.createDevice(vk::DeviceCreateInfo().setPEnabledFeatures(&enabled).setQueueCreateInfos(queueInfo)
            .setPEnabledExtensionNames(extensions));
        queue = device.getQueue(family, 0);
        pool = device.createCommandPool({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
        auto list = device.allocateCommandBuffers({*pool, vk::CommandBufferLevel::ePrimary, 1});
        commands = std::move(list.front());
        acquired = device.createSemaphore({});
        done = device.createFence({vk::FenceCreateFlagBits::eSignaled});
        Resize();
    }

    ~Display()
    {
        // Shutdown can also follow device loss; no exceptions may leave the destructor.
        device.getDispatcher()->vkDeviceWaitIdle(static_cast<VkDevice>(*device));
    }

    bool Resize()
    {
        RECT client;
        if (!GetClientRect(window, &client))
            throw std::runtime_error("Invalid render window");
        vk::Extent2D size(client.right, client.bottom);
        if (!size.width || !size.height || IsIconic(window))
            return false;
        if (!dirty && windowSize == size)
            return true;

        const auto caps = gpu.getSurfaceCapabilitiesKHR(*surface);
        auto extent = caps.currentExtent;
        if (extent.width == UINT32_MAX)
        {
            extent.width = std::clamp(size.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(size.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (!extent.width || !extent.height)
            return false;
        device.waitIdle();
        buffers.reset();
        buffers = std::make_unique<BackBuffers>(device, gpu, *surface, caps, extent);
        windowSize = size;
        dirty = false;
        return true;
    }

    template<class T>
    void Upload(std::unique_ptr<HostBuffer> &buffer, vk::BufferUsageFlags usage,
                const std::vector<T> &data)
    {
        const size_t size = data.size() * sizeof(T);
        if (!size) return;
        if (!buffer || size > buffer->capacity)
        {
            vk::DeviceSize capacity = 4096;
            while (capacity < size) capacity *= 2;
            buffer = std::make_unique<HostBuffer>(device, gpu, usage, capacity);
        }
        memcpy(buffer->mapped, data.data(), size);
    }

    void Prepare(const VulkanFrame &frame)
    {
        if (device.waitForFences(*done, true, UINT64_MAX) != vk::Result::eSuccess)
            throw std::runtime_error("Frame fence timeout");
        commands.reset();
        Upload(vertexBuffer, vk::BufferUsageFlagBits::eVertexBuffer, frame.vertices);
        Upload(indexBuffer, vk::BufferUsageFlagBits::eIndexBuffer, frame.indices);
    }

    void Record(const std::array<float, 4> &color, const VulkanFrame &frame,
                vk::RenderPass pass, vk::Framebuffer target, vk::Image output)
    {
        commands.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
        auto &cache = buffers->textures;
        auto &shadows = buffers->shadows;
        const bool depthMaps = frame.shadows.control[0] > 0 && frame.shadows.control[1] > 0;
        if (depthMaps && !*shadows.pass)
            shadows.Create(device, gpu, buffers->depthFormat, *buffers->layout);
        cache.Record(commands, frame, *buffers->readPass, buffers->depthFormat,
                     depthMaps ? *shadows.view : vk::ImageView{});
        if (depthMaps && !frame.indices.empty())
            shadows.Record(commands, frame, cache, *buffers->layout, *vertexBuffer->buffer, *indexBuffer->buffer);
        auto renderTarget = [&](VulkanTexture *texture) {
            auto &image = cache.images.at(texture);
            const bool preserve = texture->shadowAtlas && image.initialized;
            const auto clear = texture->shadowAtlas ? std::array<float, 4>{1, 1, 1, 0} : color;
            RenderView(clear, frame, preserve ? *buffers->atlasPass : *buffers->readPass, *image.framebuffer,
                       {texture->width, texture->height}, texture, *image.image);
            image.initialized = true;
            vk::ImageMemoryBarrier barrier(vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eShaderRead,
                vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *image.image,
                {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
            vk::ImageMemoryBarrier depthBarrier(vk::AccessFlagBits::eDepthStencilAttachmentWrite,
                vk::AccessFlagBits::eShaderRead, vk::ImageLayout::eDepthStencilAttachmentOptimal,
                vk::ImageLayout::eShaderReadOnlyOptimal, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                *image.depth, {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});
            vk::ImageMemoryBarrier ready[] = {barrier, depthBarrier};
            commands.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput |
                vk::PipelineStageFlagBits::eEarlyFragmentTests | vk::PipelineStageFlagBits::eLateFragmentTests,
                vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {}, ready);
        };
        for (auto *t : cache.targets) if (t->shadowAtlas) renderTarget(t);
        for (auto *t : cache.targets)
            if (!t->shadowAtlas && t != frame.scene.get() && !t->postTarget)
                renderTarget(t);
        if (frame.composite != SIZE_MAX) renderTarget(frame.scene.get());
        if (frame.postBegin != SIZE_MAX)
        {
            renderTarget(frame.postScene.get());
            if (frame.occlusion) renderTarget(frame.occlusion.get());
            for (const auto &level : frame.bloom) if (level) renderTarget(level.get());
        }
        const bool presentCopy = pass == *buffers->pass && buffers->canCopy && !cache.copies.empty();
        RenderView(color, frame, presentCopy ? *buffers->readPass : pass, target, buffers->extent, nullptr, output);
        if (presentCopy)
        {
            vk::ImageMemoryBarrier ready(vk::AccessFlagBits::eColorAttachmentWrite, {},
                vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
                VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, output, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
            commands.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput,
                                     vk::PipelineStageFlagBits::eBottomOfPipe, {}, {}, {}, ready);
        }
    }

    // StretchRect with D3DTEXF_NONE covers the entire current target. The
    // framebuffer is resized to the destination texture, independent of viewport.
    void CopyScene(vk::Image src, vk::Extent2D extent, VulkanTexture &texture)
    {
        const auto dst = *buffers->textures.images.at(&texture).image;
        using A = vk::AccessFlagBits;
        using L = vk::ImageLayout;
        using S = vk::PipelineStageFlagBits;
        const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
        vk::ImageMemoryBarrier barriers[] = {
            {A::eColorAttachmentWrite, A::eTransferRead, L::eColorAttachmentOptimal, L::eTransferSrcOptimal,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, src, range},
            {A::eShaderRead | A::eTransferWrite, A::eTransferWrite, L::eUndefined, L::eTransferDstOptimal,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, dst, range}
        };
        commands.pipelineBarrier(S::eColorAttachmentOutput | S::eFragmentShader | S::eTransfer,
                                 S::eTransfer, {}, {}, {}, barriers);
        vk::ImageBlit blit;
        blit.srcSubresource = blit.dstSubresource = vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
        blit.srcOffsets[1] = vk::Offset3D(int(extent.width), int(extent.height), 1);
        blit.dstOffsets[1] = vk::Offset3D(int(texture.width), int(texture.height), 1);
        commands.blitImage(src, L::eTransferSrcOptimal, dst, L::eTransferDstOptimal, blit, vk::Filter::eNearest);
        barriers[0].setOldLayout(L::eTransferSrcOptimal).setNewLayout(L::eColorAttachmentOptimal)
            .setSrcAccessMask(A::eTransferRead).setDstAccessMask(A::eColorAttachmentRead | A::eColorAttachmentWrite);
        barriers[1].setOldLayout(L::eTransferDstOptimal).setNewLayout(L::eShaderReadOnlyOptimal)
            .setSrcAccessMask(A::eTransferWrite).setDstAccessMask(A::eShaderRead);
        vk::MemoryBarrier depth(A::eDepthStencilAttachmentWrite, A::eDepthStencilAttachmentRead | A::eDepthStencilAttachmentWrite);
        const auto tests = S::eEarlyFragmentTests | S::eLateFragmentTests;
        commands.pipelineBarrier(S::eTransfer | tests, S::eColorAttachmentOutput | S::eFragmentShader | tests,
                                 {}, depth, {}, barriers);
    }

    void RenderView(const std::array<float, 4> &color, const VulkanFrame &frame, vk::RenderPass pass,
                    vk::Framebuffer target, vk::Extent2D extent, const VulkanTexture *texture, vk::Image output)
    {
        vk::ClearValue clears[] = {vk::ClearColorValue(color), vk::ClearDepthStencilValue(1.f, 0)};
        commands.beginRenderPass({pass, target, {{}, extent}, 2, clears},
                                 vk::SubpassContents::eInline);
        if (!frame.indices.empty())
        {
            const vk::DeviceSize offset = 0;
            commands.bindVertexBuffers(0, *vertexBuffer->buffer, offset);
            commands.bindIndexBuffer(*indexBuffer->buffer, 0, vk::IndexType::eUint16);
        }

        std::unordered_set<VulkanTexture *> captured;
        const auto &copies = buffers->textures.copies;
        size_t bound = SIZE_MAX;
        const int width = int(extent.width), height = int(extent.height);
        for (uint32_t i = 0; i < frame.draws.size(); ++i)
        {
            const auto &draw = frame.draws[i];
            const auto &s = draw.state;
            const auto *destination = s.target.get();
            if (!destination)
            {
                if (frame.composite != SIZE_MAX && i < frame.composite) destination = frame.scene.get();
                else if (frame.postBegin != SIZE_MAX && i < frame.postBegin) destination = frame.postScene.get();
                else if (s.surface.flags[3] == OcclusionPass) destination = frame.occlusion.get();
                else if (s.surface.flags[3] >= BloomExtractPass && s.surface.flags[3] <= BloomVerticalPass)
                    destination = frame.bloom[s.surface.flags[3] - BloomExtractPass].get();
            }
            if (destination != texture) continue;
            if (draw.copyTo)
            {
                if (pass == *buffers->pass || !copies.count(draw.copyTo.get())) continue;
                commands.endRenderPass();
                CopyScene(output, extent, *draw.copyTo);
                captured.insert(draw.copyTo.get());
                commands.beginRenderPass({*buffers->resumePass, target, {{}, extent}}, vk::SubpassContents::eInline);
                continue;
            }
            // Never sample an unwritten attachment, including on surfaces that
            // cannot be transfer sources or when the client disables copying.
            if (s.refract && !captured.count(s.textures[Base].get())) continue;
            if (draw.indexCount && !copies.empty() && std::any_of(s.textures.begin(), s.textures.end(), [&](const auto &tex) {
                return copies.count(tex.get()) && !captured.count(tex.get());
            })) continue;
            if (s.width <= 0 || s.height <= 0) continue;
            const int left = std::max(s.x, 0), top = std::max(s.y, 0);
            const int right = int(std::min<int64_t>(width, int64_t(s.x) + s.width));
            const int bottom = int(std::min<int64_t>(height, int64_t(s.y) + s.height));
            if (right <= left || bottom <= top) continue;
            vk::Rect2D rect({left, top}, {uint32_t(right - left), uint32_t(bottom - top)});
            if (draw.clearColor || draw.clearDepth)
            {
                vk::ClearRect region(rect, 0, 1);
                if (draw.clearColor)
                {
                    vk::ClearAttachment clear(vk::ImageAspectFlagBits::eColor, 0, vk::ClearColorValue(draw.clearValue));
                    commands.clearAttachments(clear, region);
                }
                if (draw.clearDepth)
                {
                    vk::ClearAttachment clear(vk::ImageAspectFlagBits::eDepth, 0, vk::ClearDepthStencilValue(1.f, 0));
                    commands.clearAttachments(clear, region);
                }
                continue;
            }

            const size_t variant = s.cullModel ? (s.reverseCull ? 2 : 1) : 0;
            const size_t pipeline = variant * BackBuffers::pipelineCount +
                (size_t(draw.primitive) * size_t(VulkanDepth::Count) + size_t(s.depth))
                * size_t(VulkanBlend::Count) + size_t(s.blend);
            if (pipeline != bound)
            {
                auto &handle = buffers->pipelines[pipeline];
                if (!*handle)
                    handle = CreatePipeline(device, *buffers->layout, *buffers->pass, topologies[size_t(draw.primitive)],
                        s.depth, s.blend, false, s.reverseCull ? vk::CullModeFlagBits::eFront : vk::CullModeFlagBits::eBack);
                bound = pipeline;
                commands.bindPipeline(vk::PipelineBindPoint::eGraphics, *handle);
            }
            // D3D9 samples at integer pixel centers. Vulkan samples at n + 0.5.
            const float center = s.perspective ? 0.5f : 0.f;
            vk::Viewport viewport(s.x + center, s.y + center, float(s.width), float(s.height), s.minDepth, s.maxDepth);
            commands.setDepthBias(0.f, 0.f, s.surface.raster[1]);
            commands.setViewport(0, viewport);
            commands.setScissor(0, rect);
            auto set = buffers->textures.Get(s);
            commands.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *buffers->layout, 0, set, {});
            commands.pushConstants(*buffers->layout, vk::ShaderStageFlagBits::eVertex,
                                   0, sizeof(VulkanConstants), &s.constants);
            commands.drawIndexed(draw.indexCount, 1, draw.firstIndex, draw.baseVertex, i);
        }
        commands.endRenderPass();
    }

    // Render the pending draws to a compatible target on demand. This does not
    // consume a swapchain image, advance the frame, or stall normal presentation.
    void ReadPixels(const std::array<float, 4> &color, const VulkanFrame &frame,
                    int x, int y, int width, int height, unsigned char *bgra)
    {
        if (!Resize()) return;
        const auto size = buffers->extent;
        if (width <= 0 || height <= 0 || x < 0 || y < 0 ||
            x > int(size.width) - width || y > int(size.height) - height)
            throw std::runtime_error("Invalid readback rectangle");
        Prepare(frame);
        const auto format = vk::Format::eB8G8R8A8Unorm;
        raii::DeviceMemory memory{nullptr};
        auto image = device.createImage({{}, vk::ImageType::e2D, format, {size.width, size.height, 1},
            1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
            vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc});
        memory = Allocate(device, gpu, image.getMemoryRequirements(), vk::MemoryPropertyFlagBits::eDeviceLocal);
        image.bindMemory(*memory, 0);
        vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
        auto view = device.createImageView({{}, *image, vk::ImageViewType::e2D, format, {}, range});
        auto pass = *buffers->readPass;
        vk::ImageView targets[] = {*view, *buffers->depthView};
        auto target = device.createFramebuffer({{}, pass, 2, targets, size.width, size.height, 1});
        const vk::DeviceSize bytes = vk::DeviceSize(width) * height * 4;
        if (bytes > SIZE_MAX) throw std::runtime_error("Readback too large");
        HostBuffer result(device, gpu, vk::BufferUsageFlagBits::eTransferDst, bytes);
        Record(color, frame, pass, *target, *image);
        vk::ImageMemoryBarrier toCopy(vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eTransferRead,
            vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::eTransferSrcOptimal,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, *image, range);
        commands.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput,
            vk::PipelineStageFlagBits::eTransfer, {}, {}, {}, toCopy);
        vk::BufferImageCopy copy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1},
            {x, y, 0}, {uint32_t(width), uint32_t(height), 1});
        commands.copyImageToBuffer(*image, vk::ImageLayout::eTransferSrcOptimal, *result.buffer, copy);
        vk::MemoryBarrier toHost(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eHostRead);
        commands.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eHost,
            {}, toHost, {}, {});
        commands.end();
        queue.submit(vk::SubmitInfo().setCommandBuffers(*commands), nullptr);
        queue.waitIdle();
        memcpy(bgra, result.mapped, size_t(bytes));
    }

    void Present(const std::array<float, 4> &color, const VulkanFrame &frame)
    {
        if (!Resize()) return;
        Prepare(frame);
        auto &b = *buffers;
        try
        {
            const auto next = b.swapchain.acquireNextImage(UINT64_MAX, *acquired, nullptr);
            if (next.result != vk::Result::eSuccess && next.result != vk::Result::eSuboptimalKHR)
                return;
            const auto index = next.value;
            Record(color, frame, *b.pass, *b.frames[index], b.swapImages[index]);
            commands.end();

            vk::PipelineStageFlags stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
            vk::SubmitInfo submit;
            submit.setWaitSemaphores(*acquired).setWaitDstStageMask(stage)
                .setCommandBuffers(*commands).setSignalSemaphores(*b.rendered[index]);
            device.resetFences(*done);
            queue.submit(submit, *done);
            const auto result = queue.presentKHR(vk::PresentInfoKHR().setWaitSemaphores(*b.rendered[index])
                .setSwapchains(*b.swapchain).setImageIndices(index));
            dirty = result == vk::Result::eSuboptimalKHR || next.result == vk::Result::eSuboptimalKHR;
        }
        catch (const vk::OutOfDateKHRError &)
        {
            dirty = true;
        }
    }
};
}

struct FrameRenderer::Impl
{
    Loader loader;
    raii::Context context{loader.Entry()};
    raii::Instance instance{nullptr};
    std::vector<raii::PhysicalDevice> devices;
    std::vector<Adapter> adapters;
    int selected;
    std::unique_ptr<Display> display;

    explicit Impl(int adapter) : selected(adapter)
    {
        const char *extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        vk::ApplicationInfo app("Source", 1, "Source", 1, VK_API_VERSION_1_0);
        instance = context.createInstance(vk::InstanceCreateInfo().setPApplicationInfo(&app)
            .setPEnabledExtensionNames(extensions));
        devices = instance.enumeratePhysicalDevices();
        for (const auto &gpu : devices)
        {
            auto props = gpu.getProperties();
            const auto features = gpu.getFeatures();
            Adapter info = {{}, props.vendorID, props.deviceID, props.driverVersion,
                            features.textureCompressionBC != 0,
                            features.samplerAnisotropy ? int(props.limits.maxSamplerAnisotropy) : 1, 0};
            const auto memory = gpu.getMemoryProperties();
            vk::DeviceSize bytes = 0;
            for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
            {
                if (memory.memoryHeaps[i].flags & vk::MemoryHeapFlagBits::eDeviceLocal)
                    bytes += memory.memoryHeaps[i].size;
            }
            info.videoMemoryBytes = int(std::min<vk::DeviceSize>(bytes, INT_MAX));
            strcpy_s(info.name, props.deviceName.data());
            adapters.push_back(info);
        }
        if (devices.empty())
            throw std::runtime_error("No Win32 Vulkan devices");
        if (selected < 0 || size_t(selected) >= devices.size())
            throw std::runtime_error("Invalid Vulkan -adapter index");
    }
};

FrameRenderer::FrameRenderer(int adapter) : impl(std::make_unique<Impl>(adapter)) {}
FrameRenderer::~FrameRenderer() = default;
int FrameRenderer::AdapterCount() const { return int(impl->adapters.size()); }
int FrameRenderer::SelectedAdapter() const { return impl->selected; }
const FrameRenderer::Adapter &FrameRenderer::AdapterInfo(int index) const { return impl->adapters[index]; }

void FrameRenderer::SetWindow(void *window)
{
    impl->display.reset();
    if (!window)
        return;
    impl->display = std::make_unique<Display>(impl->instance, impl->devices[impl->selected], HWND(window));
}

void FrameRenderer::Dimensions(int &width, int &height) const
{
    const auto &display = impl->display;
    const auto extent = display && display->buffers ? display->buffers->extent : vk::Extent2D{};
    width = extent.width;
    height = extent.height;
}

void FrameRenderer::Present(const std::array<float, 4> &clearColor, const VulkanFrame &frame)
{
    impl->display->Present(clearColor, frame);
}

void FrameRenderer::ReadPixels(const std::array<float, 4> &clearColor, const VulkanFrame &frame,
                                int x, int y, int width, int height, unsigned char *bgra)
{
    impl->display->ReadPixels(clearColor, frame, x, y, width, height, bgra);
}
