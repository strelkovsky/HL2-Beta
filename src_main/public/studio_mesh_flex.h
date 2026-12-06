// Borrowed, format-independent flex data for one selected studio mesh.
#ifndef STUDIO_MESH_FLEX_H
#define STUDIO_MESH_FLEX_H
#include <cstdint>
struct StudioFlexVertexDelta
{
    uint16_t index;
    uint8_t speed, side;
    float position[3], normal[3];
};
struct StudioMeshFlex
{
    float target[4], leftWeight, rightWeight;
    float delayedLeftWeight, delayedRightWeight;
    bool hasDelayedWeights;
    const StudioFlexVertexDelta *deltas;
    unsigned int deltaCount;
};
class IStudioMeshFlexSource
{
public:
    virtual unsigned int VertexCount() const = 0;
    virtual unsigned int FlexCount() const = 0;
    virtual bool Flex( unsigned int index, StudioMeshFlex &out ) const = 0;
};
#endif
