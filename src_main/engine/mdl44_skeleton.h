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
        const size_t headerSize = 164, boneSize = 216, maxBones = 128;
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(data,size,headerSize,header)) return false;
        const size_t length=static_cast<size_t>(header.length);
        const uint32_t count=static_cast<uint32_t>(header.numbones), offset=static_cast<uint32_t>(header.boneindex);
        if ( count > maxBones || offset > length || count > (length - offset) / boneSize ) return false;
        Skeleton parsed; parsed.checksum = static_cast<uint32_t>(header.checksum); parsed.owner=owner;
        parsed.bones=Studio44::BoneTable(data+offset,count);
        // Use the common bounded studio reader for names, parents and
        // bone-relative surface properties before exposing any record views.
        for (uint32_t i=0;i<count;++i)
        {
            Studio44::bone_t checked; const char *name=NULL,*surface=NULL;
            if (!Studio44::Bone(data,size,header,static_cast<int>(i),checked,name,surface)) return false;
        }
        for ( size_t i = 0; i < parsed.bones.size(); ++i )
        {
            int32_t parent = parsed.bones[i].Parent();
            size_t depth = 0;
            while ( parent != -1 )
            {
                if ( ++depth > parsed.bones.size() ) return false;
                parent = parsed.bones[parent].Parent();
            }
        }
        output = parsed;
        return true;
    }
}
#endif
