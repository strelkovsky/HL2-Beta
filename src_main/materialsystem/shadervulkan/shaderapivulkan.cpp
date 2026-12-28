#include "vulkanrenderer.h"
#include <algorithm>
#include <vector>
#include <cstdio>
#include <unordered_map>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef ARRAYSIZE
#include "shaderempty/shaderapiempty.h"
#include "vulkanmesh.h"

namespace
{
MaterialVideoMode_t VideoMode(const DEVMODEA &mode)
{
    return {int(mode.dmPelsWidth), int(mode.dmPelsHeight), IMAGE_FORMAT_BGRA8888, int(mode.dmDisplayFrequency)};
}

class CShaderAPIVulkan final : public CShaderAPIEmpty
{
    std::unique_ptr<VulkanRenderer> renderer;
    VulkanFrame frame;
    VulkanMesh dynamicMesh{frame, *this, true};
    std::unordered_map<IMesh *, std::shared_ptr<VulkanMesh>> staticMeshes;

    VulkanMesh *FindMesh(IMesh *mesh)
    {
        auto it = staticMeshes.find(mesh);
        return it == staticMeshes.end() ? nullptr : it->second.get();
    }

    std::vector<MaterialVideoMode_t> modes;
    std::array<float, 4> color{}, background{};
    bool active = false;
    int x = 0, y = 0, w = 0, h = 0;

public:
    bool Init(IShaderUtil *util, IBaseFileSystem *fs, int adapter, int flags) override
    {
        Shutdown();
        if (!CShaderAPIEmpty::Init(util, fs, adapter, flags))
            return false;
        try
        {
            renderer = std::make_unique<VulkanRenderer>(adapter);
            // The first milestone presents to the primary desktop, including on hybrid GPUs.
            DEVMODEA mode{};
            mode.dmSize = sizeof(mode);
            for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i)
            {
                if (mode.dmBitsPerPel != 32)
                    continue;
                auto entry = VideoMode(mode);
                auto match = std::find_if(modes.begin(), modes.end(), [&](const auto &m) {
                    return m.m_Width == entry.m_Width && m.m_Height == entry.m_Height;
                });
                if (match == modes.end())
                    modes.push_back(entry);
                else if (match->m_RefreshRate < entry.m_RefreshRate)
                    *match = entry;
            }
            if (modes.empty())
            {
                MaterialVideoMode_t desktop;
                GetDisplayMode(desktop);
                modes.push_back(desktop);
            }
            SpewDriverInfo();
            return true;
        }
        catch (const std::exception &error)
        {
            Warning("Vulkan Init: %s\n", error.what());
            Shutdown();
            return false;
        }
    }

    void Shutdown() override
    {
        active = false;
        frame.Clear();
        dynamicMesh.Configure(nullptr, nullptr, nullptr);
        staticMeshes.clear();
        renderer.reset();
        modes.clear();
        color = background = {0.025f, 0.04f, 0.075f, 1.0f};
        Viewport(0, 0, 0, 0);
        CShaderAPIEmpty::Shutdown();
    }

    int GetDisplayAdapterCount() const override { return renderer ? renderer->AdapterCount() : 0; }

    void GetDisplayAdapterInfo(int adapter, MaterialAdapterInfo_t &info) const override
    {
        info = {};
        if (adapter < 0 || adapter >= GetDisplayAdapterCount())
            return;
        strcpy_s(info.m_pDriverName, "Vulkan");
        strcpy_s(info.m_pDriverDescription, renderer->AdapterInfo(adapter).name);
    }

    void Get3DDriverInfo(Material3DDriverInfo_t &info) const override
    {
        info = {};
        if (!renderer)
            return;
        const auto &gpu = renderer->AdapterInfo(renderer->SelectedAdapter());
        strcpy_s(info.m_pDriverName, "Vulkan");
        strcpy_s(info.m_pDriverDescription, gpu.name);
        sprintf_s(info.m_pDriverVersion, "%u", gpu.driver);
        info.m_VendorID = gpu.vendor;
        info.m_DeviceID = gpu.device;
    }

    void SpewDriverInfo() const override
    {
        Material3DDriverInfo_t info;
        Get3DDriverInfo(info);
        Msg("Vulkan: %s (driver %s), experimental mesh renderer\n",
            info.m_pDriverDescription, info.m_pDriverVersion);
    }

    int GetModeCount(int adapter) const override
    {
        return adapter >= 0 && adapter < GetDisplayAdapterCount() ? int(modes.size()) : 0;
    }

    void GetModeInfo(int adapter, int index, MaterialVideoMode_t &info) const override
    {
        info = index >= 0 && index < GetModeCount(adapter) ? modes[index] : MaterialVideoMode_t{};
    }

    void GetDisplayMode(MaterialVideoMode_t &info) const override
    {
        DEVMODEA mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode))
            info = VideoMode(mode);
        else
            info = {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), IMAGE_FORMAT_BGRA8888, 0};
    }

    bool SetMode(void *window, const MaterialVideoMode_t &, int flags, int) override
    {
        if (!renderer || !IsWindow(HWND(window)) || (flags & MATERIAL_VIDEO_MODE_PARENT_WINDOW))
            return false;
        active = false;
        try
        {
            frame.Clear();
            renderer->SetWindow(window);
            active = true;
            x = y = 0;
            GetWindowSize(w, h);
            return true;
        }
        catch (const std::exception &error)
        {
            Warning("Vulkan SetMode: %s\n", error.what());
            return false;
        }
    }

    bool AddView(void *) override { return false; }
    bool IsUsingGraphics() const override { return active; }
    const char *GetShaderDLLName() const override { return "shaderapivulkan"; }
    bool SupportsHDR() const override { return false; }
    bool Prefer16BitTextures() const override { return false; }
    bool HasAlphaBuffer() const override { return true; }
    int GetFrameBufferColorDepth() const override { return 4; }
    ImageFormat GetBackBufferFormat() const override { return IMAGE_FORMAT_BGRA8888; }

    void GetWindowSize(int &width, int &height) const override
    {
        if (active)
            renderer->Dimensions(width, height);
        else
            width = height = 0;
    }

    void GetBackBufferDimensions(int &width, int &height) const override { GetWindowSize(width, height); }

    void Viewport(int left, int top, int width, int height) override
    {
        x = left;
        y = top;
        w = width;
        h = height;
    }

    void GetViewport(int &left, int &top, int &width, int &height) const override
    {
        left = x;
        top = y;
        width = w;
        height = h;
    }

    // Until the matrix stacks are ported, keep CPU consumers off uninitialized data.
    void GetMatrix(MaterialMatrixMode_t, float *dst) override
    {
        std::fill_n(dst, 16, 0.f);
        dst[0] = dst[5] = dst[10] = dst[15] = 1.f;
    }

    void GetWorldSpaceCameraPosition(float *position) const override
    {
        std::fill_n(position, 3, 0.f);
    }

    VertexFormat_t ComputeVertexFormat(int, StateSnapshot_t *) const override
    {
        return VERTEX_POSITION | VERTEX_COLOR;
    }

    VertexFormat_t ComputeVertexUsage(int count, StateSnapshot_t *ids) const override
    {
        return ComputeVertexFormat(count, ids);
    }

    IMesh *CreateStaticMesh(IMaterial *material, bool) override
    {
        return CreateStaticMesh(material ? material->GetVertexFormat() : VertexFormat_t(0), false);
    }

    IMesh *CreateStaticMesh(VertexFormat_t format, bool) override
    {
        auto mesh = std::make_shared<VulkanMesh>(frame, *this, false, format);
        auto result = mesh.get();
        staticMeshes.emplace(result, std::move(mesh));
        return result;
    }

    void DestroyStaticMesh(IMesh *mesh) override
    {
        auto target = FindMesh(mesh);
        if (!target) return;
        dynamicMesh.Detach(target);
        staticMeshes.erase(mesh);
    }

    IMesh *GetDynamicMesh(IMaterial *material, bool, IMesh *vb, IMesh *ib) override
    {
        dynamicMesh.Configure(material, FindMesh(vb), FindMesh(ib));
        return &dynamicMesh;
    }

    void ReadPixels(int left, int top, int width, int height, unsigned char *data,
                    ImageFormat format) override
    {
        if (!active || !data || format != IMAGE_FORMAT_BGRA8888)
            return;
        try
        {
            renderer->ReadPixels(background, frame, left, top, width, height, data);
        }
        catch (const std::exception &error)
        {
            Warning("Vulkan ReadPixels: %s\n", error.what());
        }
    }

    void ClearColor3ub(unsigned char r, unsigned char g, unsigned char b) override
    {
        ClearColor4ub(r, g, b, 255);
    }

    void ClearColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) override
    {
        color = {r / 255.f, g / 255.f, b / 255.f, a / 255.f};
    }

    void ClearBuffers(bool clearColor, bool, int, int) override
    {
        if (clearColor)
        {
            background = color;
            frame.Clear();
        }
    }

    void SwapBuffers() override
    {
        if (!active)
        {
            frame.Clear();
            return;
        }
        try
        {
            int width, height;
            GetWindowSize(width, height);
            renderer->Present(background, frame);
            if (!x && !y && w == width && h == height)
                GetWindowSize(w, h);
        }
        catch (const std::exception &error)
        {
            active = false;
            Warning("Vulkan SwapBuffers: %s\n", error.what());
        }
        frame.Clear();
    }
};

CShaderAPIVulkan shaderAPI;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CShaderAPIVulkan, IShaderAPI, SHADERAPI_INTERFACE_VERSION, shaderAPI)
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CShaderAPIVulkan, IMaterialSystemHardwareConfig,
                                  MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, shaderAPI)
}
