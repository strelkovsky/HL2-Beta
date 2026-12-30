#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// The bytes written by CMeshBuilder::Color4ub are in BGRA order.
struct VulkanVertex
{
    float position[3]{};
    unsigned char bgra[4]{255, 255, 255, 255};
    float uv[2]{}, lightUV[2]{};
    float normal[3]{}, tangent[4]{}, bitangent[3]{}, lightStep = 0;
    float weights[2]{};
    uint8_t bones[4]{};
};
static_assert(sizeof(VulkanVertex) == 88);

enum class VulkanPrimitive { Points, Lines, Triangles, TriangleStrip, Count };

void VulkanMeshSubmitted(VulkanPrimitive topology, int count);

enum class VulkanDepth { LessEqual, Equal, Disabled, Count };

enum class VulkanBlend { Opaque, Alpha, Additive, Modulate2x, Premultiplied, Count };

// MaterialSystem owns VTF decoding. Keep its mip chain so device recreation
// can restore images and a queued draw survives deletion/reuse of a texture ID.
struct VulkanTexture
{
    enum class Compression { None, BC1, BC2, BC3 };
    Compression compression = Compression::None;
    int signedChannels = 0; // V8U8 or Q8W8V8U8 displacement textures
    uint32_t width, height, layers;
    std::vector<std::vector<uint8_t>> levels;
    uint64_t revision = 0;
    bool renderTarget = false, shadowAtlas = false, postTarget = false;
    bool clampS = false, clampT = false;
    bool minPoint = false, magPoint = false, mipmapped = true, trilinear = true;
    VulkanTexture(uint32_t w, uint32_t h, size_t count, bool cube = false)
        : width(w), height(h), layers(cube ? 6u : 1u), levels(count) {}
};

struct VulkanConstants
{
    // Source's row-major row-vector convention is the transpose of GLSL's.
    // The byte layout of Model * View * Projection is already correct for mat4.
    std::array<float, 16> mvp{};
    std::array<float, 4> tint{1, 1, 1, 1};
    // Lightmap scale, alpha threshold, vertex RGB and vertex alpha weights.
    std::array<float, 4> params{1, 0, 1, 1};
    std::array<float, 4> transformS{1, 0, 0, 0}, transformT{0, 1, 0, 0};
};
static_assert(sizeof(VulkanConstants) == 128);

// std430 storage buffer, indexed by firstInstance. Each row occupies 16 bytes.
struct VulkanSurface
{
    using Row = std::array<float, 4>;
    std::array<float, 16> model{};
    Row eye{};
    Row bumpS{1, 0, 0, 0}, bumpT{0, 1, 0, 0};
    Row maskS{1, 0, 0, 0}, maskT{0, 1, 0, 0};
    Row envTint{1, 1, 1, 1}; // RGB, Fresnel minimum
    Row envControl{0, 1, 0, 0}; // contrast, saturation, cube only, show normals
    Row selfTint{1, 1, 1, 0}; // RGB, self illumination enabled
    Row detail{4, 1, 2, 0}; // scale, blend factor, gain, inline modulation
    // Normal map type, material flags, second base (1 vertex, 2 lightmap, 3 multiply), pass number.
    std::array<uint32_t, 4> flags{};
    std::array<uint32_t, 4> skin{}; // palette offset, influence count, water inputs, lighting index + 1
    Row clip{}; // world height, clip direction, projection Z coefficients
    Row reflectTint{1, 1, 1, 0}, refractTint{1, 1, 1, 0}; // RGB, distortion
    Row waterFog{0.04f, 0.1f, 0.12f, 0}; // RGB, water depth
    Row viewport{};
    Row raster{}; // constant bias in normalized depth, slope bias
    Row base2S{1, 0, 0, 0}, base2T{0, 1, 0, 0};
    Row fogColor{}, fogParams{}; // start, end, water height, mode (0 off, 1 range, 2 below plane)
};
static_assert(sizeof(VulkanSurface) == 25 * 16);

enum VulkanSlot { Base, Lightmap, Bump, Environment, Mask, Detail, SecondBase, SlotCount,
                  WaterReflection = Mask, WaterRefraction = Detail };
enum VulkanPass { DiffusePass, DetailPass, ReflectionPass, WaterPass, ShadowPass, ShadowBuildPass, UnderwaterPass, ModelShadowPass, RefractPass,
                  OcclusionPass, ResolvePass, BloomExtractPass, BloomHorizontalPass, BloomVerticalPass };

// std430 binding 10. Only lit draws need an entry.
struct VulkanLighting
{
    using Row = VulkanSurface::Row;
    struct Light
    {
        Row colorType{}, originRange{}, directionPower{}, attenuationCone{}, outer{};
    };
    std::array<Row, 6> ambient{};
    std::array<Light, 4> lights{};
};
static_assert(sizeof(VulkanLighting) == 26 * 16);

// std430 binding 12. Each point light owns six square tiles, a spotlight
// needs only the first tile of its row. Matrices use Source world coordinates.
struct VulkanShadowData
{
    static constexpr uint32_t Tile = 512, Columns = 6, Rows = 4;
    using Row = VulkanSurface::Row;
    struct Source { Row originRange, colorAttenuation, directionCone, params; };
    Row control{}; // count, quality, filter radius, tile resolution
    std::array<Source, Rows> sources{};
    std::array<std::array<float, 16>, Columns * Rows> projection{};
};
static_assert(sizeof(VulkanShadowData) == 16 + 4 * 64 + 24 * 64);

struct VulkanDrawState
{
    VulkanConstants constants;
    VulkanSurface surface;
    std::array<std::shared_ptr<VulkanTexture>, SlotCount> textures;
    VulkanBlend blend = VulkanBlend::Opaque;
    uint32_t srgbReads = 0; // one bit per sampled texture stage
    float spriteBlend = 0;
    bool noFog = false;
    bool cullModel = false, reverseCull = false;
    bool lit = false, caster = false, modelShadow = false;
    bool useLightmap = false, water = false, shadow = false, refract = false;
    std::shared_ptr<VulkanTexture> target;
    int x = 0, y = 0, width = 0, height = 0;
    float minDepth = 0, maxDepth = 1;
    float projectionX = 0, projectionY = 0;
    bool perspective = false;
    VulkanDepth depth = VulkanDepth::LessEqual;
};

struct VulkanFrame
{
    struct Draw
    {
        VulkanPrimitive primitive;
        int baseVertex;
        uint32_t firstIndex, indexCount;
        VulkanDrawState state;
        bool clearColor = false, clearDepth = false;
        std::array<float, 4> clearValue{};
        std::shared_ptr<VulkanTexture> copyTo; // ordered CopyRenderTargetToTexture
    };

    VulkanDrawState state;
    using Matrix = std::array<float, 16>;
    std::array<Matrix, 53> bones{};
    std::vector<Matrix> palettes;
    Matrix viewProjection{};
    VulkanShadowData shadows{};
    VulkanLighting lighting{};
    std::vector<VulkanLighting> lights;
    std::shared_ptr<VulkanTexture> scene;
    size_t composite = SIZE_MAX;
    std::shared_ptr<VulkanTexture> postScene, occlusion;
    std::array<std::shared_ptr<VulkanTexture>, 3> bloom; // highlights, horizontal, vertical
    size_t postBegin = SIZE_MAX;
    bool underwater = false, experimental = false;
    bool enhancedWater = false;
    int anisotropy = 1;
    VulkanSurface::Row fogColor{}, fogParams{};
    int influences = 0;
    float projectionZ = 0, projectionW = 0;
    float clipHeight = 0, clipDirection = 0;
    bool validTarget = true;
    bool hasOffscreen = false;
    bool skipMaterial = false;
    std::vector<VulkanVertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<Draw> draws;
    uint64_t serial = 1;

    void Clear()
    {
        ++serial;
        vertices.clear();
        indices.clear();
        draws.clear();
        palettes.clear();
        lights.clear();
        underwater = false;
        composite = SIZE_MAX;
        hasOffscreen = false;
    }
};

// These flags are part of the shared mesh shader ABI. Choose them only
// after discovering which render targets actually have producers this frame.
template<class Cache>
inline VulkanSurface FrameSurface(const VulkanFrame &frame, const VulkanDrawState &s, const Cache &cache)
{
    auto surface = s.surface;
    if (s.useLightmap && frame.shadows.control[0] > 0) surface.flags[1] |= 16;
    if (s.shadow && cache.Resolve(s, Base) == cache.white) surface.flags[2] = 1;
    if (s.water)
    {
        if (cache.targets.count(s.textures[WaterReflection].get())) surface.skin[2] |= 1;
        if (cache.targets.count(s.textures[WaterRefraction].get())) surface.skin[2] |= 2;
        if (s.textures[Environment]) surface.skin[2] |= 4;
    }
    return surface;
}

// The two DLLs share Source mesh/material submission and the frame ABI.
// Each links its own implementation, with no graphics API headers here.
#ifdef SHADERAPIDX12
#define FRAME_API_NAME "DX12"
#define FRAME_API_DLL "shaderapidx12"
#define FRAME_STATS_ENV "HL2_DX12_STATS"
#else
#define FRAME_API_NAME "Vulkan"
#define FRAME_API_DLL "shaderapivulkan"
#define FRAME_STATS_ENV "HL2_VULKAN_STATS"
#endif
class FrameRenderer
{
public:
    struct Adapter
    {
        char name[256];
        unsigned int vendor, device, driver;
        bool compressionBC;
        int maxAnisotropy;
        int videoMemoryBytes;
    };

    FrameRenderer(int adapter);
    ~FrameRenderer();
    int AdapterCount() const;
    const Adapter &AdapterInfo(int index) const;
    int SelectedAdapter() const;
    void SetWindow(void *window);
    void Dimensions(int &width, int &height) const;
    void Present(const std::array<float, 4> &clearColor, const VulkanFrame &frame);
    void ReadPixels(const std::array<float, 4> &clearColor, const VulkanFrame &frame,
                    int x, int y, int width, int height, unsigned char *bgra);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
