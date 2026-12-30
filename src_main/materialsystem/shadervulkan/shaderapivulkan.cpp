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
#include "shaderdx8/shaderdevicebase.h"
#include "vulkanmesh.h"
#include "ishaderutil.h"
#include "itextureinternal.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/materialsystem_config.h"
#include "pixelwriter.h"
#include "vstdlib/icommandline.h"
#include "vmatrix.h"
#undef min
#undef max
#undef clamp
#include "vulkanmatrices.h"
#include "vulkanmaterial.h"
#include "materialsystem/ivulkanlights.h"
#include "materialsystem/iwaterrendertargetconfig.h"
#include "vulkanlighting.h"
#include "vulkanpost.h"
#include "materialsystem/imaterialsystemstats.h"

namespace
{
MaterialVideoMode_t VideoMode(const DEVMODEA &mode)
{
    return {int(mode.dmPelsWidth), int(mode.dmPelsHeight), IMAGE_FORMAT_BGRA8888, int(mode.dmDisplayFrequency)};
}

// The engine requests VMaterialSystemStats005 from the ShaderAPI factory at startup.
// Report aggregate counters and keep the world group for geometry diagnostics.
class FrameStats final : public IMaterialSystemStats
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
    const char *GetStatGroupName(int) const override { return FRAME_API_NAME; }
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
            display->DrawStatsText(FRAME_API_NAME ": %d indexed draws (%d world), %d primitives\n",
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

FrameStats stats;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(FrameStats, IMaterialSystemStats, MATERIAL_SYSTEM_STATS_INTERFACE_VERSION, stats)

class CFrameShaderDeviceMgr final : public CShaderDeviceMgrBase
{
public:
    void InitAdapterInfo(const FrameRenderer &renderer)
    {
        m_Adapters.RemoveAll();
        for (int i = 0; i < renderer.AdapterCount(); ++i)
        {
            const auto &gpu = renderer.AdapterInfo(i);
            HardwareCaps_t &caps = m_Adapters[m_Adapters.AddToTail()].m_ActualCaps;
            caps = {};
            caps.m_bDeviceOk = true;
            strcpy_s(caps.m_pDriverName, gpu.name);
            caps.m_VendorID = gpu.vendor;
            caps.m_DeviceID = gpu.device;
            caps.m_nDriverVersionLow = gpu.driver;
            caps.m_TextureMemorySize = gpu.videoMemoryBytes;
            caps.m_nMaxAnisotropy = gpu.maxAnisotropy;
            caps.m_SupportsCompressedTextures = gpu.compressionBC ? COMPRESSED_TEXTURES_ON : COMPRESSED_TEXTURES_OFF;
            caps.m_nDXSupportLevel = caps.m_nMaxDXSupportLevel = 90;
            ReadDXSupportLevels(caps);
        }
    }

    void ShutdownAdapterInfo() { m_Adapters.Purge(); }
};

CFrameShaderDeviceMgr shaderDeviceMgr;

class CFrameShaderAPI final : public CShaderDeviceBase, public CShaderAPIEmpty, public IVulkanLights, public IWaterRenderTargetConfig
{
    void *renderWindow = nullptr;
    std::unique_ptr<FrameRenderer> renderer;
    VulkanFrame frame;
    IShaderUtil *shaderUtil = nullptr;
    IMaterialSystemInternal *materials = nullptr;
    std::unordered_map<unsigned, std::shared_ptr<VulkanTexture>> textures;
    std::shared_ptr<VulkanTexture> modified, locked;
    VulkanMesh dynamicMesh{frame, *this, true};
    std::unordered_map<IMesh *, std::shared_ptr<VulkanMesh>> staticMeshes;

    VulkanMesh *FindMesh(IMesh *mesh)
    {
        auto it = staticMeshes.find(mesh);
        return it == staticMeshes.end() ? nullptr : it->second.get();
    }

    std::vector<MaterialVideoMode_t> modes;
    std::array<float, 4> color{}, background{};
    bool active = false, boundMaterial = false;
    int defaultAnisotropy = 1;
    bool enhanced = false, fxaa = false;
    float ssao = 0, bloom = 0;
    VulkanMatrices matrices;
    VulkanSceneState scene;
    bool overrideDepth = false, depthEnabled = true, equalDepth = false, ignoreDepth = false;

    void ResetView()
    {
        matrices.Reset();
        scene = {};
        frame.experimental = false;
        frame.fogColor = frame.fogParams = {};
        frame.shadows = {};
        boundMaterial = false;
        frame.scene.reset();
        frame.postScene.reset();
        frame.occlusion.reset();
        frame.lighting = {};
        frame.state = {};
        matrices.Update(frame);
        frame.validTarget = true;
        frame.influences = 0;
        frame.clipHeight = frame.clipDirection = 0;
        frame.bones.fill(frame.state.surface.model);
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
            shaderUtil = util;
            if (util)
            {
                auto factory = Sys_GetFactory("materialsystem.dll");
                if (factory)
                    materials = static_cast<IMaterialSystemInternal *>(static_cast<IMaterialSystem *>(
                        factory(MATERIAL_SYSTEM_INTERFACE_VERSION, nullptr)));
            }
            renderer = std::make_unique<FrameRenderer>(adapter);
            shaderDeviceMgr.InitAdapterInfo(*renderer);
            // New visual effects must opt in here. Never infer the profile from saved video settings.
#ifdef SHADERAPIDX12
            enhanced = false;
#else
            enhanced = util && CommandLine()->FindParm("-vulkan") && CommandLine()->FindParm("-vkgfx")
                && !CommandLine()->FindParm("-vkclassic");
#endif
            frame.enhancedWater = enhanced && CommandLine()->ParmValue("-vkwater", 1) != 0;
            fxaa = enhanced && CommandLine()->ParmValue("-vkfxaa", 1) != 0;
            ssao = enhanced ? std::clamp(CommandLine()->ParmValue("-vkssao", 1.f), 0.f, 2.f) : 0.f;
            bloom = enhanced ? std::clamp(CommandLine()->ParmValue("-vkbloom", 1.f), 0.f, 2.f) : 0.f;
            defaultAnisotropy = enhanced ? CommandLine()->ParmValue("-vkaniso", 8) : 1;
            SetAnisotropicLevel(1);
            // The first milestone presents to the primary desktop, including on hybrid GPUs.
            DEVMODEA mode{};
            mode.dmSize = sizeof(mode);
            for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i)
            {
                if (mode.dmBitsPerPel != 32)
                    continue;
                // VideoMode selects the refresh rate for each resolution.
                modes.push_back(VideoMode(mode));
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
            Warning(FRAME_API_NAME " Init: %s\n", error.what());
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
        textures.clear();
        modified.reset();
        locked.reset();
        shaderUtil = nullptr;
        materials = nullptr;
        renderer.reset();
        shaderDeviceMgr.ShutdownAdapterInfo();
        renderWindow = nullptr;
        modes.clear();
        color = background = {0.025f, 0.04f, 0.075f, 1.0f};
        ResetView();
        CShaderAPIEmpty::Shutdown();
    }

    int GetDXSupportLevel() const override
    {
        if (!renderer) return 90;
        const auto &caps = shaderDeviceMgr.GetHardwareCaps(GetCurrentAdapter());
        int level = shaderUtil ? shaderUtil->GetConfig().dxSupportLevel : 0;
        return level > 0 ? std::min(level, caps.m_nMaxDXSupportLevel) : caps.m_nDXSupportLevel;
    }

    int TextureMemorySize() const override
    {
        return renderer ? shaderDeviceMgr.GetHardwareCaps(GetCurrentAdapter()).m_TextureMemorySize : 0;
    }

    int GetDisplayAdapterCount() const override { return renderer ? renderer->AdapterCount() : 0; }

    void GetDisplayAdapterInfo(int adapter, MaterialAdapterInfo060_t &info) const override
    {
        info = {};
        if (adapter < 0 || adapter >= GetDisplayAdapterCount())
            return;
        strcpy_s(info.m_pDriverName, FRAME_API_NAME);
        strcpy_s(info.m_pDriverDescription, renderer->AdapterInfo(adapter).name);
    }

    void Get3DDriverInfo(Material3DDriverInfo_t &info) const override
    {
        info = {};
        if (!renderer)
            return;
        const auto &gpu = renderer->AdapterInfo(renderer->SelectedAdapter());
        strcpy_s(info.m_pDriverName, FRAME_API_NAME);
        strcpy_s(info.m_pDriverDescription, gpu.name);
        sprintf_s(info.m_pDriverVersion, "%u", gpu.driver);
        info.m_VendorID = gpu.vendor;
        info.m_DeviceID = gpu.device;
    }

    void SpewDriverInfo() const override
    {
        Material3DDriverInfo_t info;
        Get3DDriverInfo(info);
        Msg(FRAME_API_NAME ": %s (driver %s), profile %s\n",
            info.m_pDriverDescription, info.m_pDriverVersion, enhanced ? "enhanced" : "classic");
    }

    void GetWaterTargetSize(int fbWidth, int fbHeight, int &width, int &height) const override
    {
        if (!frame.enhancedWater || fbWidth <= 0 || fbHeight <= 0)
            return;

        // Projected UVs allow rectangular views. Bound color + depth allocations on Win32.
        const float scale = std::min({1.f, 1920.f / fbWidth, 1080.f / fbHeight});
        width = std::max(1, int(fbWidth * scale + 0.5f));
        height = std::max(1, int(fbHeight * scale + 0.5f));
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
#ifdef SHADERAPIDX12
            // The initial config can be applied before IsUsingGraphics() becomes true.
            if (shaderUtil) SetAnisotropicLevel(shaderUtil->GetConfig().m_nForceAnisotropicLevel);
#endif
            renderWindow = window;
            active = true;
            ResetView();
            GetWindowSize(frame.state.width, frame.state.height);
            return true;
        }
        catch (const std::exception &error)
        {
            Warning(FRAME_API_NAME " SetMode: %s\n", error.what());
            return false;
        }
    }

    void ChangeVideoMode(const ShaderDeviceInfo_t &) override
    {
        // Both renderers resize their swap chain to the client rect in Present.
        shaderDeviceMgr.InvokeModeChangeCallbacks();
    }

    int GetCurrentAdapter() const override
    {
        return renderer ? renderer->SelectedAdapter() : 0;
    }

    void ReleaseResources() override
    {
        if (active)
        {
            active = false;
            frame.Clear();
            renderer->SetWindow(nullptr);
        }
    }

    void ReacquireResources() override
    {
        if (renderWindow && !active)
            SetMode(renderWindow, {}, MATERIAL_VIDEO_MODE_WINDOWED, 0);
    }

    bool AddView(void *) override { return false; }
    void RemoveView(void *) override {}
    void SetView(void *) override {}
    void SetHardwareGammaRamp(float, float, float, float, bool) override {}
    bool IsUsingGraphics() const override { return active; }
    const char *GetShaderDLLName() const override { return FRAME_API_DLL; }
    bool SupportsHDR() const override { return false; }
    bool Prefer16BitTextures() const override { return false; }
    bool HasAlphaBuffer() const override { return true; }
    int GetFrameBufferColorDepth() const override { return 4; }
    ImageFormat GetBackBufferFormat() const override { return IMAGE_FORMAT_BGRA8888; }

    void GetWindowSize(int &width, int &height) const override
    {
        // The window can have its new size before the next Present.
        RECT rect;
        if (active && GetClientRect(HWND(renderWindow), &rect) && rect.right && rect.bottom)
        {
            width = rect.right;
            height = rect.bottom;
            return;
        }
        GetBackBufferDimensions(width, height);
    }

    void GetBackBufferDimensions(int &width, int &height) const override
    {
        if (active)
            renderer->Dimensions(width, height);
        else
            width = height = 0;
    }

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
    void PopMatrix() override { matrices.Pop(); matrices.Update(frame); }
    void GetMatrix(MaterialMatrixMode_t mode, float *dst) override { matrices.Copy(mode, dst); }

    void Load(DirectX::FXMMATRIX value)
    {
        matrices.Load(value);
        matrices.Update(frame);
    }

    void Multiply(DirectX::FXMMATRIX value, bool local = true)
    {
        matrices.Multiply(value, local);
        matrices.Update(frame);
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

    void CullMode(MaterialCullMode_t mode) override
    {
        frame.state.reverseCull = mode == MATERIAL_CULLMODE_CW;
    }

    void ForceDepthFuncEquals(bool enable) override
    {
        equalDepth = enable;
        UpdateDepth();
    }

    // The full studio palette and the generic SM2 material parameters fit
    // in the per-draw storage buffers. Avoid the 128-register DX8 fallback.
    int NumVertexShaderConstants() const override { return 256; }
    int MaxVertexShaderBlendMatrices() const override { return NUM_MODEL_TRANSFORMS; }
    int MaxBlendMatrices() const override { return 3; }
    int MaxBlendMatrixIndices() const override { return NUM_MODEL_TRANSFORMS; }
    void SetNumBoneWeights(int n) override { frame.influences = std::clamp(n, 0, 3); }
    int GetCurrentNumBones() const override { return frame.influences; }

    void SubmitLights(const VulkanLightSource *lights, int count, int quality, float radius) override
    {
        // Only the opt-in engine path submits a light list, even when empty.
        frame.experimental = true;
        SetupVulkanShadows(frame.shadows, lights, count, quality, radius);
    }

    int GetMaxLights() const override { return int(frame.lighting.lights.size()); }
    int MaxNumLights() const override { return GetMaxLights(); }
    const LightDesc_t &GetLight(int i) const override { return scene.lights[unsigned(i) < 4 ? i : 0]; }
    void SetLight(int i, LightDesc_t &src) override
    {
        scene.SetLight(frame, i, src);
        // Raw IMesh draws have no material to select a lighting model.
        if (!boundMaterial) frame.state.lit = std::any_of(std::begin(scene.lights), std::end(scene.lights),
            [](const auto &l) { return l.m_Type != MATERIAL_LIGHT_DISABLE; });
    }
    void SetAmbientLight(float r, float g, float b) override { frame.lighting.ambient.fill({r, g, b, 0}); }
    void SetAmbientLightCube(Vector4D cube[6]) override
    {
        for (int i = 0; i < 6; ++i) frame.lighting.ambient[i] = {cube[i].x, cube[i].y, cube[i].z, 0};
    }

    void SceneFogColor3ub(unsigned char r, unsigned char g, unsigned char b) override
    {
        scene.color = {r, g, b};
        frame.fogColor = {r / 255.f, g / 255.f, b / 255.f, 0};
    }
    void GetSceneFogColor(unsigned char *rgb) override { memcpy(rgb, scene.color.data(), 3); }
    void FogStart(float v) override { scene.start = frame.fogParams[0] = v; }
    void FogEnd(float v) override { scene.end = frame.fogParams[1] = v; }
    float GetFogStart() const override { return scene.start; }
    float GetFogEnd() const override { return scene.end; }
    void SetFogZ(float z) override { scene.height = frame.fogParams[2] = z; scene.waterPlane = true; }
    MaterialFogMode_t GetSceneFogMode() override { return scene.mode; }
    void SceneFogMode(MaterialFogMode_t mode) override
    {
        if (frame.underwater && mode != MATERIAL_FOG_LINEAR)
        {
            int w, h;
            GetWindowSize(w, h);
            scene.Composite(frame, w, h, CurrentTime());
        }
        // R_SetFogVolumeState sets a water plane immediately before linear fog.
        // Ordinary world fog and the clipped refraction view must not trigger it.
        if (frame.experimental && scene.waterPlane && mode == MATERIAL_FOG_LINEAR)
        {
            frame.underwater = true;
            scene.first = frame.draws.size();
        }
        else if (mode != MATERIAL_FOG_LINEAR) frame.underwater = false;
        scene.waterPlane = false;
        scene.mode = mode;
        frame.fogParams[3] = mode == MATERIAL_FOG_LINEAR ? 1.f :
                             mode == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ? 2.f : 0.f;
    }

    void SetHeightClipZ(float z) override { frame.clipHeight = z; scene.waterPlane = false; }
    void SetHeightClipMode(MaterialHeightClipMode_t mode) override
    {
        frame.clipDirection = mode == MATERIAL_HEIGHTCLIPMODE_RENDER_ABOVE_HEIGHT ? 1.f :
                              mode == MATERIAL_HEIGHTCLIPMODE_RENDER_BELOW_HEIGHT ? -1.f : 0.f;
    }

    void CopyRenderTargetToTexture(int id) override
    {
        auto it = textures.find(id);
        if (!frame.validTarget || it == textures.end() || !it->second->renderTarget ||
            it->second == frame.state.target || it->second->layers != 1) return;
        // The engine inserts this between opaque geometry and refractive draws.
        // Preserve the exact position even if several copies share one texture.
        VulkanFrame::Draw copy{};
        copy.state.target = frame.state.target;
        copy.copyTo = it->second;
        frame.draws.push_back(std::move(copy));
    }

    void BindFBTexture(TextureStage_t stage) override
    {
        if (shaderUtil) shaderUtil->BindFBTexture(stage);
    }

    void SetRenderTarget(unsigned int target, unsigned int) override
    {
        frame.state.target.reset();
        frame.validTarget = target == SHADER_RENDERTARGET_BACKBUFFER;
        if (frame.validTarget) return;
        auto it = textures.find(target);
        if (it == textures.end() || !it->second->renderTarget) return;
        frame.state.target = it->second;
        frame.validTarget = frame.hasOffscreen = true;
    }

    bool CanDownloadTextures() const override { return active; }
    // ColorSpace scales lightmap bytes down only when texture combine is supported.
    bool HasTextureEnvCombine() const override { return true; }
    bool SupportsOverbright() const override { return true; }
    int MaximumAnisotropicLevel() const override
    {
#ifndef SHADERAPIDX12
        if (shaderUtil && !enhanced) return 1;
#endif
        // DX12 uses the same material-system filtering setting as DX9.
        return renderer ? shaderDeviceMgr.GetHardwareCaps(GetCurrentAdapter()).m_nMaxAnisotropy : 1;
    }

    void SetAnisotropicLevel(int level) override
    {
        // Source maps the default mat_forceaniso 0 to level 1.
        frame.anisotropy = std::clamp(level > 1 ? level : defaultAnisotropy, 1, MaximumAnisotropicLevel());
    }

    bool SupportsPartialTextureDownload() const override { return true; }
    bool SupportsCompressedTextures() const override
    {
        return renderer && shaderDeviceMgr.GetHardwareCaps(GetCurrentAdapter()).m_SupportsCompressedTextures == COMPRESSED_TEXTURES_ON;
    }
    static VulkanTexture::Compression CompressionFor(ImageFormat fmt)
    {
        using C = VulkanTexture::Compression;
        switch (fmt)
        {
        case IMAGE_FORMAT_DXT1:
        case IMAGE_FORMAT_DXT1_ONEBITALPHA: return C::BC1;
        case IMAGE_FORMAT_DXT3: return C::BC2;
        case IMAGE_FORMAT_DXT5: return C::BC3;
        default: return C::None;
        }
    }
    ImageFormat GetNearestSupportedFormat(ImageFormat fmt) const override
    {
        // CTexture falls back to an unpacked format on devices without BC.
        return fmt == IMAGE_FORMAT_BGR888 ? IMAGE_FORMAT_BGRA8888 : fmt;
    }

    void CreateTexture(unsigned id, int w, int h, ImageFormat fmt, int levels, int, int flags) override
    {
        DeleteTexture(id);
        if (w <= 0 || h <= 0 || w > MaxTextureWidth() || h > MaxTextureHeight()) return;
        int count = 1;
        for (int n = std::max(w, h); n > 1; n /= 2) ++count;
        if (levels > 0) count = std::min(count, levels);
        const bool cube = (flags & TEXTURE_CREATE_CUBEMAP) != 0;
        if (cube && w != h) return;
        textures[id] = std::make_shared<VulkanTexture>(w, h, count, cube);
        textures[id]->renderTarget = (flags & TEXTURE_CREATE_RENDERTARGET) != 0;
        if (!textures[id]->renderTarget)
            textures[id]->signedChannels = fmt == IMAGE_FORMAT_UV88 ? 2 : fmt == IMAGE_FORMAT_UVWQ8888 ? 4 : 0;
        if (!textures[id]->renderTarget && SupportsCompressedTextures())
            textures[id]->compression = CompressionFor(fmt);
    }

    void DeleteTexture(unsigned id) override
    {
        auto it = textures.find(id);
        if (it == textures.end()) return;
        if (modified == it->second) modified.reset();
        for (auto &slot : frame.state.textures)
            if (slot == it->second) slot.reset();
        textures.erase(it);
    }

    bool IsTexture(unsigned id) override { return textures.count(id) != 0; }
    bool IsTextureResident(unsigned id) override { return IsTexture(id); }

    void ModifyTexture(unsigned id) override
    {
        auto it = textures.find(id);
        modified = it != textures.end() ? it->second : nullptr;
    }

    void TexWrap(ShaderTexCoordComponent_t coord, ShaderTexWrapMode_t mode) override
    {
        if (!modified) return;
        (coord == SHADER_TEXCOORD_S ? modified->clampS : modified->clampT) = mode == SHADER_TEXWRAPMODE_CLAMP;
    }

    void TexMinFilter(ShaderTexFilterMode_t mode) override
    {
        if (!modified) return;
        modified->minPoint = mode == SHADER_TEXFILTERMODE_NEAREST ||
                             mode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST ||
                             mode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR;
        modified->mipmapped = mode != SHADER_TEXFILTERMODE_NEAREST && mode != SHADER_TEXFILTERMODE_LINEAR;
        modified->trilinear = mode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR ||
                              mode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR ||
                              mode == SHADER_TEXFILTERMODE_ANISOTROPIC;
    }

    void TexMagFilter(ShaderTexFilterMode_t mode) override
    {
        if (modified) modified->magPoint = mode == SHADER_TEXFILTERMODE_NEAREST;
    }

    uint8_t *Region(int level, int face, int x, int y, int w, int h, int &stride)
    {
        if (!modified || unsigned(face) >= modified->layers || unsigned(level) >= modified->levels.size()) return nullptr;
        const int width = std::max(1, int(modified->width) >> level);
        const int height = std::max(1, int(modified->height) >> level);
        if (x < 0 || y < 0 || w < 1 || h < 1 || x > width - w || y > height - h) return nullptr;
        // Compressed VTF mips use whole 4x4 blocks, including the 2x2 and
        // 1x1 tail. Coordinates passed by MaterialSystem are always in texels.
        using C = VulkanTexture::Compression;
        int unit = modified->signedChannels ? modified->signedChannels : 4, rows = height;
        if (modified->compression != C::None)
        {
            if (x % 4 || y % 4 || (w % 4 && x + w != width) || (h % 4 && y + h != height))
                return nullptr;
            unit = modified->compression == C::BC1 ? 8 : 16;
            stride = ((width + 3) / 4) * unit;
            rows = (height + 3) / 4;
            x /= 4;
            y /= 4;
        }
        else stride = width * unit;
        auto &pixels = modified->levels[level];
        // One contiguous mip containing all six VTF faces in +X,-X,+Y,-Y,+Z,-Z order.
        const size_t layerBytes = size_t(stride) * rows;
        if (layerBytes > SIZE_MAX / modified->layers) return nullptr;
        if (pixels.empty()) pixels.resize(layerBytes * modified->layers);
        return pixels.data() + face * layerBytes + y * stride + x * unit;
    }

    void TexImage2D(int level, int face, ImageFormat, int w, int h, ImageFormat src, void *data) override
    {
        TexSubImage2D(level, face, 0, 0, w, h, src, 0, data);
    }

    void TexSubImage2D(int level, int face, int x, int y, int w, int h,
                       ImageFormat src, int pitch, void *data) override
    {
        int stride;
        if (!data || locked || !modified) return;
        using C = VulkanTexture::Compression;
        const C compression = modified->compression;
        if (compression != C::None && CompressionFor(src) != compression) return;
        const int channels = modified->signedChannels;
        if (channels && src != (channels == 2 ? IMAGE_FORMAT_UV88 : IMAGE_FORMAT_UVWQ8888)) return;
        auto dst = Region(level, face, x, y, w, h, stride);
        if (!dst) return;
        auto bytes = static_cast<uint8_t *>(data);
        if (channels || compression != C::None || src == IMAGE_FORMAT_BGRA8888)
        {
            const int size = compression == C::None ? w * (channels ? channels : 4) : ((w + 3) / 4) * (compression == C::BC1 ? 8 : 16);
            const int rows = compression == C::None ? h : (h + 3) / 4;
            if (!pitch) pitch = size;
            if (pitch < size) return;
            for (int row = 0; row < rows; ++row)
                memcpy(dst + row * stride, bytes + size_t(row) * pitch, size);
        }
        else if (!shaderUtil || !shaderUtil->ConvertImageFormat(bytes, src, dst, IMAGE_FORMAT_BGRA8888,
                                                                w, h, pitch, stride))
        {
            Warning(FRAME_API_NAME ": unsupported texture upload format %d\n", int(src));
            return;
        }
        ++modified->revision;
    }

    bool TexLock(int level, int face, int x, int y, int w, int h, CPixelWriter &writer) override
    {
        int stride;
        if (locked || !modified || modified->signedChannels || modified->compression != VulkanTexture::Compression::None) return false;
        auto dst = Region(level, face, x, y, w, h, stride);
        if (!dst || stride > UINT16_MAX) return false;
        locked = modified;
        writer.SetPixelMemory(IMAGE_FORMAT_BGRA8888, dst, stride);
        return true;
    }

    void TexUnlock() override
    {
        if (locked) ++locked->revision;
        locked.reset();
    }

    void EnableSRGBRead(TextureStage_t stage, bool enabled) override
    {
        if (unsigned(stage) >= SlotCount) return;
        const uint32_t bit = 1u << unsigned(stage);
        if (enabled) frame.state.srgbReads |= bit;
        else frame.state.srgbReads &= ~bit;
    }

    void BindTexture(TextureStage_t stage, unsigned id) override
    {
        if (unsigned(stage) >= SlotCount) return;
        auto it = textures.find(id);
        auto &slot = frame.state.textures[stage];
        const unsigned layers = unsigned(stage) == Environment ? 6 : 1;
        slot = it != textures.end() && it->second->layers == layers &&
               (it->second->renderTarget || !it->second->levels[0].empty())
             ? it->second : nullptr;
        if (unsigned(stage) == Bump) frame.state.surface.flags[0] = slot ? 1 : 0;
        if (unsigned(stage) == SecondBase) frame.state.surface.flags[2] = slot ? 1 : 0;
    }

    void BindLightmap(TextureStage_t stage) override
    {
        auto &light = frame.state.textures[Lightmap];
        light.reset();
        if (shaderUtil) shaderUtil->BindLightmap(stage);
        frame.state.constants.params[0] = shaderUtil && light ?
            std::max(1.f, shaderUtil->GetConfig().overbright) : 1.f;
    }

    void Bind(IMaterial *mat) override
    {
        boundMaterial = mat != nullptr;
        ignoreDepth = mat && mat->GetMaterialVarFlag(MATERIAL_VAR_IGNOREZ);
        UpdateDepth();
        frame.skipMaterial = mat && mat->GetMaterialVarFlag(MATERIAL_VAR_NO_DRAW);
        BindVulkanMaterial(frame.skipMaterial ? nullptr : mat, frame.state, shaderUtil, materials);
    }

    VertexFormat_t ComputeVertexFormat(int, StateSnapshot_t *) const override
    {
        return VERTEX_POSITION | VERTEX_COLOR | VERTEX_NORMAL | VERTEX_TANGENT_S | VERTEX_TANGENT_T |
               VERTEX_TEXCOORD_SIZE(0, 2) | VERTEX_TEXCOORD_SIZE(1, 2) | VERTEX_TEXCOORD_SIZE(2, 2);
    }

    VertexFormat_t ComputeVertexUsage(int, StateSnapshot_t *) const override
    {
        // Model buffers use a fixed layout. Extra BSP UVs and tangent streams
        // are optional inputs, reconstructed from derivatives when absent.
        return VERTEX_POSITION | VERTEX_NORMAL | VERTEX_COLOR | VERTEX_TEXCOORD_SIZE(0, 2);
    }

    IMesh *CreateStaticMesh(uint64 format, const char *, IMaterial *material) override
    {
        if (material)
            return CreateStaticMesh(material, false);
        return format <= UINT32_MAX ? CreateStaticMesh(VertexFormat_t(format), false) : nullptr;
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
        if (width >= 640 && GetEnvironmentVariableA(FRAME_STATS_ENV, nullptr, 0))
        {
            const auto &maps = frame.shadows;
            unsigned tiles = 0;
            for (int i = 0; i < int(maps.control[0]) && maps.control[1] > 0; ++i)
                tiles += maps.sources[i].params[3] > 0 ? 1 : 6;
            Msg(FRAME_API_NAME " depth maps: %d lights, %u faces, quality %d, radius %.1f\n",
                int(maps.control[0]), tiles, int(maps.control[1]), maps.control[2]);
            unsigned casters = 0, shadows = 0, spots = 0;
            for (auto &set : frame.lights)
                for (auto &l : set.lights) if (l.colorType[3] == MATERIAL_LIGHT_SPOT) ++spots;
            unsigned skinned = 0, water = 0, offscreen = 0, mirrors = 0, refracted = 0;
            unsigned waterWidth = 0, waterHeight = 0;
            auto rendered = [&](const std::shared_ptr<VulkanTexture> &tex) {
                return tex && tex->renderTarget && std::any_of(frame.draws.begin(), frame.draws.end(),
                    [&](const auto &d) { return d.indexCount && d.state.target == tex; });
            };
            unsigned normals = 0, directional = 0, reflections = 0, details = 0;
            unsigned copies = 0, shields = 0;
            for (const auto &draw : frame.draws)
            {
                if (draw.copyTo) ++copies;
                if (!draw.indexCount) continue;
                if (draw.state.refract) ++shields;
                const auto &s = draw.state.surface;
                if (draw.state.caster) ++casters;
                if (draw.state.shadow) ++shadows;
                if (s.skin[1]) ++skinned;
                if (draw.state.target) ++offscreen;
                if (draw.state.water)
                {
                    ++water;
                    if (rendered(draw.state.textures[WaterReflection])) ++mirrors;
                    const auto &view = draw.state.textures[WaterRefraction];
                    if (rendered(view))
                    {
                        ++refracted;
                        waterWidth = view->width;
                        waterHeight = view->height;
                    }
                    continue;
                }
                if (s.flags[3] == DiffusePass && draw.state.textures[Detail]) ++details;
                if (s.flags[3] == ReflectionPass) ++reflections;
                else if (s.flags[3] == DiffusePass && s.flags[0])
                {
                    ++normals;
                    const auto &page = draw.state.textures[Lightmap];
                    const auto &first = frame.vertices[draw.baseVertex + frame.indices[draw.firstIndex]];
                    if (page && page->width > 1 && first.lightStep > 0) ++directional;
                }
            }
            Msg(FRAME_API_NAME " lighting: %u lit, %u spot, %u caster, %u shadow, %u underwater (z %.1f, fog %.1f..%.1f)\n",
                unsigned(frame.lights.size()), spots, casters, shadows, unsigned(frame.composite != SIZE_MAX),
                scene.height, scene.start, scene.end);
            Msg(FRAME_API_NAME " scene: %u skinned draws, %u water (%u planar, %u refraction), %u offscreen draws\n",
                skinned, water, mirrors, refracted, offscreen);
            Msg(FRAME_API_NAME " filtering: %dx, water refraction %ux%u, enhanced %d\n",
                frame.anisotropy, waterWidth, waterHeight, int(frame.enhancedWater));
            Msg(FRAME_API_NAME " framebuffer: %u copies, %u refractive draws\n", copies, shields);
            Msg(FRAME_API_NAME " capture: %u normal mapped (%u directional), %u reflection, %u detail draws\n",
                normals, directional, reflections, details);
        }
        try
        {
            VulkanPostProcess post(frame, bw, bh, fxaa, ssao, bloom);
            if (width >= 640 && GetEnvironmentVariableA(FRAME_STATS_ENV, nullptr, 0))
                Msg(FRAME_API_NAME " post: FXAA %d, SSAO %.2f, begin %d, draws %u, bloom %.2f\n", int(fxaa),
                    frame.occlusion ? ssao : 0.f, int(frame.postBegin), unsigned(frame.draws.size()),
                    frame.postBegin != SIZE_MAX && frame.bloom.back() ? bloom : 0.f);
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
            Warning(FRAME_API_NAME " ReadPixels: %s\n", error.what());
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
        if (!frame.validTarget || (!clearColor && !clearDepth)) return;
        const auto &s = frame.state;
        int bw, bh;
        GetWindowSize(bw, bh);
        if (!frame.hasOffscreen && !s.target && clearColor && s.x == 0 && s.y == 0 && s.width == bw && s.height == bh &&
            (clearDepth || frame.draws.empty()))
        {
            background = color;
            frame.Clear();
            return;
        }
        // Preserve earlier draws across a depth-only clear (skybox -> world).
        frame.draws.push_back({VulkanPrimitive::Count, 0, 0, 0, s, clearColor, clearDepth, color});
    }

    void SwapBuffers() override { Present(); }

    void Present() override
    {
        if (!active)
        {
            frame.experimental = false;
            frame.shadows = {};
            frame.Clear();
            return;
        }
        try
        {
            int width, height;
            GetBackBufferDimensions(width, height);
            VulkanPostProcess post(frame, width, height, fxaa, ssao, bloom);
            renderer->Present(background, frame);
            auto &s = frame.state;
            if (!s.x && !s.y && s.width == width && s.height == height)
                GetBackBufferDimensions(s.width, s.height);
        }
        catch (const std::exception &error)
        {
            active = false;
            Warning(FRAME_API_NAME " SwapBuffers: %s\n", error.what());
        }
        frame.experimental = false;
        frame.shadows = {};
        frame.Clear();
    }
};

CFrameShaderAPI shaderAPI;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderDeviceMgr, IShaderDeviceMgr, SHADER_DEVICE_MGR_INTERFACE_VERSION, shaderDeviceMgr)
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderAPI, IShaderDevice, SHADER_DEVICE_INTERFACE_VERSION, shaderAPI)

EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderAPI, IVulkanLights, VULKAN_LIGHTS_VERSION, shaderAPI)
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderAPI, IWaterRenderTargetConfig, WATER_RENDER_TARGET_CONFIG_VERSION, shaderAPI)
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderAPI, IShaderAPI, SHADERAPI_INTERFACE_VERSION, shaderAPI)
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CFrameShaderAPI, IMaterialSystemHardwareConfig,
                                  MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, shaderAPI)
}

void VulkanMeshSubmitted(VulkanPrimitive topology, int count)
{
    stats.Submitted(topology, count);
}
