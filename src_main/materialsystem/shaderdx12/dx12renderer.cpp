#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include "vulkanrenderer.h"
#include "shadowcaster.h"

namespace
{
using Microsoft::WRL::ComPtr;

void Check(HRESULT hr, const char *what)
{
    if (SUCCEEDED(hr)) return;
    char text[256];
    sprintf_s(text, "%s failed (0x%08lx)", what, hr);
    throw std::runtime_error(text);
}

#include "dx12pipeline.h"
#include "dx12textures.h"

struct Event
{
    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~Event() { if (handle) CloseHandle(handle); }
};

struct Display
{
    HWND window;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12InfoQueue> validation;
    Event done;
    UINT64 serial = 0;
    UINT width = 0, height = 0;
    Resource buffers[2];
    Image scene;
    Descriptors rtv, dsv;
    PipelineCache pipelines;
    TextureCache cache;
    Upload vertices, indices, surfaces, bones, lights, shadows;

    Display(IDXGIFactory4 *factory, ID3D12Device *gpu, HWND hwnd)
        : window(hwnd), device(gpu), pipelines(gpu)
    {
        if (!done.handle) throw std::runtime_error("Cannot create D3D12 fence event");
        if (GetEnvironmentVariableA("HL2_DX12_DEBUG", nullptr, 0)) device.As(&validation);
        D3D12_COMMAND_QUEUE_DESC q{};
        Check(device->CreateCommandQueue(&q, IID_PPV_ARGS(&queue)), "CreateCommandQueue");
        Check(device->CreateCommandAllocator(q.Type, IID_PPV_ARGS(&allocator)), "CreateCommandAllocator");
        Check(device->CreateCommandList(0, q.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&cmd)), "CreateCommandList");
        Check(cmd->Close(), "Close empty list");
        Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence");
        rtv.Reserve(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1);
        dsv.Reserve(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1);

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Format = ColorFormat;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        ComPtr<IDXGISwapChain1> chain;
        Check(factory->CreateSwapChainForHwnd(queue.Get(), window, &desc, nullptr, nullptr, &chain), "CreateSwapChainForHwnd");
        Check(chain.As(&swap), "IDXGISwapChain3");
        factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
        Resize();
    }

    ~Display()
    {
        try { Wait(); } catch (...) {}
    }

    void Wait()
    {
        if (fence->GetCompletedValue() < serial)
        {
            Check(fence->SetEventOnCompletion(serial, done.handle), "SetEventOnCompletion");
            if (WaitForSingleObject(done.handle, INFINITE) != WAIT_OBJECT_0)
                throw std::runtime_error("D3D12 fence wait failed");
        }
        Check(device->GetDeviceRemovedReason(), "D3D12 device");
    }

    bool Resize()
    {
        RECT client{};
        if (!GetClientRect(window, &client) || IsIconic(window) || client.right <= 0 || client.bottom <= 0)
            return false;
        if (width == UINT(client.right) && height == UINT(client.bottom)) return true;
        Wait();
        for (auto &b : buffers) b.object.Reset();
        Check(swap->ResizeBuffers(2, client.right, client.bottom, ColorFormat, 0), "ResizeBuffers");
        for (UINT i = 0; i < 2; ++i)
            Check(swap->GetBuffer(i, IID_PPV_ARGS(&buffers[i].object)), "GetBuffer");
        width = client.right;
        height = client.bottom;
        scene = {};
        return true;
    }

    // One frame in flight. Descriptor and upload storage is reused only
    // after the previous submission (including any screenshot) has finished.
    void Begin(const VulkanFrame &frame)
    {
        Wait();
        Check(allocator->Reset(), "Reset command allocator");
        Check(cmd->Reset(allocator.Get(), nullptr), "Reset command list");
        auto *gpu = device.Get();
        cache.Prepare(gpu, frame);
        ID3D12DescriptorHeap *heaps[] = {cache.views.heap.Get(), cache.samplers.heap.Get()};
        cmd->SetDescriptorHeaps(2, heaps);
        cmd->SetGraphicsRootSignature(pipelines.root.Get());
        if (frame.indices.empty()) return;
        vertices.Write(gpu, frame.vertices);
        indices.Write(gpu, frame.indices);
        bones.Write(gpu, frame.palettes);
        lights.Write(gpu, frame.lights);
        shadows.Reserve(gpu, sizeof(frame.shadows));
        memcpy(shadows.mapped, &frame.shadows, sizeof(frame.shadows));
        surfaces.Reserve(gpu, frame.draws.size() * sizeof(VulkanSurface));
        for (size_t i = 0; i < frame.draws.size(); ++i)
        {
            const auto surface = FrameSurface(frame, frame.draws[i].state, cache);
            memcpy(surfaces.mapped + i * sizeof(surface), &surface, sizeof(surface));
        }
        cmd->SetGraphicsRootShaderResourceView(Bones, bones.Address());
        cmd->SetGraphicsRootShaderResourceView(Lights, lights.Address());
        cmd->SetGraphicsRootShaderResourceView(Shadows, shadows.Address());
        D3D12_VERTEX_BUFFER_VIEW vb{vertices.Address(), UINT(vertices.capacity), sizeof(VulkanVertex)};
        D3D12_INDEX_BUFFER_VIEW ib{indices.Address(), UINT(indices.capacity), DXGI_FORMAT_R16_UINT};
        cmd->IASetVertexBuffers(0, 1, &vb);
        cmd->IASetIndexBuffer(&ib);
    }

    void Validate()
    {
        if (!validation) return;
        std::string first;
        for (UINT64 i = 0; i < validation->GetNumStoredMessages(); ++i)
        {
            SIZE_T bytes = 0;
            validation->GetMessage(i, nullptr, &bytes);
            std::vector<uint8_t> data(bytes);
            auto *msg = reinterpret_cast<D3D12_MESSAGE *>(data.data());
            if (FAILED(validation->GetMessage(i, msg, &bytes))) continue;
            if (msg->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            {
                fprintf(stderr, "D3D12: %s\n", msg->pDescription);
                if (msg->Severity <= D3D12_MESSAGE_SEVERITY_ERROR && first.empty())
                    first = msg->pDescription;
            }
        }
        validation->ClearStoredMessages();
        if (!first.empty()) throw std::runtime_error(first);
    }

    void Submit(bool present)
    {
        HRESULT hr = cmd->Close();
        Validate();
        Check(hr, "Close command list");
        ID3D12CommandList *lists[] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (present) hr = swap->Present(1, 0);
        Check(queue->Signal(fence.Get(), serial + 1), "Signal");
        ++serial;
        Check(hr, "DXGI Present");
        if (!present) Wait();
        Validate();
    }

    // RTV/DSV handles are consumed by the command list immediately, unlike
    // shader-visible descriptors, which remain unique until the fence.
    void Attach(Image &image, bool depthOnly = false, bool colorOnly = false)
    {
        const auto color = rtv.CPU(0), depth = dsv.CPU(0);
        if (!depthOnly)
        {
            image.color.Transition(cmd.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET);
            D3D12_RENDER_TARGET_VIEW_DESC desc{};
            desc.Format = ColorFormat;
            desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            device->CreateRenderTargetView(image.color.object.Get(), &desc, color);
        }
        if (!colorOnly)
        {
            image.depth.Transition(cmd.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE);
            D3D12_DEPTH_STENCIL_VIEW_DESC desc{};
            desc.Format = DepthFormat;
            desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
            device->CreateDepthStencilView(image.depth.object.Get(), &desc, depth);
        }
        cmd->OMSetRenderTargets(depthOnly ? 0 : 1, depthOnly ? nullptr : &color, FALSE, colorOnly ? nullptr : &depth);
    }

    void Viewport(const D3D12_VIEWPORT &viewport, const D3D12_RECT &rect)
    {
        cmd->RSSetViewports(1, &viewport);
        cmd->RSSetScissorRects(1, &rect);
    }

    void Draw(const VulkanFrame &frame, UINT i, const VulkanFrame::Matrix *projection = nullptr)
    {
        const auto &draw = frame.draws[i];
        const auto &s = draw.state;
        static constexpr D3D_PRIMITIVE_TOPOLOGY types[] = {
            D3D_PRIMITIVE_TOPOLOGY_POINTLIST, D3D_PRIMITIVE_TOPOLOGY_LINELIST,
            D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP
        };
        cmd->SetPipelineState(pipelines.Get(device.Get(), projection ? Pass::Shadow : Pass::Mesh, draw.primitive, s));
        cmd->IASetPrimitiveTopology(types[size_t(draw.primitive)]);
        cache.Bind(device.Get(), cmd.Get(), s, frame.anisotropy);
        auto constants = s.constants;
        if (projection)
        {
            constants.mvp = *projection;
            constants.params[0] = -1;
        }
        cmd->SetGraphicsRoot32BitConstants(Transform, sizeof(constants) / 4, &constants, 0);
        // SV_InstanceID starts at zero. Offset the root SRV to this draw's
        // std430 surface instead of relying on Vulkan firstInstance semantics.
        cmd->SetGraphicsRootShaderResourceView(Surface, surfaces.Address() + i * sizeof(VulkanSurface));
        cmd->DrawIndexedInstanced(draw.indexCount, 1, draw.firstIndex, draw.baseVertex, 0);
    }

    void ShadowPasses(const VulkanFrame &frame)
    {
        if (!cache.useShadow) return;
        Attach(cache.shadow, true);
        cmd->ClearDepthStencilView(dsv.CPU(0), D3D12_CLEAR_FLAG_DEPTH, 1, 0, 0, nullptr);
        const auto casters = CollectShadowCasters(frame);
        const auto &maps = frame.shadows;
        constexpr int tile = VulkanShadowData::Tile;
        for (int i = 0; i < int(maps.control[0]); ++i)
        {
            const int faces = maps.sources[i].params[3] > 0 ? 1 : 6;
            for (int face = 0; face < faces; ++face)
            {
                const int x = tile * face, y = tile * i;
                Viewport({float(x), float(y), float(tile), float(tile), 0, 1}, {x, y, x + tile, y + tile});
                const auto &matrix = maps.projection[i * 6 + face];
                for (const auto &caster : casters)
                    if (caster.Visible(matrix)) Draw(frame, caster.draw, &matrix);
            }
        }
        cache.shadow.depth.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    void CopyScene(Image &src, VulkanTexture *texture)
    {
        auto &dst = cache.images.at(texture);
        Attach(dst, false, true);
        src.color.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        Viewport({0, 0, float(texture->width), float(texture->height), 0, 1},
            {0, 0, LONG(texture->width), LONG(texture->height)});
        cmd->SetPipelineState(pipelines.Get(device.Get(), Pass::Copy, VulkanPrimitive::Triangles, {}));
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        src.View(device.Get(), cache.views.CPU(cache.nextView), false);
        cmd->SetGraphicsRootDescriptorTable(Textures, cache.views.GPU(cache.nextView));
        cache.nextView += ViewCount;
        cmd->DrawInstanced(3, 1, 0, 0);
        Attach(src);
        dst.color.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        dst.depth.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    using Color = std::array<float, 4>;
    void ClearColor(const Image &image, const Color &color, const D3D12_RECT &rect)
    {
        if (image.fastClear == color)
        {
            cmd->ClearRenderTargetView(rtv.CPU(0), color.data(), 1, &rect);
            return;
        }
        // D3D12 has one optimized clear color per resource. Use a scissored
        // solid triangle for other colors without touching existing depth.
        Viewport({float(rect.left), float(rect.top), float(rect.right - rect.left),
            float(rect.bottom - rect.top), 0, 1}, rect);
        cmd->SetPipelineState(pipelines.Get(device.Get(), Pass::Clear, VulkanPrimitive::Triangles, {}));
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetGraphicsRoot32BitConstants(Transform, 4, color.data(), 0);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    void RenderView(const Color &background, const VulkanFrame &frame, VulkanTexture *target)
    {
        auto &output = target ? cache.images.at(target) : scene;
        const int w = target ? target->width : width, h = target ? target->height : height;
        const bool atlas = target && target->shadowAtlas;
        Attach(output);
        if (!atlas || !output.initialized)
        {
            const Color white{1, 1, 1, 0};
            ClearColor(output, atlas ? white : background, {0, 0, w, h});
            cmd->ClearDepthStencilView(dsv.CPU(0), D3D12_CLEAR_FLAG_DEPTH, 1, 0, 0, nullptr);
        }

        std::unordered_set<VulkanTexture *> captured;
        for (UINT i = 0; i < frame.draws.size(); ++i)
        {
            const auto &draw = frame.draws[i];
            const auto &s = draw.state;
            auto *destination = s.target.get();
            if (!destination && frame.composite != SIZE_MAX && i < frame.composite)
                destination = frame.scene.get();
            if (destination != target) continue;
            if (draw.copyTo)
            {
                auto *t = draw.copyTo.get();
                if (cache.copies.count(t))
                {
                    CopyScene(output, t);
                    captured.insert(t);
                }
                continue;
            }
            if (s.refract && !captured.count(s.textures[Base].get())) continue;
            if (!cache.copies.empty() && std::any_of(s.textures.begin(), s.textures.end(), [&](const auto &t) {
                return cache.copies.count(t.get()) && !captured.count(t.get());
            })) continue;
            if (s.width <= 0 || s.height <= 0) continue;
            D3D12_RECT rect{std::max(0, s.x), std::max(0, s.y),
                LONG(std::min<int64_t>(w, int64_t(s.x) + s.width)),
                LONG(std::min<int64_t>(h, int64_t(s.y) + s.height))};
            if (rect.left >= rect.right || rect.top >= rect.bottom) continue;
            if (draw.clearColor) ClearColor(output, draw.clearValue, rect);
            if (draw.clearDepth) cmd->ClearDepthStencilView(dsv.CPU(0), D3D12_CLEAR_FLAG_DEPTH, 1, 0, 1, &rect);
            if (!draw.indexCount) continue;
            const float center = s.perspective ? 0.5f : 0.f;
            Viewport({s.x + center, s.y + center, float(s.width), float(s.height), s.minDepth, s.maxDepth}, rect);
            Draw(frame, i);
        }
        output.initialized = true;
        if (target)
        {
            output.color.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            output.depth.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
    }

    void Record(const Color &color, const VulkanFrame &frame)
    {
        Begin(frame);
        if (!scene.color.object)
        {
            scene.fastClear = color;
            scene.Target(device.Get(), width, height);
        }
        ShadowPasses(frame);
        for (auto *t : cache.targets) if (t->shadowAtlas) RenderView(color, frame, t);
        for (auto *t : cache.targets)
            if (!t->shadowAtlas && t != frame.scene.get()) RenderView(color, frame, t);
        if (frame.composite != SIZE_MAX) RenderView(color, frame, frame.scene.get());
        RenderView(color, frame, nullptr);
        scene.color.Transition(cmd.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE);
    }

    void Present(const Color &color, const VulkanFrame &frame)
    {
        if (!Resize()) return;
        Record(color, frame);
        auto &back = buffers[swap->GetCurrentBackBufferIndex()];
        back.Transition(cmd.Get(), D3D12_RESOURCE_STATE_COPY_DEST);
        cmd->CopyResource(back.object.Get(), scene.color.object.Get());
        back.Transition(cmd.Get(), D3D12_RESOURCE_STATE_PRESENT);
        Submit(true);
    }

    void ReadPixels(const Color &color, const VulkanFrame &frame, int x, int y, int w, int h, uint8_t *bgra)
    {
        if (!Resize()) return;
        if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > int(width) - w || y > int(height) - h)
            throw std::runtime_error("Invalid readback rectangle");
        Record(color, frame);
        const UINT pitch = (w * 4 + 255) & ~255u;
        Resource readback;
        readback.Buffer(device.Get(), UINT64(pitch) * h, true);
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.pResource = scene.color.object.Get();
        dst.pResource = readback.object.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint.Footprint = {ColorFormat, UINT(w), UINT(h), 1, pitch};
        D3D12_BOX box{UINT(x), UINT(y), 0, UINT(x + w), UINT(y + h), 1};
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
        Submit(false);

        void *bytes = nullptr;
        Check(readback.object->Map(0, nullptr, &bytes), "Map screenshot");
        for (int row = 0; row < h; ++row)
            memcpy(bgra + row * w * 4, static_cast<uint8_t *>(bytes) + row * pitch, w * 4);
        D3D12_RANGE empty{};
        readback.object->Unmap(0, &empty);
    }
};
}

struct FrameRenderer::Impl
{
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    std::vector<Adapter> adapters;
    std::unique_ptr<Display> display;
    int selected;

    explicit Impl(int adapter) : selected(adapter)
    {
        if (selected < 0) throw std::runtime_error("Invalid DX12 -adapter index");
        if (GetEnvironmentVariableA("HL2_DX12_DEBUG", nullptr, 0))
        {
            ComPtr<ID3D12Debug> debug;
            Check(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)), "D3D12 debug layer");
            debug->EnableDebugLayer();
        }
        Check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
        for (UINT i = 0; ; ++i)
        {
            ComPtr<IDXGIAdapter1> gpu;
            const HRESULT hr = factory->EnumAdapters1(i, &gpu);
            if (hr == DXGI_ERROR_NOT_FOUND) break;
            Check(hr, "EnumAdapters1");
            DXGI_ADAPTER_DESC1 desc{};
            Check(gpu->GetDesc1(&desc), "GetDesc1");
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            ComPtr<ID3D12Device> candidate;
            if (FAILED(D3D12CreateDevice(gpu.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&candidate)))) continue;
            D3D12_FEATURE_DATA_SHADER_MODEL shaders{D3D_SHADER_MODEL_6_0};
            if (FAILED(candidate->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &shaders, sizeof(shaders))) ||
                shaders.HighestShaderModel < D3D_SHADER_MODEL_6_0) continue;

            LARGE_INTEGER driver{};
            gpu->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
            // The engine reports bytes through a signed 32-bit interface. For UMA
            // adapters without dedicated VRAM, use the local segment budget.
            UINT64 bytes = desc.DedicatedVideoMemory;
            ComPtr<IDXGIAdapter3> adapter3;
            DXGI_QUERY_VIDEO_MEMORY_INFO local{};
            if (!bytes && SUCCEEDED(gpu.As(&adapter3)) &&
                SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)))
                bytes = local.Budget;
            Adapter info{{}, desc.VendorId, desc.DeviceId, driver.LowPart, true, D3D12_MAX_MAXANISOTROPY,
                         int(std::min<UINT64>(bytes, INT_MAX))};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, info.name, sizeof(info.name), nullptr, nullptr);
            if (adapters.size() == size_t(selected)) device = candidate;
            adapters.push_back(info);
        }
        if (adapters.empty()) throw std::runtime_error("No Direct3D 12 hardware with Shader Model 6.0");
        if (!device) throw std::runtime_error("Invalid DX12 -adapter index");
    }
};

FrameRenderer::FrameRenderer(int adapter) : impl(std::make_unique<Impl>(adapter)) {}
FrameRenderer::~FrameRenderer() = default;
int FrameRenderer::AdapterCount() const { return int(impl->adapters.size()); }
int FrameRenderer::SelectedAdapter() const { return impl->selected; }
const FrameRenderer::Adapter &FrameRenderer::AdapterInfo(int i) const { return impl->adapters.at(i); }

void FrameRenderer::SetWindow(void *window)
{
    impl->display.reset();
    if (window) impl->display = std::make_unique<Display>(impl->factory.Get(), impl->device.Get(), HWND(window));
}

void FrameRenderer::Dimensions(int &width, int &height) const
{
    width = impl->display ? impl->display->width : 0;
    height = impl->display ? impl->display->height : 0;
}

void FrameRenderer::Present(const std::array<float, 4> &color, const VulkanFrame &frame)
{
    impl->display->Present(color, frame);
}

void FrameRenderer::ReadPixels(const std::array<float, 4> &color, const VulkanFrame &frame,
                               int x, int y, int w, int h, unsigned char *bgra)
{
    impl->display->ReadPixels(color, frame, x, y, w, h, bgra);
}
