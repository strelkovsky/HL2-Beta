#pragma once

// Optional shader API extension. Leave the caller's defaults unchanged
// when the active renderer uses the original square water targets.
#define WATER_RENDER_TARGET_CONFIG_VERSION "WaterRenderTargetConfig001"

class IWaterRenderTargetConfig
{
public:
    virtual void GetWaterTargetSize(int fbWidth, int fbHeight, int &width, int &height) const = 0;
};
