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

struct VulkanFrame
{
    struct Draw
    {
        VulkanPrimitive primitive;
        int baseVertex;
        uint32_t firstIndex, indexCount;
    };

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
