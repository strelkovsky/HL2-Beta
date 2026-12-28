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
#include "triangle.vert.inc"
;
const uint32_t fragmentCode[] =
#include "triangle.frag.inc"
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
                              vk::RenderPass pass, vk::Extent2D extent)
{
    auto vert = device.createShaderModule({{}, sizeof(vertexCode), vertexCode});
    auto frag = device.createShaderModule({{}, sizeof(fragmentCode), fragmentCode});
    vk::PipelineShaderStageCreateInfo stages[] = {
        {{}, vk::ShaderStageFlagBits::eVertex, *vert, "main"},
        {{}, vk::ShaderStageFlagBits::eFragment, *frag, "main"}
    };
    vk::PipelineVertexInputStateCreateInfo input;
    vk::PipelineInputAssemblyStateCreateInfo assembly({}, vk::PrimitiveTopology::eTriangleList);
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

// Resources are destroyed in reverse order after the device has gone idle.
struct BackBuffers
{
    vk::Extent2D extent;
    raii::SwapchainKHR swapchain{nullptr};
    raii::RenderPass pass{nullptr};
    raii::PipelineLayout layout{nullptr};
    raii::Pipeline pipeline{nullptr};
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
        pipeline = CreatePipeline(device, *layout, *pass, extent);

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

    void Present(const std::array<float, 4> &color)
    {
        if (!Resize())
            return;
        // One frame in flight until we have per-frame dynamic mesh storage.
        if (device.waitForFences(*done, true, UINT64_MAX) != vk::Result::eSuccess)
            throw std::runtime_error("Frame fence timeout");
        auto &b = *buffers;
        try
        {
            const auto next = b.swapchain.acquireNextImage(UINT64_MAX, *acquired, nullptr);
            if (next.result != vk::Result::eSuccess && next.result != vk::Result::eSuboptimalKHR)
                return;
            const auto index = next.value;
            commands.reset();
            commands.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
            vk::ClearValue clear{vk::ClearColorValue(color)};
            commands.beginRenderPass({*b.pass, *b.frames[index], {{}, b.extent}, 1, &clear},
                                     vk::SubpassContents::eInline);
            commands.bindPipeline(vk::PipelineBindPoint::eGraphics, *b.pipeline);
            commands.draw(3, 1, 0, 0);
            commands.endRenderPass();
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

void VulkanRenderer::Present(const std::array<float, 4> &clearColor)
{
    impl->display->Present(clearColor);
}
