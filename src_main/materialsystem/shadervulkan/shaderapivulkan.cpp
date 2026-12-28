#include "vulkanrenderer.h"
#include <algorithm>
#include <vector>
#include <cstdio>
#include <cmath>
#include <unordered_map>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <DirectXMath.h>
#undef ARRAYSIZE
#include "shaderempty/shaderapiempty.h"
#include "vulkanmesh.h"
#include "vulkanmatrices.h"
#include "materialsystem/imaterialsystemstats.h"

namespace
{
MaterialVideoMode_t VideoMode(const DEVMODEA &mode)
{
    return {int(mode.dmPelsWidth), int(mode.dmPelsHeight), IMAGE_FORMAT_BGRA8888, int(mode.dmDisplayFrequency)};
}

// The engine requests VMaterialSystemStats005 from the ShaderAPI factory at startup.
// Report aggregate counters and keep the world group for geometry diagnostics.
class VulkanStats final : public IMaterialSystemStats
{
    int group = MATERIAL_SYSTEM_STATS_OTHER;
    int worldCalls = 0;
public:
    void BeginFrame() override
    {
        IMaterialSystemStats::BeginFrame();
        group = MATERIAL_SYSTEM_STATS_OTHER;
        worldCalls = 0;
    }
    void SetStatGroup(int id) override { group = id; }
    int GetNumStatGroups() const override { return 1; }
    const char *GetStatGroupName(int) const override { return "Vulkan"; }
    const char *GetCountedStatName(int id) const override
    {
        if (id == MATERIAL_SYSTEM_STATS_NUM_INDEX_PRIMITIVE_CALLS) return "Indexed draws";
        if (id == MATERIAL_SYSTEM_STATS_NUM_PRIMITIVES) return "Primitives";
        return "";
    }
    const char *GetTimedStatName(int) const override { return ""; }
    void DisplayStats(IClientStatsTextDisplay *display, int category) override
    {
        if (category == 1)
            display->DrawStatsText("Vulkan: %d indexed draws (%d world), %d primitives\n",
                CountedStatInFrame(MATERIAL_SYSTEM_STATS_NUM_INDEX_PRIMITIVE_CALLS),
                worldCalls, CountedStatInFrame(MATERIAL_SYSTEM_STATS_NUM_PRIMITIVES));
    }
    void Submitted(VulkanPrimitive topology, int count)
    {
        if (group == MATERIAL_SYSTEM_STATS_WORLD) ++worldCalls;
        IncrementCountedStat(MATERIAL_SYSTEM_STATS_NUM_INDEX_PRIMITIVE_CALLS, 1);
        if (topology == VulkanPrimitive::Triangles) count /= 3;
        else if (topology == VulkanPrimitive::TriangleStrip) count -= 2;
        else if (topology == VulkanPrimitive::Lines) count /= 2;
        IncrementCountedStat(MATERIAL_SYSTEM_STATS_NUM_PRIMITIVES, count);
    }
};

VulkanStats stats;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(VulkanStats, IMaterialSystemStats, MATERIAL_SYSTEM_STATS_INTERFACE_VERSION, stats)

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
    VulkanMatrices matrices;
    bool overrideDepth = false, depthEnabled = true, equalDepth = false, ignoreDepth = false;

    void ResetView()
    {
        matrices.Reset();
        frame.state = {};
        matrices.Update(frame.state);
        frame.backBuffer = true;
        frame.skipMaterial = overrideDepth = equalDepth = ignoreDepth = false;
        depthEnabled = true;
    }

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
        ResetView();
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
            ResetView();
            GetWindowSize(frame.state.width, frame.state.height);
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
        frame.state.x = left;
        frame.state.y = top;
        frame.state.width = width;
        frame.state.height = height;
    }

    void GetViewport(int &left, int &top, int &width, int &height) const override
    {
        left = frame.state.x;
        top = frame.state.y;
        width = frame.state.width;
        height = frame.state.height;
    }

    void MatrixMode(MaterialMatrixMode_t mode) override { matrices.Select(mode); }
    void PushMatrix() override { matrices.Push(); }
    void PopMatrix() override { matrices.Pop(); matrices.Update(frame.state); }
    void GetMatrix(MaterialMatrixMode_t mode, float *dst) override { matrices.Copy(mode, dst); }

    void Load(DirectX::FXMMATRIX value)
    {
        matrices.Load(value);
        matrices.Update(frame.state);
    }

    void Multiply(DirectX::FXMMATRIX value, bool local = true)
    {
        matrices.Multiply(value, local);
        matrices.Update(frame.state);
    }

    void LoadIdentity() override { Load(DirectX::XMMatrixIdentity()); }
    void LoadMatrix(float *m) override { Load(VulkanMatrices::FromArray(m)); }
    void MultMatrix(float *m) override { Multiply(VulkanMatrices::FromArray(m), false); }
    void MultMatrixLocal(float *m) override { Multiply(VulkanMatrices::FromArray(m)); }

    void LoadCameraToWorld() override
    {
        auto inverse = matrices.CameraToWorld();
        inverse.r[3] = DirectX::XMVectorSet(0, 0, 0, 1);
        Load(inverse);
    }

    void GetWorldSpaceCameraPosition(float *position) const override
    {
        DirectX::XMFLOAT3 p;
        DirectX::XMStoreFloat3(&p, matrices.CameraToWorld().r[3]);
        memcpy(position, &p, sizeof(p));
    }

    void Translate(float a, float b, float c) override { Multiply(DirectX::XMMatrixTranslation(a, b, c)); }
    void Scale(float a, float b, float c) override { Multiply(DirectX::XMMatrixScaling(a, b, c)); }
    void ScaleXY(float a, float b) override { Scale(a, b, 1); }

    void Rotate(float degrees, float a, float b, float c) override
    {
        if (a || b || c)
            Multiply(DirectX::XMMatrixRotationAxis(DirectX::XMVectorSet(a, b, c, 0),
                                                   DirectX::XMConvertToRadians(degrees)));
    }

    void Ortho(double left, double top, double right, double bottom, double zn, double zf) override
    {
        if (left != right && top != bottom && zn != zf)
            Multiply(DirectX::XMMatrixOrthographicOffCenterRH(float(left), float(right),
                     float(top), float(bottom), float(zn), float(zf)));
    }

    void PerspectiveX(double fov, double aspect, double zn, double zf) override
    {
        if (fov <= 0 || fov >= 180 || zn <= 0 || zf <= zn || aspect <= 0) return;
        const double width = 2 * zn * std::tan(fov * DirectX::XM_PI / 360.0);
        Multiply(DirectX::XMMatrixPerspectiveRH(float(width), float(width / aspect), float(zn), float(zf)));
    }

    void PickMatrix(int px, int py, int width, int height) override
    {
        if (width <= 0 || height <= 0) return;
        const auto &s = frame.state;
        Multiply(DirectX::XMMatrixScaling(float(s.width) / width, float(s.height) / height, 1) *
                 DirectX::XMMatrixTranslation(float(s.width - 2 * (px - s.x)) / width,
                                              float(s.height - 2 * (py - s.y)) / height, 0));
    }

    void DepthRange(float nearDepth, float farDepth) override
    {
        frame.state.minDepth = std::clamp(nearDepth, 0.f, 1.f);
        frame.state.maxDepth = std::clamp(farDepth, 0.f, 1.f);
    }

    void UpdateDepth()
    {
        const bool enabled = overrideDepth ? depthEnabled : !ignoreDepth;
        frame.state.depth = !enabled ? VulkanDepth::Disabled :
                            (equalDepth ? VulkanDepth::Equal : VulkanDepth::LessEqual);
    }

    void OverrideDepthEnable(bool enable, bool value) override
    {
        overrideDepth = enable;
        depthEnabled = value;
        UpdateDepth();
    }

    void ForceDepthFuncEquals(bool enable) override
    {
        equalDepth = enable;
        UpdateDepth();
    }

    void SetRenderTarget(unsigned int target, unsigned int) override
    {
        // Unsupported texture passes must not clear or draw into the main window.
        frame.backBuffer = target == SHADER_RENDERTARGET_BACKBUFFER;
    }

    void Bind(IMaterial *mat) override
    {
        ignoreDepth = mat && mat->GetMaterialVarFlag(MATERIAL_VAR_IGNOREZ);
        UpdateDepth();
        frame.skipMaterial = mat && mat->GetMaterialVarFlag(MATERIAL_VAR_NO_DRAW);
        auto &tint = frame.state.constants.tint;
        tint = {1, 1, 1, 0};
        if (!mat || frame.skipMaterial) return;
        Vector reflectivity;
        mat->GetReflectivity(reflectivity);
        for (int i = 0; i < 3; ++i)
            tint[i] = 0.49f + 0.46f * std::sqrt(std::clamp(reflectivity[i], 0.f, 1.f));
        tint[3] = _strnicmp(mat->GetName(), "skybox/", 7) == 0 ? 2.f : 1.f;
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

    bool ReadPixelsFromFrontBuffer() const override { return false; }

    void ReadPixels(int left, int top, int width, int height, unsigned char *data,
                    ImageFormat format) override
    {
        int bw, bh;
        GetWindowSize(bw, bh);
        if (!active || !data || left < 0 || top < 0 || width <= 0 || height <= 0 ||
            width > bw - left || height > bh - top) return;
        try
        {
            if (format == IMAGE_FORMAT_BGRA8888)
            {
                renderer->ReadPixels(background, frame, left, top, width, height, data);
                return;
            }
            if (format != IMAGE_FORMAT_RGB888 && format != IMAGE_FORMAT_RGBA8888) return;
            std::vector<unsigned char> bgra(size_t(width) * height * 4);
            renderer->ReadPixels(background, frame, left, top, width, height, bgra.data());
            for (size_t i = 0; i < bgra.size(); i += 4)
            {
                *data++ = bgra[i + 2];
                *data++ = bgra[i + 1];
                *data++ = bgra[i];
                if (format == IMAGE_FORMAT_RGBA8888) *data++ = bgra[i + 3];
            }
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

    void ClearBuffers(bool clearColor, bool clearDepth, int, int) override
    {
        if (!frame.backBuffer || (!clearColor && !clearDepth)) return;
        const auto &s = frame.state;
        int bw, bh;
        GetWindowSize(bw, bh);
        if (clearColor && s.x == 0 && s.y == 0 && s.width == bw && s.height == bh &&
            (clearDepth || frame.draws.empty()))
        {
            background = color;
            frame.Clear();
            return;
        }
        // Preserve earlier draws across a depth-only clear (skybox -> world).
        frame.draws.push_back({VulkanPrimitive::Count, 0, 0, 0, s, clearColor, clearDepth, color});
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
            auto &s = frame.state;
            if (!s.x && !s.y && s.width == width && s.height == height)
                GetWindowSize(s.width, s.height);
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

void VulkanMeshSubmitted(VulkanPrimitive topology, int count)
{
    stats.Submitted(topology, count);
}
