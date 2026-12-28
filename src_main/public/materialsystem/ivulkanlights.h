#pragma once

// Optional engine -> Vulkan interface. Other ShaderAPI implementations keep
// the standard dynamic lightmap path and do not need to implement this ABI.
#define VULKAN_LIGHTS_VERSION "VulkanLights001"

struct VulkanLightSource
{
    float position[3], range;
    float color[3], attenuation;
    float direction[3], outerCos;
    float innerCos;
    int world, models;
};

class IVulkanLights
{
public:
    enum { MaxLights = 4 };
    virtual void SubmitLights(const VulkanLightSource *lights, int count,
                              int quality, float radius) = 0;
};
