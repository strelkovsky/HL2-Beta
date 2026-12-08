// Validated skeleton metadata from retail MDL 44; no animation or rendering.
#ifndef ENGINE_MDL44_SKELETON_H
#define ENGINE_MDL44_SKELETON_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "../public/studio44.h"
#include "studio_model_buffer.h"
#include <memory>

namespace Mdl44Skeleton
{
    struct Skeleton
    {
        uint32_t checksum;
        std::shared_ptr<const StudioModelBuffer> owner;
        Studio44::BoneTable bones;
    };

    inline uint32_t ReadU32( const unsigned char *p, size_t at )
    { uint32_t value; std::memcpy( &value, p + at, sizeof(value) ); return value; }
    inline int32_t ReadI32( const unsigned char *p, size_t at )
    { int32_t value; std::memcpy( &value, p + at, sizeof(value) ); return value; }

    // Offsets and 216-byte bone records match the retail layout and Valve's
    // mstudiobone_t. On failure, leave the caller's skeleton unchanged.
    // Names borrow the input, or remain valid through the supplied owner.
    inline bool Parse( const unsigned char *data, size_t size, Skeleton &output,
                       const std::shared_ptr<const StudioModelBuffer> &owner = std::shared_ptr<const StudioModelBuffer>() )
    {
        if (owner && (owner->Data()!=data || owner->Size()!=size)) return false;
        Studio44::BoneTable bones; Studio44::studiohdr_t header;
        if (!Studio44::ReadBoneTable(data,size,bones) || !Studio44::ReadHeader(data,size,164,header)) return false;
        Skeleton parsed; parsed.checksum=static_cast<uint32_t>(header.checksum); parsed.owner=owner; parsed.bones=bones;
        output = parsed;
        return true;
    }
}
#endif
