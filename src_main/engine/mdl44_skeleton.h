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
    // The inverse bind matrix remains in the retained MDL bone record.
    struct BoneMatrixView
    {
        const unsigned char *data;
        bool Read(float (&matrix)[3][4]) const
        {
            if (!data) return false;
            std::memcpy(matrix,data,sizeof(matrix));
            return true;
        }
    };
    struct Bone
    {
        const char *name; // Points into Skeleton::owner, or the caller-owned input.
        const unsigned char *record; // Validated 216-byte MDL bone record.
        BoneMatrixView poseToBone;
        // -2 is invalid: valid roots use -1.
        int Parent() const
        {
            if (!record) return -2;
            int32_t parent; std::memcpy(&parent,record+4,sizeof(parent)); return parent;
        }
        bool ReadFlags(int &flags) const
        {
            if (!record) return false;
            int32_t value; std::memcpy(&value,record+160,sizeof(value)); flags=value; return true;
        }
        bool ReadBindPose(float (&position)[3], float (&quaternion)[4]) const
        {
            if (!record) return false;
            std::memcpy(position,record+32,sizeof(position));
            std::memcpy(quaternion,record+44,sizeof(quaternion)); return true;
        }
        bool ReadRotation(float (&rotation)[3]) const
        {
            if (!record) return false;
            std::memcpy(rotation,record+60,sizeof(rotation)); return true;
        }
        bool ReadScale(bool rotation, float (&scale)[3]) const
        {
            if (!record) return false;
            std::memcpy(scale,record+(rotation ? 84 : 72),sizeof(scale)); return true;
        }
        bool ReadAlignment(float (&alignment)[4]) const
        {
            if (!record) return false;
            std::memcpy(alignment,record+144,sizeof(alignment)); return true;
        }
    };
    struct Skeleton
    {
        uint32_t checksum;
        std::shared_ptr<const StudioModelBuffer> owner;
        std::vector<Bone> bones;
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
        parsed.bones.reserve(count);
        for ( uint32_t i = 0; i < count; ++i )
        {
            const size_t base = offset + static_cast<size_t>(i) * boneSize;
            const int32_t relative = ReadI32(data, base);
            const int64_t namePos = static_cast<int64_t>(base) + relative;
            if ( namePos < 0 || static_cast<uint64_t>(namePos) >= length ) return false;
            const char *name = reinterpret_cast<const char *>(data + static_cast<size_t>(namePos));
            const char *end = static_cast<const char *>(std::memchr(name, 0, length - static_cast<size_t>(namePos)));
            if ( !end || end == name ) return false;
            Bone bone; bone.name=name; bone.record = data + base;
            const int parent=bone.Parent();
            if ( parent < -1 || parent >= static_cast<int32_t>(count) || parent == static_cast<int32_t>(i) ) return false;
            bone.poseToBone.data = data + base + 96;
            // As in SE2007, the surface-property offset is relative to the
            // bone record; it is not relative to the model header.
            const int32_t surfaceOffset=ReadI32(data,base+176);
            const int64_t surfacePos=static_cast<int64_t>(base)+surfaceOffset;
            if(surfacePos<0 || static_cast<uint64_t>(surfacePos)>=length) return false;
            const char *surface=reinterpret_cast<const char *>(data+static_cast<size_t>(surfacePos));
            const char *surfaceEnd=static_cast<const char *>(std::memchr(surface,0,length-static_cast<size_t>(surfacePos)));
            if(!surfaceEnd) return false;
            parsed.bones.push_back(bone);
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
