// Packed VTX 7 records, based on the SE2007 optimized model format.
#ifndef ENGINE_VTX7_FORMAT_H
#define ENGINE_VTX7_FORMAT_H

#include <cstddef>
#include <cstdint>

namespace Vtx7
{
#pragma pack(push, 1)
    struct Vertex
    {
        uint8_t boneWeightIndex[3];
        uint8_t numBones;
        uint16_t origMeshVertID;
        int8_t boneID[3];
    };

    struct BoneStateChange
    {
        int32_t hardwareID;
        int32_t newBoneID;
    };

    struct Strip
    {
        int32_t numIndices, indexOffset;
        int32_t numVerts, vertOffset;
        int16_t numBones;
        uint8_t flags;
        int32_t numBoneStateChanges, boneStateChangeOffset;
    };
#pragma pack(pop)

    static_assert( sizeof(Vertex) == 9 && offsetof(Vertex, boneID) == 6, "VTX 7 vertex layout" );
    static_assert( sizeof(BoneStateChange) == 8, "VTX 7 bone state layout" );
    static_assert( sizeof(Strip) == 27 && offsetof(Strip, boneStateChangeOffset) == 23, "VTX 7 strip layout" );
}
#endif
