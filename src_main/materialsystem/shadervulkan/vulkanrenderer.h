#pragma once

#include <array>
#include <memory>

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
    void Present(const std::array<float, 4> &clearColor);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
