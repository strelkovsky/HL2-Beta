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
};
static_assert(sizeof(VulkanVertex) == 16);

enum class VulkanPrimitive { Points, Lines, Triangles, TriangleStrip, Count };

void VulkanMeshSubmitted(VulkanPrimitive topology, int count);

enum class VulkanDepth { LessEqual, Equal, Disabled, Count };

struct VulkanConstants
{
    // Source's row-major row-vector convention is the transpose of GLSL's.
    // The byte layout of Model * View * Projection is already correct for mat4.
    std::array<float, 16> mvp{};
    std::array<float, 4> tint{1, 1, 1, 0};
};
static_assert(sizeof(VulkanConstants) == 80);

struct VulkanDrawState
{
    VulkanConstants constants;
    int x = 0, y = 0, width = 0, height = 0;
    float minDepth = 0, maxDepth = 1;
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
    };

    VulkanDrawState state;
    bool backBuffer = true;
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
    }
};

// Keep Vulkan-Hpp and Win32 headers out of the Source interfaces.
class VulkanRenderer
{
public:
    struct Adapter
    {
        char name[256];
        unsigned int vendor, device, driver;
    };

    VulkanRenderer(int adapter);
    ~VulkanRenderer();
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
