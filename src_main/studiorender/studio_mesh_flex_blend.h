// Flex vertex accumulation used by StudioRender; ramp matches SE2007.
#ifndef STUDIO_MESH_FLEX_BLEND_H
#define STUDIO_MESH_FLEX_BLEND_H
#include "studio_mesh_flex.h"
#include "studio_mesh_source.h"
#include <vector>
#include <cmath>
namespace StudioMeshFlexBlend
{
    inline float Ramp(const float target[4], float value)
    {
        if (value<=target[0] || value>=target[3]) return 0;
        if (value<target[1]) return (value-target[0])/(target[1]-target[0]);
        if (value>target[2]) return (target[3]-value)/(target[3]-target[2]);
        return 1;
    }
    inline bool Build(const IStudioMeshFlexSource &source, std::vector<StudioMeshVertexDelta> &out)
    {
        std::vector<StudioMeshVertexDelta> result(source.VertexCount());
        for (unsigned int i=0;i<source.FlexCount();++i)
        {
            StudioMeshFlex flex={};
            if (!source.Flex(i,flex) || (flex.deltaCount && !flex.deltas) ||
                !std::isfinite(flex.leftWeight) || !std::isfinite(flex.rightWeight)) return false;
            for (int j=0;j<4;++j)
                if (!std::isfinite(flex.target[j]) || (j && flex.target[j]<flex.target[j-1])) return false;
            if (flex.hasDelayedWeights && (!std::isfinite(flex.delayedLeftWeight) || !std::isfinite(flex.delayedRightWeight))) return false;
            const float left=Ramp(flex.target,flex.leftWeight), right=Ramp(flex.target,flex.rightWeight);
            const float delayedLeft=flex.hasDelayedWeights ? Ramp(flex.target,flex.delayedLeftWeight) : left;
            const float delayedRight=flex.hasDelayedWeights ? Ramp(flex.target,flex.delayedRightWeight) : right;
            for (unsigned int j=0;j<flex.deltaCount;++j)
            {
                const StudioFlexVertexDelta &delta=flex.deltas[j];
                if (delta.index>=result.size()) return false;
                const float side=delta.side/255.0f, speed=delta.speed/255.0f;
                const float weight=(left*speed+delayedLeft*(1-speed))*(1-side)+
                    side*(right*speed+delayedRight*(1-speed));
                for (int axis=0;axis<3;++axis)
                {
                    if (!std::isfinite(delta.position[axis]) || !std::isfinite(delta.normal[axis])) return false;
                    result[delta.index].position[axis]+=weight*delta.position[axis];
                    result[delta.index].normal[axis]+=weight*delta.normal[axis];
                }
            }
        }
        out.swap(result); return true;
    }
}
#endif
