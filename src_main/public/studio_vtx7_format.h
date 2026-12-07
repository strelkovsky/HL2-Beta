// Packed VTX 7 records, based on the SE2007 optimized model format.
#ifndef STUDIO_VTX7_FORMAT_H
#define STUDIO_VTX7_FORMAT_H

#include <cstddef>
#include <cstdint>

namespace Vtx7
{
    enum StripGroupFlags { STRIPGROUP_IS_FLEXED = 0x01, STRIPGROUP_IS_HWSKINNED = 0x02, STRIPGROUP_IS_DELTA_FLEXED = 0x04 };
#pragma pack(push, 1)
    struct Vertex
    {
        uint8_t boneWeightIndex[3];
        uint8_t numBones;
        uint16_t origMeshVertID;
        int8_t boneID[3];
    };

    struct FileHeader
    {
        int32_t version, vertCacheSize;
        uint16_t maxBonesPerStrip, maxBonesPerTri;
        int32_t maxBonesPerVert, checksum, numLODs, materialReplacementListOffset, numBodyParts, bodyPartOffset;
    };
    struct BodyPart { int32_t numModels, modelOffset; };
    struct Model { int32_t numLODs, lodOffset; };
    struct ModelLod { int32_t numMeshes, meshOffset; float switchPoint; };
    struct Mesh { int32_t numStripGroups, stripGroupOffset; uint8_t flags; };
    struct StripGroup
    {
        int32_t numVerts, vertOffset, numIndices, indexOffset, numStrips, stripOffset;
        uint8_t flags;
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

    static_assert( sizeof(FileHeader) == 36 && offsetof(FileHeader, bodyPartOffset) == 32, "VTX 7 header layout" );
    static_assert( sizeof(BodyPart) == 8 && sizeof(Model) == 8 && sizeof(ModelLod) == 12, "VTX 7 hierarchy layout" );
    static_assert( sizeof(Mesh) == 9 && sizeof(StripGroup) == 25, "VTX 7 mesh layout" );
    static_assert( sizeof(Vertex) == 9 && offsetof(Vertex, boneID) == 6, "VTX 7 vertex layout" );
    static_assert( sizeof(BoneStateChange) == 8, "VTX 7 bone state layout" );
    static_assert( sizeof(Strip) == 27 && offsetof(Strip, boneStateChangeOffset) == 23, "VTX 7 strip layout" );
}
#endif
