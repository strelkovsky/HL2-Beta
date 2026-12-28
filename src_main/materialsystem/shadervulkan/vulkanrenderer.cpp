#include "vulkanrenderer.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define VK_USE_PLATFORM_WIN32_KHR
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0
#include <windows.h>
#include <vulkan/vulkan_raii.hpp>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace
{
namespace raii = vk::raii;

const uint32_t vertexCode[] =
#include "mesh.vert.inc"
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

raii::Pipeline CreatePipeline(const raii::Device &device, vk::PipelineLayout layout,
                              vk::RenderPass pass, vk::Extent2D extent, vk::PrimitiveTopology topology)
{
    auto vert = device.createShaderModule({{}, sizeof(vertexCode), vertexCode});
    auto frag = device.createShaderModule({{}, sizeof(fragmentCode), fragmentCode});
    vk::PipelineShaderStageCreateInfo stages[] = {
        {{}, vk::ShaderStageFlagBits::eVertex, *vert, "main"},
        {{}, vk::ShaderStageFlagBits::eFragment, *frag, "main"}
    };
    vk::VertexInputBindingDescription binding(0, sizeof(VulkanVertex), vk::VertexInputRate::eVertex);
    vk::VertexInputAttributeDescription attributes[] = {
        {0, 0, vk::Format::eR32G32B32Sfloat, offsetof(VulkanVertex, position)},
        {1, 0, vk::Format::eB8G8R8A8Unorm, offsetof(VulkanVertex, bgra)}
    };
    vk::PipelineVertexInputStateCreateInfo input({}, 1, &binding, 2, attributes);
    vk::PipelineInputAssemblyStateCreateInfo assembly({}, topology);
    vk::Viewport viewport(0, 0, float(extent.width), float(extent.height), 0, 1);
    vk::Rect2D scissor({}, extent);
    vk::PipelineViewportStateCreateInfo view({}, 1, &viewport, 1, &scissor);
    vk::PipelineRasterizationStateCreateInfo raster;
    raster.setLineWidth(1.0f);
    vk::PipelineMultisampleStateCreateInfo samples;
    vk::PipelineColorBlendAttachmentState color;
    color.setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
    vk::PipelineColorBlendStateCreateInfo blend;
    blend.setAttachments(color);

    vk::GraphicsPipelineCreateInfo pipeline;
    pipeline.setStages(stages).setPVertexInputState(&input).setPInputAssemblyState(&assembly)
        .setPViewportState(&view).setPRasterizationState(&raster).setPMultisampleState(&samples)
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

// Resources are destroyed in reverse order after the device has gone idle.
struct BackBuffers
{
    vk::Extent2D extent;
    raii::SwapchainKHR swapchain{nullptr};
    raii::RenderPass pass{nullptr};
    raii::PipelineLayout layout{nullptr};
    raii::RenderPass readPass{nullptr};
    std::vector<raii::Pipeline> pipelines;
    std::vector<raii::ImageView> views;
    std::vector<raii::Framebuffer> frames;
    std::vector<raii::Semaphore> rendered;

    BackBuffers(const raii::Device &device, const raii::PhysicalDevice &gpu,
                vk::SurfaceKHR surface, const vk::SurfaceCapabilitiesKHR &caps, vk::Extent2D size)
        : extent(size)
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
        vk::SwapchainCreateInfoKHR info;
        info.setSurface(surface).setMinImageCount(count).setImageFormat(format)
            .setImageColorSpace(supported->colorSpace).setImageExtent(extent).setImageArrayLayers(1)
            .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment).setPreTransform(caps.currentTransform)
            .setCompositeAlpha(vk::CompositeAlphaFlagBitsKHR::eOpaque)
            .setPresentMode(vk::PresentModeKHR::eFifo).setClipped(true);
        swapchain = device.createSwapchainKHR(info);

        vk::AttachmentDescription attachment;
        attachment.setFormat(format).setSamples(vk::SampleCountFlagBits::e1)
            .setLoadOp(vk::AttachmentLoadOp::eClear).setStoreOp(vk::AttachmentStoreOp::eStore)
            .setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
            .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
            .setFinalLayout(vk::ImageLayout::ePresentSrcKHR);
        vk::AttachmentReference ref(0, vk::ImageLayout::eColorAttachmentOptimal);
        vk::SubpassDescription subpass;
        subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics).setColorAttachments(ref);
        vk::SubpassDependency dependency(VK_SUBPASS_EXTERNAL, 0,
            vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eColorAttachmentOutput,
            {}, vk::AccessFlagBits::eColorAttachmentWrite);
        pass = device.createRenderPass(vk::RenderPassCreateInfo().setAttachments(attachment)
            .setSubpasses(subpass).setDependencies(dependency));
        layout = device.createPipelineLayout({});
        attachment.setFinalLayout(vk::ImageLayout::eColorAttachmentOptimal);
        readPass = device.createRenderPass(vk::RenderPassCreateInfo().setAttachments(attachment)
            .setSubpasses(subpass).setDependencies(dependency));
        constexpr vk::PrimitiveTopology topologies[] = {
            vk::PrimitiveTopology::ePointList, vk::PrimitiveTopology::eLineList,
            vk::PrimitiveTopology::eTriangleList, vk::PrimitiveTopology::eTriangleStrip
        };
        static_assert(std::size(topologies) == size_t(VulkanPrimitive::Count));
        for (auto topology : topologies)
            pipelines.push_back(CreatePipeline(device, *layout, *pass, extent, topology));

        for (auto image : swapchain.getImages())
        {
            vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
            views.push_back(device.createImageView({{}, image, vk::ImageViewType::e2D, format, {}, range}));
            frames.push_back(device.createFramebuffer(
                {{}, *pass, 1, &*views.back(), extent.width, extent.height, 1}));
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
        device = gpu.createDevice(vk::DeviceCreateInfo().setQueueCreateInfos(queueInfo)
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
                vk::RenderPass pass, vk::Framebuffer target)
    {
        commands.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
        vk::ClearValue clear{vk::ClearColorValue(color)};
        commands.beginRenderPass({pass, target, {{}, buffers->extent}, 1, &clear},
                                 vk::SubpassContents::eInline);
        if (!frame.draws.empty())
        {
            const vk::DeviceSize offset = 0;
            commands.bindVertexBuffers(0, *vertexBuffer->buffer, offset);
            commands.bindIndexBuffer(*indexBuffer->buffer, 0, vk::IndexType::eUint16);
            auto bound = VulkanPrimitive::Count;
            for (const auto &draw : frame.draws)
            {
                if (draw.primitive != bound)
                {
                    bound = draw.primitive;
                    commands.bindPipeline(vk::PipelineBindPoint::eGraphics, *buffers->pipelines[size_t(bound)]);
                }
                commands.drawIndexed(draw.indexCount, 1, draw.firstIndex, draw.baseVertex, 0);
            }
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
        auto target = device.createFramebuffer({{}, pass, 1, &*view, size.width, size.height, 1});
        const vk::DeviceSize bytes = vk::DeviceSize(width) * height * 4;
        if (bytes > SIZE_MAX) throw std::runtime_error("Readback too large");
        HostBuffer result(device, gpu, vk::BufferUsageFlagBits::eTransferDst, bytes);
        Record(color, frame, pass, *target);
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
            Record(color, frame, *b.pass, *b.frames[index]);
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

struct VulkanRenderer::Impl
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
            Adapter info = {{}, props.vendorID, props.deviceID, props.driverVersion};
            strcpy_s(info.name, props.deviceName.data());
            adapters.push_back(info);
        }
        if (devices.empty())
            throw std::runtime_error("No Win32 Vulkan devices");
        if (selected < 0 || size_t(selected) >= devices.size())
            throw std::runtime_error("Invalid Vulkan -adapter index");
    }
};

VulkanRenderer::VulkanRenderer(int adapter) : impl(std::make_unique<Impl>(adapter)) {}
VulkanRenderer::~VulkanRenderer() = default;
int VulkanRenderer::AdapterCount() const { return int(impl->adapters.size()); }
int VulkanRenderer::SelectedAdapter() const { return impl->selected; }
const VulkanRenderer::Adapter &VulkanRenderer::AdapterInfo(int index) const { return impl->adapters[index]; }

void VulkanRenderer::SetWindow(void *window)
{
    impl->display.reset();
    impl->display = std::make_unique<Display>(impl->instance, impl->devices[impl->selected], HWND(window));
}

void VulkanRenderer::Dimensions(int &width, int &height) const
{
    const auto &display = impl->display;
    const auto extent = display && display->buffers ? display->buffers->extent : vk::Extent2D{};
    width = extent.width;
    height = extent.height;
}

void VulkanRenderer::Present(const std::array<float, 4> &clearColor, const VulkanFrame &frame)
{
    impl->display->Present(clearColor, frame);
}

void VulkanRenderer::ReadPixels(const std::array<float, 4> &clearColor, const VulkanFrame &frame,
                                int x, int y, int width, int height, unsigned char *bgra)
{
    impl->display->ReadPixels(clearColor, frame, x, y, width, height, bgra);
}
