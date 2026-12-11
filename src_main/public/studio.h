/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/




#ifndef STUDIO_H
#define STUDIO_H

// Versioned on-disk studio data and the legacy engine API share this header.
// Their layouts differ; never cast one header representation to the other.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace StudioFormat
{
    // The disk layout shared by the currently supported Source model versions.
    enum { MIN_VERSION = 44, MAX_VERSION = 48 };
    inline bool IsSupportedVersion(unsigned int version) { return version >= MIN_VERSION && version <= MAX_VERSION; }
    // Caller validates the containing span. memcpy permits unaligned MDL/ANI data.
    inline uint32_t ReadU32(const unsigned char *data,size_t offset)
    { uint32_t value; std::memcpy(&value,data+offset,sizeof(value)); return value; }
    inline int32_t ReadI32(const unsigned char *data,size_t offset)
    { int32_t value; std::memcpy(&value,data+offset,sizeof(value)); return value; }
    struct Header
    {
        int32_t id, version, checksum;
        char name[64];
        int32_t length;
        float eyeposition[3], illumposition[3], hull_min[3], hull_max[3], view_bbmin[3], view_bbmax[3];
        int32_t flags, numbones, boneindex, numbonecontrollers, bonecontrollerindex;
        int32_t numhitboxsets, hitboxsetindex, numlocalanim, localanimindex, numlocalseq, localseqindex;
        int32_t activitylistversion, eventsindexed;
        int32_t numtextures, textureindex, numcdtextures, cdtextureindex;
        int32_t numskinref, numskinfamilies, skinindex, numbodyparts, bodypartindex;
        int32_t numlocalattachments, localattachmentindex, numlocalnodes, localnodeindex, localnodenameindex;
        int32_t numflexdesc, flexdescindex, numflexcontrollers, flexcontrollerindex, numflexrules, flexruleindex;
        int32_t numikchains, ikchainindex, nummouths, mouthindex, numlocalposeparameters, localposeparamindex;
        int32_t surfacepropindex, keyvalueindex, keyvaluesize, numlocalikautoplaylocks, localikautoplaylockindex;
        float mass;
        int32_t contents, numincludemodels, includemodelindex;
        uint32_t virtualModel; // 32-bit runtime slot in the disk format, never dereference.
        int32_t szanimblocknameindex, numanimblocks, animblockindex;
        uint32_t animblockModel; // 32-bit runtime slot, never dereference.
        int32_t bonetablebynameindex;
        uint32_t vertexBase, indexBase; // 32-bit runtime slots, never dereference.
        uint8_t constdirectionallightdot, rootLOD, numAllowedRootLODs, unused;
        // Reserved in v44. SE2007 reuses part of this space in later versions;
        // do not interpret those newer fields in a retail v44 file.
        uint32_t reserved[7];

        // As in SE2007, the key-value block is relative to this header.
        // Check the available model bytes before exposing it as a C string.
        const char *KeyValueText(size_t available) const
        {
            if (length < 0 || static_cast<size_t>(length) > available ||
                keyvalueindex <= 0 || keyvaluesize <= 0) return NULL;
            const size_t total = static_cast<size_t>(length);
            const size_t offset = static_cast<size_t>(keyvalueindex);
            const size_t count = static_cast<size_t>(keyvaluesize);
            if (offset > total || count > total - offset) return NULL;
            const char *text = reinterpret_cast<const char *>(this) + offset;
            return *text && std::memchr(text, 0, count) ? text : NULL;
        }
    };
    static_assert(sizeof(Header)==408,"MDL 44 disk header layout");
    static_assert(offsetof(Header,length)==76,"MDL 44 length layout");
    static_assert(offsetof(Header,numbones)==156,"MDL 44 bone layout");
    static_assert(offsetof(Header,numlocalanim)==180,"MDL 44 animation layout");
    static_assert(offsetof(Header,numlocalseq)==188,"MDL 44 sequence layout");
    static_assert(offsetof(Header,numtextures)==204,"MDL 44 material layout");
    static_assert(offsetof(Header,numbodyparts)==232,"MDL 44 body layout");
    static_assert(offsetof(Header,numincludemodels)==336,"MDL 44 include layout");
    static_assert(offsetof(Header,numanimblocks)==352,"MDL 44 block layout");
    static_assert(offsetof(Header,animblockModel)==360,"MDL 44 anim block runtime slot");
    static_assert(offsetof(Header,bonetablebynameindex)==364,"MDL 44 bone table layout");
    static_assert(offsetof(Header,vertexBase)==368,"MDL 44 vertex runtime slot");
    static_assert(offsetof(Header,constdirectionallightdot)==376,"MDL 44 lighting layout");
    static_assert(offsetof(Header,reserved)==380,"MDL 44 reserved layout");

    // Retail v44 mstudiobone_t. String offsets are relative to the bone.
    struct bone_t
    {
        int32_t nameOffset, parent, controllers[6];
        float position[3], quaternion[4], rotation[3], positionScale[3], rotationScale[3];
        float poseToBone[3][4], alignment[4];
        int32_t flags, procedureType, procedureOffset, physicsBone, surfaceOffset, contents, reserved[8];
    };
    static_assert(sizeof(bone_t)==216,"MDL 44 bone layout");
    static_assert(offsetof(bone_t,physicsBone)==172,"MDL 44 physics bone layout");

    // Borrowed view of a validated bone record; its model buffer must remain pinned.
    struct BoneView
    {
        const unsigned char *record; // Validated 216-byte MDL bone record.
        // The name offset was checked when the record was parsed.
        const char *Name() const
        {
            if (!record) return NULL;
            int32_t offset; std::memcpy(&offset,record,sizeof(offset));
            return reinterpret_cast<const char *>(record)+offset;
        }
        // -2 is invalid: valid roots use -1.
        int Parent() const
        {
            if (!record) return -2;
            int32_t parent; std::memcpy(&parent,record+4,sizeof(parent)); return parent;
        }
        bool ReadPoseToBone(float (&matrix)[3][4]) const
        {
            if (!record) return false;
            std::memcpy(matrix,record+96,sizeof(matrix)); return true;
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

    // Indexed views over the bone array in a validated, pinned studio header.
    struct BoneTable
    {
        const unsigned char *records;
        size_t count, stride;
        BoneTable() : records(NULL),count(0),stride(sizeof(bone_t)) {}
        BoneTable(const unsigned char *data,size_t size,size_t recordStride=sizeof(bone_t))
            : records(data),count(size),stride(recordStride) {}
        size_t size() const { return count; }
        bool empty() const { return count==0; }
        BoneView operator[](size_t index) const
        {
            BoneView view={records && index<count ? records+index*stride : NULL}; return view;
        }
    };

    // Values are copied to avoid unaligned access. Returned strings borrow the
    // pinned model buffer and remain valid while its cache entry is retained.
    inline bool Bone(const unsigned char *bytes, size_t size, const Header &header, int index,
                     bone_t &bone, const char *&name, const char *&surface)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numbones<0 || header.numbones>128 || header.boneindex<0 || index<0 || index>=header.numbones) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.boneindex);
        if (start>length || static_cast<size_t>(header.numbones)>(length-start)/sizeof(bone_t)) return false;
        const size_t at=start+static_cast<size_t>(index)*sizeof(bone_t);
        bone_t record; std::memcpy(&record,bytes+at,sizeof(record));
        if (record.parent < -1 || record.parent>=header.numbones || record.parent==index) return false;
        const int64_t nameAt=static_cast<int64_t>(at)+record.nameOffset;
        const int64_t surfaceAt=static_cast<int64_t>(at)+record.surfaceOffset;
        if (nameAt<0 || surfaceAt<0 || static_cast<uint64_t>(nameAt)>=length || static_cast<uint64_t>(surfaceAt)>=length) return false;
        const char *boneName=reinterpret_cast<const char *>(bytes+static_cast<size_t>(nameAt));
        const char *boneSurface=reinterpret_cast<const char *>(bytes+static_cast<size_t>(surfaceAt));
        if (!*boneName || !std::memchr(boneName,0,length-static_cast<size_t>(nameAt)) ||
            !std::memchr(boneSurface,0,length-static_cast<size_t>(surfaceAt))) return false;
        bone=record; name=boneName; surface=boneSurface; return true;
    }

    // Activity selection uses the weight from the resolved sequence group.
    inline bool LocalSequenceActivityWeight(const unsigned char *bytes, size_t size, const Header &header,
                                            int index, int &weight)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numlocalseq<0 || header.localseqindex<0 || index<0 || index>=header.numlocalseq) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localseqindex), stride=212;
        if (start>length || static_cast<size_t>(header.numlocalseq)>(length-start)/stride) return false;
        int32_t value; std::memcpy(&value,bytes+start+static_cast<size_t>(index)*stride+20,sizeof(value));
        weight=value; return true;
    }

    // Blend times belong to the sequence's own header; preserve invalid
    // values here so callers can apply STUDIO_SNAP before validating them.
    inline bool LocalSequenceFade(const unsigned char *bytes, size_t size, const Header &header,
                                  int index, float &fadeIn, float &fadeOut)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numlocalseq<0 || header.localseqindex<0 || index<0 || index>=header.numlocalseq) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localseqindex), stride=212;
        if (start>length || static_cast<size_t>(header.numlocalseq)>(length-start)/stride) return false;
        const size_t at=start+static_cast<size_t>(index)*stride;
        float in,out; std::memcpy(&in,bytes+at+104,sizeof(in)); std::memcpy(&out,bytes+at+108,sizeof(out));
        fadeIn=in; fadeOut=out; return true;
    }

    // Sequence bounds are stored in the sequence's own MDL, including
    // sequences selected from a virtual model's included groups.
    inline bool LocalSequenceBounds(const unsigned char *bytes, size_t size, const Header &header,
                                    int index, float *mins, float *maxs)
    {
        if (!bytes || !mins || !maxs || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numlocalseq<0 || header.localseqindex<0 || index<0 || index>=header.numlocalseq) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localseqindex), stride=212;
        if (start>length || static_cast<size_t>(header.numlocalseq)>(length-start)/stride) return false;
        const size_t at=start+static_cast<size_t>(index)*stride;
        float low[3],high[3];
        std::memcpy(low,bytes+at+32,sizeof(low)); std::memcpy(high,bytes+at+44,sizeof(high));
        for (int i=0;i<3;++i) if (!std::isfinite(low[i]) || !std::isfinite(high[i]) || low[i]>high[i]) return false;
        std::memcpy(mins,low,sizeof(low)); std::memcpy(maxs,high,sizeof(high)); return true;
    }

    // Sequence labels and activity names belong to the sequence's own MDL,
    // which can be a model included by the root.
    inline bool LocalSequenceString(const unsigned char *bytes, size_t size, const Header &header,
                                    int index, bool activity, const char *&result)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size || header.numlocalseq<0 ||
            header.localseqindex<0 || index<0 || index>=header.numlocalseq) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localseqindex), stride=212;
        if (start>length || static_cast<size_t>(header.numlocalseq)>(length-start)/stride) return false;
        const size_t at=start+static_cast<size_t>(index)*stride;
        int32_t offset; std::memcpy(&offset,bytes+at+(activity ? 8 : 4),sizeof(offset));
        if (activity && !offset) { result=NULL; return true; }
        const int64_t pos=static_cast<int64_t>(at)+offset;
        if (pos<0 || static_cast<uint64_t>(pos)>=length) return false;
        const char *text=reinterpret_cast<const char *>(bytes+static_cast<size_t>(pos));
        if (!std::memchr(text,0,length-static_cast<size_t>(pos)) || (!activity && !*text)) return false;
        result=activity && !*text ? NULL : text; return true;
    }

    // SE2007 pTexture/pCdtexture/pSkinref equivalents with bounds checks.
    // Returned strings belong to bytes and expire with the model cache.
    inline bool TextureName(const unsigned char *bytes, size_t size, const Header &header,
                            int index, const char *&name)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numtextures<0 || header.textureindex<0 || index<0 || index>=header.numtextures) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.textureindex);
        const size_t recordSize=64;
        if (start>length || static_cast<size_t>(header.numtextures)>(length-start)/recordSize) return false;
        const size_t at=start+static_cast<size_t>(index)*recordSize;
        uint32_t offset; std::memcpy(&offset,bytes+at,sizeof(offset));
        if (offset>=length-at) return false;
        const char *text=reinterpret_cast<const char *>(bytes+at+offset);
        if (!std::memchr(text,0,length-at-offset)) return false;
        name=text; return true;
    }

    inline bool TexturePath(const unsigned char *bytes, size_t size, const Header &header,
                            int index, const char *&path)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numcdtextures<0 || header.cdtextureindex<0 || index<0 || index>=header.numcdtextures) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.cdtextureindex);
        if (start>length || static_cast<size_t>(header.numcdtextures)>(length-start)/sizeof(uint32_t)) return false;
        uint32_t offset; std::memcpy(&offset,bytes+start+static_cast<size_t>(index)*sizeof(offset),sizeof(offset));
        if (offset>=length) return false;
        const char *text=reinterpret_cast<const char *>(bytes+offset);
        if (!std::memchr(text,0,length-offset)) return false;
        path=text; return true;
    }

    inline bool SkinMaterial(const unsigned char *bytes, size_t size, const Header &header,
                             int family, int reference, uint16_t &material)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numtextures<0 || header.numskinref<0 || header.numskinfamilies<0 || header.skinindex<0 ||
            family<0 || family>=header.numskinfamilies || reference<0 || reference>=header.numskinref) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.skinindex);
        const size_t refs=static_cast<size_t>(header.numskinref), families=static_cast<size_t>(header.numskinfamilies);
        if (start>length || (families && refs>(length-start)/sizeof(uint16_t)/families)) return false;
        uint16_t value; std::memcpy(&value,bytes+start+(static_cast<size_t>(family)*refs+static_cast<size_t>(reference))*sizeof(value),sizeof(value));
        if (value>=header.numtextures) return false;
        material=value; return true;
    }

    // Hitbox-set names are relative to the set; retail v44 hitbox names
    // use an offset from the model header (unlike SE2007's newer format).
    struct hitboxset_t { int32_t nameOffset, count, hitboxOffset; };
    struct hitbox_t
    {
        int32_t bone, group;
        float mins[3], maxs[3];
        int32_t nameOffset, reserved[8];
    };
    static_assert(sizeof(hitboxset_t)==12,"MDL 44 hitbox set layout");
    static_assert(sizeof(hitbox_t)==68,"MDL 44 hitbox layout");

    // The returned name points into bytes and expires with the model cache.
    inline bool HitboxSet(const unsigned char *bytes, size_t size, const Header &header,
                          int index, const char *&name, int &boxCount)
    {
        if (!bytes || header.length < 0 || static_cast<size_t>(header.length) > size ||
            header.numhitboxsets < 0 || header.hitboxsetindex < 0 ||
            index < 0 || index >= header.numhitboxsets) return false;
        const size_t length=static_cast<size_t>(header.length);
        const size_t start=static_cast<size_t>(header.hitboxsetindex);
        const size_t count=static_cast<size_t>(header.numhitboxsets);
        if (start>length || count>(length-start)/sizeof(hitboxset_t)) return false;
        const size_t at=start+static_cast<size_t>(index)*sizeof(hitboxset_t);
        hitboxset_t set; std::memcpy(&set,bytes+at,sizeof(set));
        if (set.nameOffset<=0 || set.count<0 || set.hitboxOffset<0) return false;
        const size_t nameOffset=static_cast<size_t>(set.nameOffset);
        const size_t boxOffset=static_cast<size_t>(set.hitboxOffset);
        if (nameOffset>=length-at || boxOffset>length-at) return false;
        const char *text=reinterpret_cast<const char *>(bytes+at+nameOffset);
        if (!std::memchr(text,0,length-at-nameOffset) ||
            static_cast<size_t>(set.count)>(length-at-boxOffset)/sizeof(hitbox_t)) return false;
        name=text; boxCount=set.count; return true;
    }

    // Copy an individual record; its optional name remains owned by the cache.
    inline bool Hitbox(const unsigned char *bytes, size_t size, const Header &header,
                       int setIndex, int index, hitbox_t &out, const char *&name)
    {
        const char *setName; int count;
        if (!HitboxSet(bytes,size,header,setIndex,setName,count) || index<0 || index>=count) return false;
        const size_t length=static_cast<size_t>(header.length);
        const size_t setAt=static_cast<size_t>(header.hitboxsetindex)+static_cast<size_t>(setIndex)*sizeof(hitboxset_t);
        hitboxset_t set; std::memcpy(&set,bytes+setAt,sizeof(set));
        const size_t at=setAt+static_cast<size_t>(set.hitboxOffset)+static_cast<size_t>(index)*sizeof(hitbox_t);
        hitbox_t box; std::memcpy(&box,bytes+at,sizeof(box));
        if (box.bone<0 || box.bone>=header.numbones) return false;
        for (int i=0;i<3;++i)
            if (!std::isfinite(box.mins[i]) || !std::isfinite(box.maxs[i]) || box.mins[i]>box.maxs[i]) return false;
        const char *text="";
        if (box.nameOffset)
        {
            const int64_t nameAt=box.nameOffset;
            if (nameAt<0 || static_cast<uint64_t>(nameAt)>=length) return false;
            text=reinterpret_cast<const char *>(bytes+static_cast<size_t>(nameAt));
            if (!std::memchr(text,0,length-static_cast<size_t>(nameAt))) return false;
        }
        out=box; name=text; return true;
    }

    // Header surface-property names are relative to the MDL header.
    // The returned pointer expires when the model cache is released.
    inline bool SurfaceProperty(const unsigned char *bytes, size_t size, const Header &header, const char *&name)
    {
        if(!bytes || header.length<0 || static_cast<size_t>(header.length)>size || header.surfacepropindex<=0) return false;
        const size_t length=static_cast<size_t>(header.length), offset=static_cast<size_t>(header.surfacepropindex);
        if(offset>=length) return false;
        const char *text=reinterpret_cast<const char *>(bytes+offset);
        if(!std::memchr(text,0,length-offset)) return false;
        name=text; return true;
    }

    inline bool ValidVector(const float value[3])
    { return std::isfinite(value[0]) && std::isfinite(value[1]) && std::isfinite(value[2]); }
    inline bool Bounds(const Header &header, bool render, float mins[3], float maxs[3])
    {
        if (!mins || !maxs) return false;
        const bool hasView=header.view_bbmin[0]!=0 || header.view_bbmin[1]!=0 || header.view_bbmin[2]!=0 ||
                           header.view_bbmax[0]!=0 || header.view_bbmax[1]!=0 || header.view_bbmax[2]!=0;
        const float *lo=render && hasView ? header.view_bbmin : header.hull_min;
        const float *hi=render && hasView ? header.view_bbmax : header.hull_max;
        if(!ValidVector(lo) || !ValidVector(hi)) return false;
        for(int i=0;i<3;++i) if(lo[i]>hi[i]) return false;
        std::memcpy(mins,lo,3*sizeof(float)); std::memcpy(maxs,hi,3*sizeof(float));
        return true;
    }

    // Flex description names are relative to each 4-byte description record.
    // The returned name belongs to the model buffer and expires with it.
    inline bool FlexDescription(const unsigned char *bytes, size_t size, const Header &header,
                                int index, const char *&name)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numflexdesc<0 || header.flexdescindex<0 || index<0 || index>=header.numflexdesc) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.flexdescindex);
        if (start>length || static_cast<size_t>(header.numflexdesc)>(length-start)/sizeof(int32_t)) return false;
        const size_t at=start+static_cast<size_t>(index)*sizeof(int32_t);
        int32_t offset; std::memcpy(&offset,bytes+at,sizeof(offset));
        if (offset<=0 || static_cast<size_t>(offset)>=length-at) return false;
        const char *text=reinterpret_cast<const char *>(bytes+at+static_cast<size_t>(offset));
        if (!std::memchr(text,0,length-at-static_cast<size_t>(offset))) return false;
        name=text; return true;
    }

    // Controller records use the 56-byte SE2007 mstudiobonecontroller_t layout.
    struct bonecontroller_t
    {
        int32_t bone, type;
        float start, end;
        int32_t rest, inputfield, reserved[8];
    };
    static_assert(sizeof(bonecontroller_t)==56,"MDL 44 bone controller layout");
    static_assert(offsetof(bonecontroller_t,type)==4,"MDL 44 bone controller type offset");
    inline bool BoneController(const unsigned char *bytes, size_t size, const Header &header,
                               int index, bonecontroller_t &out)
    {
        if (!bytes || header.length < 0 || static_cast<size_t>(header.length)>size ||
            header.numbonecontrollers<0 || header.bonecontrollerindex<0 ||
            index<0 || index>=header.numbonecontrollers) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.bonecontrollerindex);
        if (start>length || static_cast<size_t>(header.numbonecontrollers)>(length-start)/sizeof(bonecontroller_t)) return false;
        bonecontroller_t value;
        std::memcpy(&value,bytes+start+static_cast<size_t>(index)*sizeof(value),sizeof(value));
        out=value; return true;
    }

    inline bool AttachmentTableValid(const Header &header)
    {
        if (header.length<0 || header.numlocalattachments<0 || header.localattachmentindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localattachmentindex);
        return start<=length && static_cast<size_t>(header.numlocalattachments)<=(length-start)/92;
    }

    // Attachment names are relative to their 92-byte records and belong to the MDL buffer.
    inline bool AttachmentName(const unsigned char *bytes, size_t size, const Header &header,
                               int index, const char *&out)
    {
        if (!bytes || !AttachmentTableValid(header) || static_cast<size_t>(header.length)>size ||
            index<0 || index>=header.numlocalattachments) return false;
        const size_t length=static_cast<size_t>(header.length);
        const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(index)*92;
        int32_t offset; std::memcpy(&offset,bytes+at,sizeof(offset));
        const int64_t nameAt=static_cast<int64_t>(at)+offset;
        if (nameAt<0 || static_cast<uint64_t>(nameAt)>=length) return false;
        const char *name=reinterpret_cast<const char *>(bytes+static_cast<size_t>(nameAt));
        if (!std::memchr(name,0,length-static_cast<size_t>(nameAt))) return false;
        out=name; return true;
    }

    inline int MatchingAttachments(const unsigned char *bytes, size_t size, const Header &header,
                                   const char *substring, int *out, unsigned int capacity)
    {
        if (!bytes || !substring || (capacity && !out) || !AttachmentTableValid(header) ||
            static_cast<size_t>(header.length)>size) return 0;
        int count=0;
        for (int i=0;i<header.numlocalattachments;++i)
        {
            const char *name;
            if (!AttachmentName(bytes,size,header,i,name) || !std::strstr(name,substring)) continue;
            if (static_cast<unsigned int>(count)<capacity) out[count]=i;
            ++count;
        }
        return count;
    }

    // Flags are read from the same owning group as the local matrix.
    inline bool AttachmentFlags(const unsigned char *bytes, size_t size, const Header &header,
                                int index, int &out)
    {
        if (!bytes || !AttachmentTableValid(header) || static_cast<size_t>(header.length)>size ||
            index<0 || index>=header.numlocalattachments) return false;
        int32_t flags;
        const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(index)*92;
        std::memcpy(&flags,bytes+at+4,sizeof(flags));
        out=flags; return true;
    }

    // The local attachment matrix is relative to its bone, not the animated pose.
    // Records use the 92-byte retail v44/SE2007 mstudioattachment_t layout.
    inline bool AttachmentLocalTransform(const unsigned char *bytes, size_t size, const Header &header,
                                         int index, float *out)
    {
        if (!bytes || !out || !AttachmentTableValid(header) || static_cast<size_t>(header.length)>size ||
            index<0 || index>=header.numlocalattachments) return false;
        const size_t start=static_cast<size_t>(header.localattachmentindex);
        const size_t attachmentSize=92, matrixOffset=12;
        float local[12];
        std::memcpy(local,bytes+start+static_cast<size_t>(index)*attachmentSize+matrixOffset,sizeof(local));
        for (int i=0;i<12;++i) if (!std::isfinite(local[i])) return false;
        std::memcpy(out,local,sizeof(local)); return true;
    }

    // Bodypart names are relative to the 16-byte bodypart record.
    struct bodypart_t { int32_t nameOffset, modelCount, base, modelOffset; };
    static_assert(sizeof(bodypart_t)==16,"MDL 44 bodypart layout");

    // Relevant prefix of retail v44 mstudiomodel_t and mstudiomesh_t.
    // Opaque fields retain their on-disk sizes; runtime pointers are not used.
    struct model_t
    {
        char name[64]; int32_t type; float radius;
        int32_t meshCount, meshOffset, vertexCount, vertexOffset;
        uint8_t reserved[60];
    };
    struct mesh_t
    {
        int32_t material, modelOffset, vertexCount, vertexOffset;
        int32_t flexCount, flexOffset, materialType, materialParam, meshId;
        float center[3];
        uint32_t runtimeVertexData;
        int32_t lodVertexCount[8];
        uint8_t reserved[32];
    };
    static_assert(sizeof(model_t)==148 && offsetof(model_t,meshCount)==72 && offsetof(model_t,vertexCount)==80,"MDL 44 model layout");
    static_assert(sizeof(mesh_t)==116 && offsetof(mesh_t,vertexCount)==8 && offsetof(mesh_t,lodVertexCount)==52,"MDL 44 mesh layout");

    inline bool GeometryBodyPart(const unsigned char *bytes, size_t size, const Header &header,
                                 int index, bodypart_t &out)
    {
        if (!bytes || header.length<0 || static_cast<size_t>(header.length)>size ||
            header.numbodyparts<0 || header.bodypartindex<0 || index<0 || index>=header.numbodyparts) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.bodypartindex);
        if (start>length || static_cast<size_t>(header.numbodyparts)>(length-start)/sizeof(bodypart_t)) return false;
        const size_t at=start+static_cast<size_t>(index)*sizeof(bodypart_t);
        bodypart_t part; std::memcpy(&part,bytes+at,sizeof(part));
        if (part.modelCount<=0 || part.base<=0 || part.modelOffset<0 || static_cast<size_t>(part.modelOffset)>length-at) return false;
        const size_t models=at+static_cast<size_t>(part.modelOffset);
        if (static_cast<size_t>(part.modelCount)>(length-models)/sizeof(model_t)) return false;
        out=part; return true;
    }

    inline bool GeometryModel(const unsigned char *bytes, size_t size, const Header &header,
                              int body, int index, model_t &out)
    {
        bodypart_t part;
        if (!GeometryBodyPart(bytes,size,header,body,part) || index<0 || index>=part.modelCount) return false;
        const size_t length=static_cast<size_t>(header.length);
        const size_t at=static_cast<size_t>(header.bodypartindex)+static_cast<size_t>(body)*sizeof(bodypart_t)+
            static_cast<size_t>(part.modelOffset)+static_cast<size_t>(index)*sizeof(model_t);
        model_t model; std::memcpy(&model,bytes+at,sizeof(model));
        if (model.meshCount<0 || model.meshOffset<0 || model.vertexCount<0 || model.vertexOffset<0 ||
            static_cast<size_t>(model.meshOffset)>length-at) return false;
        const size_t meshes=at+static_cast<size_t>(model.meshOffset);
        if (static_cast<size_t>(model.meshCount)>(length-meshes)/sizeof(mesh_t)) return false;
        out=model; return true;
    }

    inline bool GeometryMesh(const unsigned char *bytes, size_t size, const Header &header,
                             int body, int modelIndex, int index, mesh_t &out)
    {
        bodypart_t part; model_t model;
        if (!GeometryBodyPart(bytes,size,header,body,part) || !GeometryModel(bytes,size,header,body,modelIndex,model) ||
            index<0 || index>=model.meshCount) return false;
        const size_t modelAt=static_cast<size_t>(header.bodypartindex)+static_cast<size_t>(body)*sizeof(bodypart_t)+
            static_cast<size_t>(part.modelOffset)+static_cast<size_t>(modelIndex)*sizeof(model_t);
        const size_t at=modelAt+static_cast<size_t>(model.meshOffset)+static_cast<size_t>(index)*sizeof(mesh_t);
        mesh_t mesh; std::memcpy(&mesh,bytes+at,sizeof(mesh));
        if (mesh.material<0 || mesh.vertexCount<0 || mesh.vertexOffset<0) return false;
        out=mesh; return true;
    }

    inline bool BodyPart(const unsigned char *bytes, size_t size, const Header &header,
                         int index, const char *&name, int &modelCount, int &base)
    {
        if (!bytes || header.length < 0 || static_cast<size_t>(header.length)>size ||
            header.numbodyparts<0 || header.bodypartindex<0 || index<0 || index>=header.numbodyparts) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.bodypartindex);
        if (start>length || static_cast<size_t>(header.numbodyparts)>(length-start)/sizeof(bodypart_t)) return false;
        const size_t at=start+static_cast<size_t>(index)*sizeof(bodypart_t);
        bodypart_t part; std::memcpy(&part,bytes+at,sizeof(part));
        if (part.nameOffset<=0 || part.modelCount<=0 || part.base<=0 ||
            static_cast<size_t>(part.nameOffset)>=length-at) return false;
        const char *text=reinterpret_cast<const char *>(bytes+at+static_cast<size_t>(part.nameOffset));
        if (!std::memchr(text,0,length-at-static_cast<size_t>(part.nameOffset))) return false;
        name=text; modelCount=part.modelCount; base=part.base; return true;
    }

    // Count vertices in every submodel, as in SE2007's static-prop stats.
    // Bodypart model offsets are relative to the bodypart record.
    inline bool VertexCount(const unsigned char *bytes, size_t size, const Header &header, int64_t &out)
    {
        if (!bytes || header.length < 0 || static_cast<size_t>(header.length) > size ||
            header.numbodyparts < 0 || header.bodypartindex < 0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.bodypartindex);
        const size_t modelSize=148, vertexCountOffset=80;
        if (start>length || static_cast<size_t>(header.numbodyparts)>(length-start)/sizeof(bodypart_t)) return false;
        int64_t total=0;
        for (int i=0; i<header.numbodyparts; ++i)
        {
            const size_t at=start+static_cast<size_t>(i)*sizeof(bodypart_t);
            bodypart_t part; std::memcpy(&part,bytes+at,sizeof(part));
            if (part.modelCount<0 || part.modelOffset<0 || static_cast<size_t>(part.modelOffset)>length-at) return false;
            const size_t models=at+static_cast<size_t>(part.modelOffset);
            if (static_cast<size_t>(part.modelCount)>(length-models)/modelSize) return false;
            for (int j=0; j<part.modelCount; ++j)
            {
                int32_t count;
                std::memcpy(&count,bytes+models+static_cast<size_t>(j)*modelSize+vertexCountOffset,sizeof(count));
                if (count<0 || total>INT64_MAX-count) return false;
                total+=count;
            }
        }
        out=total; return true;
    }

    inline int BodyGroupValue(int body, int modelCount, int base)
    { return body>=0 && modelCount>0 && base>0 ? (body/base)%modelCount : 0; }
    inline int SetBodyGroupValue(int body, int modelCount, int base, int value)
    {
        if(body<0 || modelCount<=0 || base<=0 || value<0 || value>=modelCount) return body;
        const int current=BodyGroupValue(body,modelCount,base);
        const int64_t result=static_cast<int64_t>(body)+static_cast<int64_t>(value-current)*base;
        return result>=0 && result<=INT32_MAX ? static_cast<int>(result) : body;
    }

    // Count bodygroup combinations using the v44 disk layout. Do not follow
    // offsets from a header without checking them against its declared length.
    inline bool BodyVariations(const unsigned char *bytes, size_t size, const Header &header, int &out)
    {
        if (!bytes || header.length < 0 || static_cast<size_t>(header.length) > size ||
            header.numbodyparts < 0 || header.bodypartindex < 0) return false;
        const size_t length = static_cast<size_t>(header.length);
        const size_t offset = static_cast<size_t>(header.bodypartindex);
        const size_t count = static_cast<size_t>(header.numbodyparts);
        const size_t bodypartSize = 16;
        if (offset > length || count > (length - offset) / bodypartSize) return false;
        int result = 1;
        for (size_t i = 0; i < count; ++i)
        {
            int32_t models;
            std::memcpy(&models, bytes + offset + i * bodypartSize + 4, sizeof(models));
            if (models <= 0 || result > INT32_MAX / models) return false;
            result *= models;
        }
        out = result;
        return true;
    }

    // Copy rather than cast: callers can provide unaligned, untrusted buffers.
    inline bool ReadHeader(const unsigned char *bytes, size_t size, size_t required, Header &out)
    {
        if (!bytes || required<80 || required>sizeof(out) || size<required || std::memcmp(bytes,"IDST",4)) return false;
        Header header={};
        // Read the fixed prefix first; never copy bytes outside the declared MDL.
        std::memcpy(&header,bytes,80);
        if(!IsSupportedVersion(static_cast<unsigned int>(header.version)) || header.length<0 || static_cast<size_t>(header.length)<required ||
           static_cast<size_t>(header.length)>size) return false;
        const size_t length=static_cast<size_t>(header.length);
        std::memcpy(&header,bytes,length<sizeof(header)?length:sizeof(header));
        out=header; return true;
    }

    // Validate the on-disk bone array and its parent graph before publishing
    // views. Input storage must outlive the returned table.
    inline bool ReadBoneTable(const unsigned char *data,size_t size,BoneTable &out)
    {
        Header header;
        if (!ReadHeader(data,size,164,header) || header.numbones<0 || header.numbones>128 || header.boneindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), count=static_cast<size_t>(header.numbones);
        const size_t offset=static_cast<size_t>(header.boneindex);
        if (offset>length || count>(length-offset)/sizeof(bone_t)) return false;
        BoneTable table(data+offset,count);
        for (size_t i=0;i<count;++i)
        {
            bone_t checked; const char *name=NULL,*surface=NULL;
            if (!Bone(data,size,header,static_cast<int>(i),checked,name,surface)) return false;
        }
        for (size_t i=0;i<count;++i)
        {
            int parent=table[i].Parent(); size_t depth=0;
            while (parent!=-1)
            {
                if (parent<0 || static_cast<size_t>(parent)>=count || ++depth>count) return false;
                parent=table[parent].Parent();
            }
        }
        out=table; return true;
    }
}


#ifdef _WIN32
#pragma once
#endif

#include "basetypes.h"
#include "vector2d.h"
#include "vector.h"
#include "vector4d.h"
#include "tier0/dbg.h"
#include "mathlib.h"


//-----------------------------------------------------------------------------
// forward declarations
//-----------------------------------------------------------------------------

class IMaterial;
class IMesh;

namespace OptimizedModel
{
	struct StripHeader_t;
}


/*
==============================================================================

STUDIO MODELS

Studio models are position independent, so the cache manager can move them.
==============================================================================
*/


// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!11
// FIXME!  Make sure and remote code to handle version 32 when rebuilding all models next.  
// Grep the codebase for STUDIO_VERSION to find.
// BRJ: 7/11/03: Remove contents fixup code in Studio_ConvertStudioHdrToNewVersion for version <=35 -> 36 that lies in the engine
// if you ever need to up the format + rebuild all models. Also remove the include of bspflags
// below
// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!11
#include "bspflags.h"

#define STUDIO_VERSION		37		// READ ABOVE!!!

#define MAXSTUDIOTRIANGLES	25000	// TODO: tune this
#define MAXSTUDIOVERTS		25000	// TODO: tune this
#define MAXSTUDIOSKINS		32		// total textures
#define MAXSTUDIOBONES		128		// total bones actually used
#define MAXSTUDIOBLENDS		32
#define MAXSTUDIOFLEXDESC	1024 //128
#define MAXSTUDIOFLEXCTRL	64
#define MAXSTUDIOPOSEPARAM	24
#define MAXSTUDIOBONECTRLS	4

#define MAXSTUDIOBONEBITS	7		// NOTE: MUST MATCH MAXSTUDIOBONES


struct mstudiodata_t
{
	int		count;
	int		offset;
};

#define STUDIO_PROC_AXISINTERP	1
#define STUDIO_PROC_QUATINTERP	2

struct mstudioaxisinterpbone_t
{
	int				control;// local transformation of this bone used to calc 3 point blend
	int				axis;	// axis to check
	Vector			pos[6];	// X+, X-, Y+, Y-, Z+, Z-
	Quaternion		quat[6];// X+, X-, Y+, Y-, Z+, Z-
};


struct mstudioquatinterpinfo_t
{
	float			inv_tolerance;	// 1 / radian angle of trigger influence
	Quaternion		trigger;	// angle to match
	Vector			pos;		// new position
	Quaternion		quat;		// new angle
};

struct mstudioquatinterpbone_t
{
	int				control;// local transformation to check
	int				numtriggers;
	int				triggerindex;
	inline mstudioquatinterpinfo_t *pTrigger( int i ) const { return  (mstudioquatinterpinfo_t *)(((byte *)this) + triggerindex) + i; };
};

// bones
struct mstudiobone_v30_31t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int		 			parent;		// parent bone
	int					bonecontroller[6];	// bone controller index, -1 == none
	// FIXME: remove the damn default value fields and put in pos
	float				value[6];	// default DoF values
	float				scale[6];   // scale for delta DoF values


	matrix3x4_t			poseToBone;
	Quaternion			qAlignment;

	int					flags;		// remove as appropriate
};


// bones
struct mstudiobone_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int		 			parent;		// parent bone
	int					bonecontroller[6];	// bone controller index, -1 == none
	// FIXME: remove the damn default value fields and put in pos
	float				value[6];	// default DoF values
	float				scale[6];   // scale for delta DoF values
	matrix3x4_t			poseToBone;
	Quaternion			qAlignment;
	int					flags;
	int					proctype;
	int					procindex;		// procedural rule
	mutable int			physicsbone;	// index into physically simulated bone
	inline void *pProcedure( ) const { if (procindex == 0) return NULL; else return  (void *)(((byte *)this) + procindex); };
	int					surfacepropidx;	// index into string tablefor property name
	inline char * const pszSurfaceProp( void ) const { return ((char *)this) + surfacepropidx; }
	Quaternion			quat;
	int					contents;		// See BSPFlags.h for the contents flags
	int					unused[3];		// remove as appropriate
};

#define BONE_CALCULATE_MASK			0x1F
#define BONE_PHYSICALLY_SIMULATED	0x01	// bone is physically simulated when physics are active
#define BONE_PHYSICS_PROCEDURAL		0x02	// procedural when physics is active
#define BONE_ALWAYS_PROCEDURAL		0x04	// bone is always procedurally animated
#define BONE_SCREEN_ALIGN_SPHERE	0x08	// bone aligns to the screen, not constrained in motion.
#define BONE_SCREEN_ALIGN_CYLINDER	0x10	// bone aligns to the screen, constrained by it's own axis.

#define BONE_USED_MASK				0x0003FF00
#define BONE_USED_BY_ANYTHING		0x0003FF00
#define BONE_USED_BY_HITBOX			0x00000100	// bone (or child) is used by a hit box
#define BONE_USED_BY_ATTACHMENT		0x00000200	// bone (or child) is used by an attachment point
#define BONE_USED_BY_VERTEX_MASK	0x0003FC00
#define BONE_USED_BY_VERTEX_LOD0	0x00000400	// bone (or child) is used by the toplevel model via skinned vertex
#define BONE_USED_BY_VERTEX_LOD1	0x00000800	
#define BONE_USED_BY_VERTEX_LOD2	0x00001000  
#define BONE_USED_BY_VERTEX_LOD3	0x00002000
#define BONE_USED_BY_VERTEX_LOD4	0x00004000
#define BONE_USED_BY_VERTEX_LOD5	0x00008000
#define BONE_USED_BY_VERTEX_LOD6	0x00010000
#define BONE_USED_BY_VERTEX_LOD7	0x00020000

#define BONE_USED_BY_ANYTHING_AT_LOD(lod) ( ( BONE_USED_BY_ANYTHING & ~BONE_USED_BY_VERTEX_MASK ) | ( BONE_USED_BY_VERTEX_LOD0 << lod ) )

#define MAX_NUM_LODS 8

#define BONE_TYPE_MASK				0x00F00000
#define BONE_FIXED_ALIGNMENT		0x00100000	// bone can't spin 360 degrees, all interpolation is normalized around a fixed orientation

#define BONE_USED_BY_VERTEX_VERSION_32			0x0400	// bone (or child) is used by skinned vertex
#define BONE_USED_BY_VERTEX_LOD2_VERSION_32 	0x0800	// ???? There will be N of these, maybe the LOD info returns the mask??
#define BONE_USED_BY_VERTEX_LOD3_VERSION_32 	0x1000  // FIXME: these are currently unassigned....
#define BONE_USED_BY_VERTEX_LOD4_VERSION_32		0x2000
#define BONE_FIXED_ALIGNMENT_VERSION_32			0x10000	// bone can't spin 360 degrees, all interpolation is normalized around a fixed orientation


// bone controllers
struct mstudiobonecontroller_t
{
	int					bone;	// -1 == 0
	int					type;	// X, Y, Z, XR, YR, ZR, M
	float				start;
	float				end;
	int					rest;	// byte index value at rest
	int					inputfield;	// 0-3 user set controller, 4 mouth
	char				padding[32];	// future expansion.
};

// intersection boxes
struct mstudiobbox_t
{
	int					bone;
	int					group;				// intersection group
	Vector				bbmin;				// bounding box
	Vector				bbmax;	
	int					szhitboxnameindex;	// offset to the name of the hitbox.
	char				padding[32];		// future expansion.

	char* pszHitboxName(void* pHeader)
	{
		if( szhitboxnameindex == 0 )
			return "";

// NJS: Just a cosmetic change, next time the model format is rebuilt, please use the NEXT_MODEL_FORMAT_REVISION.
// also, do a grep to find the corresponding #ifdefs.
#ifdef NEXT_MODEL_FORMAT_REVISION
		return ((char*)this) + szhitboxnameindex;
#else
		return ((char*)pHeader) + szhitboxnameindex;
#endif
	}
};

// demand loaded sequence groups
struct mstudioseqgroup_t
{
/*
	int					szlabelindex;	// textual name
	inline char * const pszLabel( void ) const { return ((char *)this) + szlabelindex; }
	int					sznameindex;	// file name
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	/* cache_user_t *//*	void *cache;	// cache index pointer
	int					data;			// hack for group 0
	char				padding[32];	// future expansion.*/

	int	szlabelindex;	// textual name
	inline char * const pszLabel( void ) const { return ((char *)this) + szlabelindex; }

	int	sznameindex;	// file name
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	
	int					cache;			// cache index in the shared model cache
	int					data;			// hack for group 0
};


// events
struct mstudioevent_t
{
	float				cycle;
	int					event;
	int					type;
	char				options[64];
};


// attachment
struct mstudioattachment_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int					type;
	int					bone;
	matrix3x4_t			local; // attachment point
};

#define IK_SELF 1
#define IK_WORLD 2
#define IK_GROUND 3
#define IK_RELEASE 4

struct mstudioikerror_t
{
	Vector		pos;
	Quaternion	q;
};

struct mstudioikrule_t
{
	int			index;

	int			type;
	int			chain;

	int			bone;

	int			slot;
	float		height;
	float		radius;
	float		floor;
	Vector		pos;
	Quaternion	q;

	float		flWeight;

	int			group; // match sub-sequence IK rules together

	int			iStart;
	int			ikerrorindex;
	inline mstudioikerror_t *pError( int i ) const { return  (mstudioikerror_t *)(((byte *)this) + ikerrorindex) + (i - iStart); };

	float		start;	// beginning of influence
	float		peak;	// start of full influence
	float		tail;	// end of full influence
	float		end;	// end of all influence

	float		commit;		// unused: frame footstep target should be committed
	float		contact;	// unused: frame footstep makes ground concact
	float		pivot;		// unused: frame ankle can begin rotation from latched orientation
	float		release;	// unused: frame ankle should end rotation from latched orientation
};


struct mstudioiklock_t
{
	int			chain;
	float		flPosWeight;
	float		flLocalQWeight;
};

// animation frames
union mstudioanimvalue_t
{
	struct 
	{
		byte	valid;
		byte	total;
	} num;
	short		value;
};

// per bone per animation DOF and weight pointers
struct mstudioanim_t
{
//	float			weight;		// bone influence
	int				flags;		// weighing options
	union
	{
		int				offset[6];	// pointers to animation 
		struct
		{
			float			pos[3];
			float			q[4];
		} pose;
	} u;
	inline mstudioanimvalue_t *pAnimvalue( int i ) const { return  (mstudioanimvalue_t *)(((byte *)this) + u.offset[i]); };
};

struct mstudioanimwrited_t
{
	int				flags;		// weighing options
	int				offset[6];	// pointers to animation 
	float			pos[3];
	float			q[4];
};


// per bone per animation DOF and weight pointers
struct mstudioanim3031_t
{
	float			weight;

	union
	{
		int			offset[6];	// pointers to animation 
	} u;

	inline mstudioanimvalue_t *pAnimvalue( int i ) const { return  (mstudioanimvalue_t *)(((byte *)this) + u.offset[i]); };
};

#define STUDIO_POS_ANIMATED		0x0001
#define STUDIO_ROT_ANIMATED		0x0002

struct mstudiomovement_t
{
	int					endframe;				
	int					motionflags;
	float				v0;			// velocity at start of block
	float				v1;			// velocity at end of block
	float				angle;		// YAW rotation at end of this blocks movement
	Vector				vector;		// movement vector relative to this blocks initial angle
	Vector				position;	// relative to start of animation???
};

struct mstudioanimdesc_v3031_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }

	float				fps;		// frames per second	
	int					flags;		// looping/non-looping flags

	int					numframes;

	// piecewise movement
	int					nummovements;
	int					movementindex;
	inline mstudiomovement_t * const pMovement( int i ) const { return (mstudiomovement_t *)(((byte *)this) + movementindex) + i; };

	Vector				bbmin;		// per animation bounding box
	Vector				bbmax;		

	int	animindex;		// mstudioanim_t pointer relative to start of mstudioanimdesc_t data
						// [bone][X, Y, Z, XR, YR, ZR]
	inline mstudioanim_t		*pAnim( int i ) const { return  (mstudioanim_t *)(((byte *)this) + animindex) + i; };
	inline mstudioanim3031_t	*pOldAnim( int i ) const { return  (mstudioanim3031_t *)(((byte *)this) + animindex) + i; };

	int					numikrules;
	int					ikruleindex;
	inline mstudioikrule_t *pIKRule( int i ) const { return (mstudioikrule_t *)(((byte *)this) + ikruleindex) + i; };

//	int					unused[8];		// remove as appropriate
};

struct mstudioanimdesc_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }

	float				fps;		// frames per second	
	int					flags;		// looping/non-looping flags

	int					numframes;

	// piecewise movement
	int					nummovements;
	int					movementindex;
	inline mstudiomovement_t * const pMovement( int i ) const { return (mstudiomovement_t *)(((byte *)this) + movementindex) + i; };

	Vector				bbmin;		// per animation bounding box
	Vector				bbmax;		

	int	animindex;		// mstudioanim_t pointer relative to start of mstudioanimdesc_t data
						// [bone][X, Y, Z, XR, YR, ZR]
	inline mstudioanim_t		*pAnim( int i ) const { return  (mstudioanim_t *)(((byte *)this) + animindex) + i; };

	int					numikrules;
	int					ikruleindex;
	inline mstudioikrule_t *pIKRule( int i ) const { return (mstudioikrule_t *)(((byte *)this) + ikruleindex) + i; };

	int					unused[8];		// remove as appropriate
};

struct mstudioikrule_t;

struct mstudioautolayer_t
{
	int					iSequence;
	int					flags;
	float				start;	// beginning of influence
	float				peak;	// start of full influence
	float				tail;	// end of full influence
	float				end;	// end of all influence
};

struct manimindexer_t
{
	//-------------------------------------------------------------------------
	// Purpose: returns a model animation from the sequence group size and
	//          blend index
	// Note: this replaces GetAnimValue() that was previously in bone_setup
	// Note: this also acts as a SetAnimValue() as it returns a reference to
	//       the anim value in question
	//-------------------------------------------------------------------------
	inline int& pAnimValue( int nIndex0, int nIndex1 )
	{
		return anim[nIndex0][nIndex1];
	}

	int					anim[MAXSTUDIOBLENDS][MAXSTUDIOBLENDS];	// animation number
};

// sequence descriptions
struct mstudioseqdesc_t
{
	int					szlabelindex;
	inline char * const pszLabel( void ) const { return ((char *)this) + szlabelindex; }

	int					szactivitynameindex;
	inline char * const pszActivityName( void ) const { return ((char *)this) + szactivitynameindex; }

	int					flags;		// looping/non-looping flags

	int					activity;	// initialized at loadtime to game DLL values
	int					actweight;

	int					numevents;
	int					eventindex;
	inline mstudioevent_t *pEvent( int i ) const { return (mstudioevent_t *)(((byte *)this) + eventindex) + i; };

	Vector				bbmin;		// per sequence bounding box
	Vector				bbmax;

	//-------------------------------------------------------------------------
	// Purpose: returns a model animation from the sequence group size and
	//          blend index
	// Note: this replaces GetAnimValue() that was previously in bone_setup
	// Note: this also acts as a SetAnimValue() as it returns a reference to
	//       the anim value in question
	//-------------------------------------------------------------------------
	inline unsigned short& pAnimValue( int nIndex0, int nIndex1 ) const
	{
		// Clamp indexes
		if ( nIndex0 >= groupsize[0] )
			nIndex0 = groupsize[0] - 1;

		if ( nIndex1 >= groupsize[1] )
			nIndex1 = groupsize[1] - 1;
		
		return *pBlend(nIndex1 * groupsize[0] + nIndex0);
	}


	int					numblends;

	int blendindex;
	inline manimindexer_t *pAnimIndexer( ) const { return (manimindexer_t *)(((byte *)this) + blendindex); };


	inline unsigned short *pBlend( int i ) const { return (unsigned short *)(((byte *)this) + blendindex) + i; };

	int seqgroup; // sequence group for demand loading

	int					groupsize[2];
	int					paramindex[2];	// X, Y, Z, XR, YR, ZR
	float				paramstart[2];	// local (0..1) starting value
	float				paramend[2];	// local (0..1) ending value
	int					paramparent;

	float				fadeintime;		// ideal cross fate in time (0.2 default)
	float				fadeouttime;	// ideal cross fade out time (0.2 default)

	int					entrynode;		// transition node at entry
	int					exitnode;		// transition node at exit
	int					nodeflags;		// transition rules

	float				entryphase;		// used to match entry gait
	float				exitphase;		// used to match exit gait
	
	float				lastframe;		// frame that should generation EndOfSequence

	int					nextseq;		// auto advancing sequences
	int					pose;			// index of delta animation between end and nextseq

	int					numikrules;

	int					numautolayers;	//
	int					autolayerindex;
	inline mstudioautolayer_t *pAutolayer( int i ) const { return (mstudioautolayer_t *)(((byte *)this) + autolayerindex) + i; };

	int					weightlistindex;
	float				*pBoneweight( int i ) const { return ((float *)(((byte *)this) + weightlistindex) + i); };
	float				weight( int i ) const { return *(pBoneweight( i)); };

	int					posekeyindex;
	float				*pPoseKey( int iParam, int iAnim ) const { return (float *)(((byte *)this) + posekeyindex) + iParam * groupsize[0] + iAnim; }
	float				poseKey( int iParam, int iAnim ) const { return *(pPoseKey( iParam, iAnim )); }

	int					numiklocks;
	int					iklockindex;
	inline mstudioiklock_t *pIKLock( int i ) const { return (mstudioiklock_t *)(((byte *)this) + iklockindex) + i; };

	// Key values
	int					keyvalueindex;
	int					keyvaluesize;
	inline const char * KeyValueText( void ) const { return keyvaluesize != 0 ? ((char *)this) + keyvalueindex : NULL; }

	int					unused[3];		// remove/add as appropriate (grow back to 8 ints on version change!)
};

// sequence descriptions
struct mstudioseqdesc_v36_t
{
	int					szlabelindex;
	inline char * const pszLabel( void ) const { return ((char *)this) + szlabelindex; }

	int					szactivitynameindex;
	inline char * const pszActivityName( void ) const { return ((char *)this) + szactivitynameindex; }

	int					flags;		// looping/non-looping flags

	int					activity;	// initialized at loadtime to game DLL values
	int					actweight;

	int					numevents;
	int					eventindex;
	inline mstudioevent_t *pEvent( int i ) const { return (mstudioevent_t *)(((byte *)this) + eventindex) + i; };

	Vector				bbmin;		// per sequence bounding box
	Vector				bbmax;		

	//-------------------------------------------------------------------------
	// Purpose: returns a model animation from the sequence group size and
	//          blend index
	// Note: this replaces GetAnimValue() that was previously in bone_setup
	// Note: this also acts as a SetAnimValue() as it returns a reference to
	//       the anim value in question
	//-------------------------------------------------------------------------
	inline int& pAnimValue( int nIndex0, int nIndex1 )
	{
		return anim[nIndex0][nIndex1];
	}

	int					numblends;

	int					anim[MAXSTUDIOBLENDS][MAXSTUDIOBLENDS];	// animation number

	int					movementindex;	// [blend] float array for blended movement
	int					groupsize[2];
	int					paramindex[2];	// X, Y, Z, XR, YR, ZR
	float				paramstart[2];	// local (0..1) starting value
	float				paramend[2];	// local (0..1) ending value
	int					paramparent;

	int					seqgroup;		// sequence group for demand loading

	float				fadeintime;		// ideal cross fate in time (0.2 default)
	float				fadeouttime;	// ideal cross fade out time (0.2 default)

	int					entrynode;		// transition node at entry
	int					exitnode;		// transition node at exit
	int					nodeflags;		// transition rules

	float				entryphase;		// used to match entry gait
	float				exitphase;		// used to match exit gait
	
	float				lastframe;		// frame that should generation EndOfSequence

	int					nextseq;		// auto advancing sequences
	int					pose;			// index of delta animation between end and nextseq

	int					numikrules;

	int					numautolayers;	//
	int					autolayerindex;
	inline mstudioautolayer_t *pAutolayer( int i ) const { return (mstudioautolayer_t *)(((byte *)this) + autolayerindex) + i; };

	int					weightlistindex;
	float				*pBoneweight( int i ) const { return ((float *)(((byte *)this) + weightlistindex) + i); };
	float				weight( int i ) const { return *(pBoneweight( i)); };

	int					posekeyindex;
	float				*pPoseKey( int iParam, int iAnim ) const { return (float *)(((byte *)this) + posekeyindex) + iParam * groupsize[0] + iAnim; }
	float				poseKey( int iParam, int iAnim ) const { return *(pPoseKey( iParam, iAnim )); }

	int					numiklocks;
	int					iklockindex;
	inline mstudioiklock_t *pIKLock( int i ) const { return (mstudioiklock_t *)(((byte *)this) + iklockindex) + i; };

	// Key values
	int					keyvalueindex;
	int					keyvaluesize;
	inline const char * KeyValueText( void ) const { return keyvaluesize != 0 ? ((char *)this) + keyvalueindex : NULL; }

	int					unused[3];		// remove/add as appropriate (grow back to 8 ints on version change!)
};

// sequence descriptions
struct mstudioseqdesc_v3031_t
{
	int					szlabelindex;
	inline char * const pszLabel( void ) const { return ((char *)this) + szlabelindex; }

	int					szactivitynameindex;
	inline char * const pszActivityName( void ) const { return ((char *)this) + szactivitynameindex; }

	int					flags;		// looping/non-looping flags

	int					activity;	// initialized at loadtime to game DLL values
	int					actweight;

	int					numevents;
	int					eventindex;
	inline mstudioevent_t *pEvent( int i ) const { return (mstudioevent_t *)(((byte *)this) + eventindex) + i; };

	Vector				bbmin;		// per sequence bounding box
	Vector				bbmax;		

	//-------------------------------------------------------------------------
	// Purpose: returns a model animation from the sequence group size and
	//          blend index
	// Note: this replaces GetAnimValue() that was previously in bone_setup
	// Note: this also acts as a SetAnimValue() as it returns a reference to
	//       the anim value in question
	//-------------------------------------------------------------------------
	inline int& pAnimValue( int nIndex0, int nIndex1 )
	{
		return anim[nIndex0][nIndex1];
	}

	int					numblends;

	int					anim[MAXSTUDIOBLENDS][MAXSTUDIOBLENDS];	// animation number

	int					movementindex;	// [blend] float array for blended movement
	int					groupsize[2];
	int					paramindex[2];	// X, Y, Z, XR, YR, ZR
	float				paramstart[2];	// local (0..1) starting value
	float				paramend[2];	// local (0..1) ending value
	int					paramparent;

	int					seqgroup;		// sequence group for demand loading

	float				fadeintime;		// ideal cross fate in time (0.2 default)
	float				fadeouttime;	// ideal cross fade out time (0.2 default)

	int					entrynode;		// transition node at entry
	int					exitnode;		// transition node at exit
	int					nodeflags;		// transition rules

	float				entryphase;		// used to match entry gait
	float				exitphase;		// used to match exit gait
	
	float				lastframe;		// frame that should generation EndOfSequence

	int					nextseq;		// auto advancing sequences
	int					pose;			// index of delta animation between end and nextseq

	int					numikrules;

	int					numautolayers;	//
	int					autolayerindex;
	inline mstudioautolayer_t *pAutolayer( int i ) const { return (mstudioautolayer_t *)(((byte *)this) + autolayerindex) + i; };

	int					weightlistindex;
	float				*pBoneweight( int i ) const { return ((float *)(((byte *)this) + weightlistindex) + i); };
	float				weight( int i ) const { return *(pBoneweight( i)); };
};


struct mstudioposeparamdesc_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int					flags;	// ????
	float				start;	// starting value
	float				end;	// ending value
	float				loop;	// looping range, 0 for no looping, 360 for rotations, etc.
};

struct mstudioflexdesc_t
{
	int					szFACSindex;
	inline char * const pszFACS( void ) const { return ((char *)this) + szFACSindex; }
};


struct mstudioflexcontroller_t
{
	int					sztypeindex;
	inline char * const pszType( void ) const { return ((char *)this) + sztypeindex; }
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	mutable int			link;	// remapped at load time to master list
	float				min;
	float				max;
};

struct mstudiovertanim_t
{
	int					index;
	Vector				delta;
	Vector				ndelta;
};


struct mstudioflex_t
{
	int					flexdesc;	// input value

	float				target0;	// zero
	float				target1;	// one
	float				target2;	// one
	float				target3;	// zero

	int					numverts;
	int					vertindex;
	inline	mstudiovertanim_t *pVertanim( int i ) const { return  (mstudiovertanim_t *)(((byte *)this) + vertindex) + i; };
};


struct mstudioflexop_t
{
	int		op;
	union 
	{
		int		index;
		float	value;
	} d;
};

struct mstudioflexrule_t
{
	int					flex;
	int					numops;
	int					opindex;
	inline mstudioflexop_t *iFlexOp( int i ) const { return  (mstudioflexop_t *)(((byte *)this) + opindex) + i; };
};

struct mstudioboneweight_t
{
	float	weight[4];
	short	bone[4]; 

	short	numbones;
	short	material;

	short	firstref;
	short	lastref;
};

struct mstudiovertex_t // NOTE: This is exactly 64 bytes, two cache lines
{
	mstudioboneweight_t	m_BoneWeights;
	Vector		m_vecPosition;
	Vector		m_vecNormal;
	Vector2D	m_vecTexCoord;
};

// skin info
struct mstudiotexture_t
{
	int						sznameindex;
	inline char * const		pszName( void ) const { return ((char *)this) + sznameindex; }
	int						flags;
	float					width;		// portion used
	float					height;		// portion used
	mutable IMaterial		*material;  // fixme: this needs to go away . .isn't used by the engine, but is used by studiomdl
	mutable void			*clientmaterial;	// gary, replace with client material pointer if used
	float					dPdu;		// world units per u
	float					dPdv;		// world units per v
};

// eyeball
struct mstudioeyeball_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int		bone;
	Vector	org;
	float	zoffset;
	float	radius;
	Vector	up;
	Vector	forward;
	int		texture;

	int		iris_material;
	float	iris_scale;
	int		glint_material;	// !!!

	int		upperflexdesc[3];	// index of raiser, neutral, and lowerer flexdesc that is set by flex controllers
	int		lowerflexdesc[3];
	float	uppertarget[3];		// angle (radians) of raised, neutral, and lowered lid positions
	float	lowertarget[3];
	//int		upperflex;	// index of actual flex
	//int		lowerflex;

	int		upperlidflexdesc;	// index of flex desc that actual lid flexes look to
	int		lowerlidflexdesc;

	float	pitch[2];	// min/max pitch
	float	yaw[2];		// min/max yaw
};


// ikinfo
struct mstudioiklink_t
{
	int		bone;
	Vector	contact;
	Vector	limits;
};

struct mstudioikchain_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int				linktype;
	int				numlinks;
	int				linkindex;
	inline mstudioiklink_t *pLink( int i ) const { return (mstudioiklink_t *)(((byte *)this) + linkindex) + i; };
};


struct mstudioiface_t
{
	unsigned short			a, b, c;		// Indices to vertices
};


struct mstudiomodel_t;

struct mstudiomesh_t
{
	int					material;

	int					modelindex;
	mstudiomodel_t *pModel() const; // { return (mstudiomodel_t *)(((byte *)this) + modelindex); }

	int					numvertices;		// number of unique vertices/normals/texcoords
	int					vertexoffset;		// vertex mstudiovertex_t

	Vector				*Position( int i ) const;
	Vector				*Normal( int i ) const;
	Vector4D			*TangentS( int i ) const;
	Vector2D			*Texcoord( int i ) const;
	mstudioboneweight_t *BoneWeights( int i ) const;
	mstudiovertex_t		*Vertex( int i ) const;

	int					numflexes;			// vertex animation
	int					flexindex;
	inline mstudioflex_t *pFlex( int i ) const { return (mstudioflex_t *)(((byte *)this) + flexindex) + i; };

	//int					numresolutionupdates;
	//int					resolutionupdateindex;

	//int					numfaceupdates;
	//int					faceupdateindex;

	// special codes for material operations
	int					materialtype;
	int					materialparam;

	// a unique ordinal for this mesh
	int					meshid;

	Vector				center;

	int					unused[5]; // remove as appropriate
};

// studio models
struct mstudiomodel2830_t
{
	char				name[64];

	int					type;

	float				boundingradius;

	int					nummeshes;	
	int					meshindex;
	inline mstudiomesh_t *pMesh( int i ) const { return (mstudiomesh_t *)(((byte *)this) + meshindex) + i; };

	// cache purposes
	int					numvertices;		// number of unique vertices/normals/texcoords
	int					vertexindex;		// vertex Vector
	int					normalsindex;		// normals Vector
	int					tangentsindex;
	int					texcoordindex;

	//Why do it?
	inline  Vector *Position( int i ) { return (Vector *)(((byte *)this) + vertexindex) + i; };
	inline  Vector *Normal( int i ) { return (Vector *)(((byte *)this) + normalsindex) + i; };
	inline  Vector2D *Texcoord( int i ) { return (Vector2D *)(((byte *)this) + texcoordindex) + i; };
	inline  Vector4D *TangentS( int i ) { return (Vector4D *)(((byte *)this) + tangentsindex) + i; };

	int					hzoffset;
	int					unk1;
	int					unk2;

	int					hz2num;
	int					hz2offset;

//	int					numeyeballs;
//	int					eyeballindex;
//	inline  mstudioeyeball_t *pEyeball( int i ) { return (mstudioeyeball_t *)(((byte *)this) + eyeballindex) + i; };
//
//	int					unused[3];		// remove as appropriate
};

// studio models
struct mstudiomodel_t
{
	char				name[64];

	int					type;

	float				boundingradius;

	int					nummeshes;	
	int					meshindex;
	inline mstudiomesh_t *pMesh( int i ) const { return (mstudiomesh_t *)(((byte *)this) + meshindex) + i; };

	// cache purposes
	int					numvertices;		// number of unique vertices/normals/texcoords
	int					vertexindex;		// vertex Vector
	int					tangentsindex;		// tangents Vector

	Vector				*Position( int i ) const;
	Vector				*Normal( int i ) const;
	Vector4D			*TangentS( int i ) const;
	Vector2D			*Texcoord( int i ) const;
	mstudioboneweight_t *BoneWeights( int i ) const;
	mstudiovertex_t		*Vertex( int i ) const;

	int					numattachments;
	int					attachmentindex;

	int					numeyeballs;
	int					eyeballindex;
	inline  mstudioeyeball_t *pEyeball( int i ) { return (mstudioeyeball_t *)(((byte *)this) + eyeballindex) + i; };

	int					unused[8];		// remove as appropriate
};

inline mstudiovertex_t *mstudiomodel_t::Vertex( int i ) const 
{ 
	return (mstudiovertex_t *)(((byte *)this) + vertexindex) + i; 
}

inline Vector *mstudiomodel_t::Position( int i ) const 
{
	return &Vertex(i)->m_vecPosition;
}

inline Vector *mstudiomodel_t::Normal( int i ) const 
{ 
	return &Vertex(i)->m_vecNormal;
}

inline Vector4D *mstudiomodel_t::TangentS( int i ) const 
{
	// NOTE: The tangents vector is in a separate array
	// because it only exists on the high end, and if I leave it out
	// of the mstudiovertex_t, the vertex is 64-bytes (good for low end)
	return (Vector4D *)(((byte *)this) + tangentsindex) + i; 
}

inline Vector2D *mstudiomodel_t::Texcoord( int i ) const 
{ 
	return &Vertex(i)->m_vecTexCoord;
}

inline mstudioboneweight_t *mstudiomodel_t::BoneWeights( int i ) const 
{
	return &Vertex(i)->m_BoneWeights;
}



inline mstudiomodel_t *mstudiomesh_t::pModel() const 
{ 
	return (mstudiomodel_t *)(((byte *)this) + modelindex); 
}

inline Vector *mstudiomesh_t::Position( int i ) const 
{ 
	return pModel()->Position( vertexoffset + i ); 
};

inline Vector *mstudiomesh_t::Normal( int i ) const 
{ 
	return pModel()->Normal( vertexoffset + i ); 
};

inline Vector4D *mstudiomesh_t::TangentS( int i ) const
{
	return pModel()->TangentS( vertexoffset + i ); 
}

inline Vector2D *mstudiomesh_t::Texcoord( int i ) const 
{ 
	return pModel()->Texcoord( vertexoffset + i ); 
};

inline mstudioboneweight_t *mstudiomesh_t::BoneWeights( int i ) const 
{ 
	return pModel()->BoneWeights( vertexoffset + i ); 
};

inline mstudiovertex_t *mstudiomesh_t::Vertex( int i ) const
{
	return pModel()->Vertex( vertexoffset + i );
}

// a group of studio model data
enum studiomeshgroupflags_t
{
	MESHGROUP_IS_FLEXED = 0x1,
	MESHGROUP_IS_HWSKINNED = 0x2
};


// ----------------------------------------------------------
// runtime stuff
// ----------------------------------------------------------

struct studiomeshgroup_t
{
	IMesh*	m_pMesh;
	IMesh	*m_pColorMesh;
	int		m_NumStrips;
	int		m_Flags;		// see studiomeshgroupflags_t
	OptimizedModel::StripHeader_t*	m_pStripData;
	unsigned short*					m_pGroupIndexToMeshIndex;
	int		m_NumVertices;
	int*	m_pUniqueTris;	// for performance measurements
	unsigned short*	m_pIndices;
	bool	m_MeshNeedsRestore;
	short	m_ColorMeshID;

	inline unsigned short MeshIndex( int i ) const { return m_pGroupIndexToMeshIndex[m_pIndices[i]]; }
};


// studio model data
struct studiomeshdata_t
{
	int					m_NumGroup;
	studiomeshgroup_t*	m_pMeshGroup;
};

struct studioloddata_t
{
	// not needed - this is really the same as studiohwdata_t.m_NumStudioMeshes
	//int					m_NumMeshes; 
	studiomeshdata_t	*m_pMeshData; // there are studiohwdata_t.m_NumStudioMeshes of these.
	float				m_SwitchPoint;
	// one of these for each lod since we can switch to simpler materials on lower lods.
	int					numMaterials; 
	IMaterial			**ppMaterials; /* will have studiohdr_t.numtextures elements allocated */
	// hack - this needs to go away.
	int					*pMaterialFlags; /* will have studiohdr_t.numtextures elements allocated */
};

struct studiohwdata_t
{
	int					m_NumLODs;
	studioloddata_t		*m_pLODs;
	int					m_NumStudioMeshes;
};

// ----------------------------------------------------------
// ----------------------------------------------------------

// body part index
struct mstudiobodyparts_t
{
	int					sznameindex;
	inline char * const pszName( void ) const { return ((char *)this) + sznameindex; }
	int					nummodels;
	int					base;
	int					modelindex; // index into models array
	inline mstudiomodel_t *pModel( int i ) const { return (mstudiomodel_t *)(((byte *)this) + modelindex) + i; };
	inline mstudiomodel2830_t *pOldModel( int i ) const { return (mstudiomodel2830_t *)(((byte *)this) + modelindex) + i; };
};


struct mstudiomouth_t
{
	int					bone;
	Vector				forward;
	int					flexdesc;
};

struct mstudiohitboxset_t
{
	int					sznameindex;
	inline char * const	pszName( void ) const { return ((char *)this) + sznameindex; }
	int					numhitboxes;
	int					hitboxindex;
	inline mstudiobbox_t *pHitbox( int i ) const { return (mstudiobbox_t *)(((byte *)this) + hitboxindex) + i; };
};

// This flag is set if no hitbox information was specified
#define STUDIOHDR_FLAGS_AUTOGENERATED_HITBOX	( 1 << 0 )

// NOTE:  This flag is set at loadtime, not mdl build time so that we don't have to rebuild
// models when we change materials.
#define STUDIOHDR_FLAGS_USES_ENV_CUBEMAP		( 1 << 1 )

// Use this when there are translucent parts to the model but we're not going to sort it 
#define STUDIOHDR_FLAGS_FORCE_OPAQUE			( 1 << 2 )

// Use this when we want to render the opaque parts during the opaque pass
// and the translucent parts during the translucent pass
#define STUDIOHDR_FLAGS_TRANSLUCENT_TWOPASS		( 1 << 3 )

// This is set any time the .qc files has $staticprop in it
// Means there's no bones and no transforms
#define STUDIOHDR_FLAGS_STATIC_PROP				( 1 << 4 )

// NOTE:  This flag is set at loadtime, not mdl build time so that we don't have to rebuild
// models when we change materials.
#define STUDIOHDR_FLAGS_USES_FB_TEXTURE		    ( 1 << 5 )

// This flag is set by studiomdl.exe if a separate "$shadowlod" entry was present
//  for the .mdl (the shadow lod is the last entry in the lod list if present)
#define STUDIOHDR_FLAGS_HASSHADOWLOD			( 1 << 6 )

// NOTE:  This flag is set at loadtime, not mdl build time so that we don't have to rebuild
// models when we change materials.
#define STUDIOHDR_FLAGS_USES_BUMPMAPPING		( 1 << 7 )

// NOTE:  This flag is set when we should use the actual materials on the shadow LOD
// instead of overriding them with the default one (necessary for translucent shadows)
#define STUDIOHDR_FLAGS_USE_SHADOWLOD_MATERIALS	( 1 << 8 )

#if STUDIO_VERSION == 37
struct mstudioanimgroup_t
{
	int group;	// Sequence group
	int index;	// Animation index
};

struct mstudiobonedesc_t
{
	int 	sznameindex;
	inline  char * const	pszName( void ) const {	return ((char *)this) + sznameindex; };

	int parent;		// parent bone

	// FIXME: remove the damn default value fields and put in pos
	float value[6]; // default DoF values
	float scale[6]; // scale for delta DoF values
	matrix3x4_t poseToBone;

	float fivefloat[5];
//	Quaternion	qAlignment;

//	int		unused[3];		// remove as appropriate
};
#endif

struct studiohdr_t
{
	int					id;
	int					version;

	long				checksum;		// this has to be the same in the phy and vtx files to load!
	
	char				name[64];
	int					length;


	Vector				eyeposition;	// ideal eye position

	Vector				illumposition;	// illumination center
	
	Vector				hull_min;			// ideal movement hull size
	Vector				hull_max;			

	Vector				view_bbmin;			// clipping bounding box
	Vector				view_bbmax;		

	int					flags;

	int					numbones;			// bones
	int					boneindex;
	inline mstudiobone_t *pBone( int i ) const { return (mstudiobone_t *)(((byte *)this) + boneindex) + i; };

	int					numbonecontrollers;		// bone controllers
	int					bonecontrollerindex;
	inline mstudiobonecontroller_t *pBonecontroller( int i ) const { return (mstudiobonecontroller_t *)(((byte *)this) + bonecontrollerindex) + i; };

	int					numhitboxsets;
	int					hitboxsetindex;



	// Look up hitbox set by index
	mstudiohitboxset_t	*pHitboxSet( int i ) const 
	{ 
		return (mstudiohitboxset_t *)(((byte *)this) + hitboxsetindex ) + i; 
	};

	// Calls through to hitbox to determine size of specified set
	inline mstudiobbox_t *pHitbox( int i, int set ) const 
	{ 
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return NULL;

		return s->pHitbox( i );
	};

	// Calls through to set to get hitbox count for set
	inline int			iHitboxCount( int set ) const
	{
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return 0;

		return s->numhitboxes;
	};

	/*
	int					numhitboxes;			// complex bounding boxes
	int					hitboxindex;			
	inline mstudiobbox_t *pHitbox( int i ) const { return (mstudiobbox_t *)(((byte *)this) + hitboxindex) + i; };
	*/
	
	int					numanim;			// animations/poses
	int					animdescindex;		// animation descriptions
	inline mstudioanimdesc_t *pAnimdesc( int i ) const { return (mstudioanimdesc_t *)(((byte *)this) + animdescindex) + i; };

	int 	numanimgroup;
	int 	animgroupindex;
	inline  mstudioanimgroup_t *pAnimGroup(int i) const	{ return (mstudioanimgroup_t *)(((byte *)this) + animgroupindex) + i; };

	int 	numbonedesc;
	int 	bonedescindex;
	inline  mstudiobonedesc_t *pBoneDesc(int i) const { return (mstudiobonedesc_t *)(((byte *)this) + bonedescindex) + i; };

	int					numseq;				// sequences
	int					seqindex;
	inline mstudioseqdesc_t *pSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_t *)(((byte *)this) + seqindex) + i; };
	inline mstudioseqdesc_v36_t *pOldSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_v36_t *)(((byte *)this) + seqindex) + i; };

	int					sequencesindexed;	// initialization flag - have the sequences been indexed?

	int					numseqgroups;		// demand loaded sequences
	int					seqgroupindex;
	inline  mstudioseqgroup_t *pSeqgroup(int i) const { return (mstudioseqgroup_t *)(((byte *)this) + seqgroupindex) + i; };

	int					numtextures;		// raw textures
	int					textureindex;
	inline mstudiotexture_t *pTexture( int i ) const { return (mstudiotexture_t *)(((byte *)this) + textureindex) + i; }; 

	int					numcdtextures;		// raw textures search paths
	int					cdtextureindex;
	inline char			*pCdtexture( int i ) const { return (((char *)this) + *((int *)(((byte *)this) + cdtextureindex) + i)); };

	int					numskinref;			// replaceable textures tables
	int					numskinfamilies;
	int					skinindex;
	inline short		*pSkinref( int i ) const { return (short *)(((byte *)this) + skinindex) + i; };

	int					numbodyparts;		
	int					bodypartindex;
	inline mstudiobodyparts_t	*pBodypart( int i ) const { return (mstudiobodyparts_t *)(((byte *)this) + bodypartindex) + i; };

	int					numattachments;		// queryable attachable points
	int					attachmentindex;
	inline mstudioattachment_t	*pAttachment( int i ) const { return (mstudioattachment_t *)(((byte *)this) + attachmentindex) + i; };

	int					numtransitions;		// animation node to animation node transition graph
	int					transitionindex;
	inline byte	*pTransition( int i ) const { return (byte *)(((byte *)this) + transitionindex) + i; };

	int					numflexdesc;
	int					flexdescindex;
	inline mstudioflexdesc_t *pFlexdesc( int i ) const { return (mstudioflexdesc_t *)(((byte *)this) + flexdescindex) + i; };

	int					numflexcontrollers;
	int					flexcontrollerindex;
	inline mstudioflexcontroller_t *pFlexcontroller( int i ) const { return (mstudioflexcontroller_t *)(((byte *)this) + flexcontrollerindex) + i; };

	int					numflexrules;
	int					flexruleindex;
	inline mstudioflexrule_t *pFlexRule( int i ) const { return (mstudioflexrule_t *)(((byte *)this) + flexruleindex) + i; };

	int					numikchains;
	int					ikchainindex;
	inline mstudioikchain_t *pIKChain( int i ) const { return (mstudioikchain_t *)(((byte *)this) + ikchainindex) + i; };

	int					nummouths;
	int					mouthindex;
	inline mstudiomouth_t *pMouth( int i ) const { return (mstudiomouth_t *)(((byte *)this) + mouthindex) + i; };

	int					numposeparameters;
	int					poseparamindex;
	inline mstudioposeparamdesc_t *pPoseParameter( int i ) const { return (mstudioposeparamdesc_t *)(((byte *)this) + poseparamindex) + i; };

	int					surfacepropindex;
	inline char * const pszSurfaceProp( void ) const { return ((char *)this) + surfacepropindex; }

	// Key values
	int					keyvalueindex;
	int					keyvaluesize;
	inline const char * KeyValueText( void ) const { return keyvaluesize != 0 ? ((char *)this) + keyvalueindex : NULL; }

	int					numikautoplaylocks;
	int					ikautoplaylockindex;
	inline mstudioiklock_t *pIKAutoplayLock( int i ) const { return (mstudioiklock_t *)(((byte *)this) + ikautoplaylockindex) + i; };

	float				mass;				// The collision model mass that jay wanted
	int					contents;
	int					unused[9];		// remove as appropriate
};

struct studiohdr_v30_31_t
{
	int					id;
	int					version;

	long				checksum;		// this has to be the same in the phy and vtx files to load!
	
	char				name[64];
	int					length;


	Vector				eyeposition;	// ideal eye position

	Vector				illumposition;	// illumination center
	
	Vector				hull_min;			// ideal movement hull size
	Vector				hull_max;			

	Vector				view_bbmin;			// clipping bounding box
	Vector				view_bbmax;		

	int					flags;

	int					numbones;			// bones
	int					boneindex;
	inline mstudiobone_v30_31t *pOldBone( int i ) const { return (mstudiobone_v30_31t *)(((byte *)this) + boneindex) + i; };
	inline mstudiobone_t *pNewBone( int i ) const { return (mstudiobone_t *)(((byte *)this) + boneindex) + i; };

	int					numbonecontrollers;		// bone controllers
	int					bonecontrollerindex;
	inline mstudiobonecontroller_t *pBonecontroller( int i ) const { return (mstudiobonecontroller_t *)(((byte *)this) + bonecontrollerindex) + i; };

	int					numhitboxsets;
	int					hitboxsetindex;



	// Look up hitbox set by index
	mstudiohitboxset_t	*pHitboxSet( int i ) const 
	{ 
		return (mstudiohitboxset_t *)(((byte *)this) + hitboxsetindex ) + i; 
	};

	// Calls through to hitbox to determine size of specified set
	inline mstudiobbox_t *pHitbox( int i, int set ) const 
	{ 
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return NULL;

		return s->pHitbox( i );
	};

	// Calls through to set to get hitbox count for set
	inline int			iHitboxCount( int set ) const
	{
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return 0;

		return s->numhitboxes;
	};

	/*
	int					numhitboxes;			// complex bounding boxes
	int					hitboxindex;			
	inline mstudiobbox_t *pHitbox( int i ) const { return (mstudiobbox_t *)(((byte *)this) + hitboxindex) + i; };
	*/
	
	int					numanim;			// animations/poses
	int					animdescindex;		// animation descriptions
	inline mstudioanimdesc_t *pAnimdesc( int i ) const { return (mstudioanimdesc_t *)(((byte *)this) + animdescindex) + i; };
	inline mstudioanimdesc_v3031_t *pOldAnimdesc( int i ) const { return (mstudioanimdesc_v3031_t *)(((byte *)this) + animdescindex) + i; };

	int					numseq;				// sequences
	int					seqindex;
	inline mstudioseqdesc_t *pSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_t *)(((byte *)this) + seqindex) + i; };
	inline mstudioseqdesc_v3031_t *pOldSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_v3031_t *)(((byte *)this) + seqindex) + i; };

	
	int					sequencesindexed;	// initialization flag - have the sequences been indexed?

	int					numseqgroups;		// demand loaded sequences
	int					seqgroupindex;

	int					numtextures;		// raw textures
	int					textureindex;
	inline mstudiotexture_t *pTexture( int i ) const { return (mstudiotexture_t *)(((byte *)this) + textureindex) + i; }; 

	int					numcdtextures;		// raw textures search paths
	int					cdtextureindex;
	inline char			*pCdtexture( int i ) const { return (((char *)this) + *((int *)(((byte *)this) + cdtextureindex) + i)); };

	int					numskinref;			// replaceable textures tables
	int					numskinfamilies;
	int					skinindex;
	inline short		*pSkinref( int i ) const { return (short *)(((byte *)this) + skinindex) + i; };

	int					numbodyparts;		
	int					bodypartindex;
	inline mstudiobodyparts_t	*pBodypart( int i ) const { return (mstudiobodyparts_t *)(((byte *)this) + bodypartindex) + i; };

	int					numattachments;		// queryable attachable points
	int					attachmentindex;
	inline mstudioattachment_t	*pAttachment( int i ) const { return (mstudioattachment_t *)(((byte *)this) + attachmentindex) + i; };

	int					numtransitions;		// animation node to animation node transition graph
	int					transitionindex;
	inline byte	*pTransition( int i ) const { return (byte *)(((byte *)this) + transitionindex) + i; };

	int					numflexdesc;
	int					flexdescindex;
	inline mstudioflexdesc_t *pFlexdesc( int i ) const { return (mstudioflexdesc_t *)(((byte *)this) + flexdescindex) + i; };

	int					numflexcontrollers;
	int					flexcontrollerindex;
	inline mstudioflexcontroller_t *pFlexcontroller( int i ) const { return (mstudioflexcontroller_t *)(((byte *)this) + flexcontrollerindex) + i; };

	int					numflexrules;
	int					flexruleindex;
	inline mstudioflexrule_t *pFlexRule( int i ) const { return (mstudioflexrule_t *)(((byte *)this) + flexruleindex) + i; };

	int					numikchains;
	int					ikchainindex;
	inline mstudioikchain_t *pIKChain( int i ) const { return (mstudioikchain_t *)(((byte *)this) + ikchainindex) + i; };

	int					nummouths;
	int					mouthindex;
	inline mstudiomouth_t *pMouth( int i ) const { return (mstudiomouth_t *)(((byte *)this) + mouthindex) + i; };

	int					numposeparameters;
	int					poseparamindex;
	inline mstudioposeparamdesc_t *pPoseParameter( int i ) const { return (mstudioposeparamdesc_t *)(((byte *)this) + poseparamindex) + i; };

	int					surfacepropindex;
	inline char * const pszSurfaceProp( void ) const { return ((char *)this) + surfacepropindex; }
};


struct studiohdr_v36_t
{
	int					id;
	int					version;

	long				checksum;		// this has to be the same in the phy and vtx files to load!
	
	char				name[64];
	int					length;


	Vector				eyeposition;	// ideal eye position

	Vector				illumposition;	// illumination center
	
	Vector				hull_min;			// ideal movement hull size
	Vector				hull_max;			

	Vector				view_bbmin;			// clipping bounding box
	Vector				view_bbmax;		

	int					flags;

	int					numbones;			// bones
	int					boneindex;
	inline mstudiobone_t *pBone( int i ) const { return (mstudiobone_t *)(((byte *)this) + boneindex) + i; };

	int					numbonecontrollers;		// bone controllers
	int					bonecontrollerindex;
	inline mstudiobonecontroller_t *pBonecontroller( int i ) const { return (mstudiobonecontroller_t *)(((byte *)this) + bonecontrollerindex) + i; };

	int					numhitboxsets;
	int					hitboxsetindex;



	// Look up hitbox set by index
	mstudiohitboxset_t	*pHitboxSet( int i ) const 
	{ 
		return (mstudiohitboxset_t *)(((byte *)this) + hitboxsetindex ) + i; 
	};

	// Calls through to hitbox to determine size of specified set
	inline mstudiobbox_t *pHitbox( int i, int set ) const 
	{ 
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return NULL;

		return s->pHitbox( i );
	};

	// Calls through to set to get hitbox count for set
	inline int			iHitboxCount( int set ) const
	{
		mstudiohitboxset_t const *s = pHitboxSet( set );
		if ( !s )
			return 0;

		return s->numhitboxes;
	};

	/*
	int					numhitboxes;			// complex bounding boxes
	int					hitboxindex;			
	inline mstudiobbox_t *pHitbox( int i ) const { return (mstudiobbox_t *)(((byte *)this) + hitboxindex) + i; };
	*/
	
	int					numanim;			// animations/poses
	int					animdescindex;		// animation descriptions
	inline mstudioanimdesc_t *pAnimdesc( int i ) const { return (mstudioanimdesc_t *)(((byte *)this) + animdescindex) + i; };

	int					numseq;				// sequences
	int					seqindex;
	inline mstudioseqdesc_t *pSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_t *)(((byte *)this) + seqindex) + i; };
	inline mstudioseqdesc_v36_t *pOldSeqdesc( int i ) const { if (i < 0 || i >= numseq) i = 0; return (mstudioseqdesc_v36_t *)(((byte *)this) + seqindex) + i; };

	
	int					sequencesindexed;	// initialization flag - have the sequences been indexed?

	int					numseqgroups;		// demand loaded sequences
	int					seqgroupindex;

	int					numtextures;		// raw textures
	int					textureindex;
	inline mstudiotexture_t *pTexture( int i ) const { return (mstudiotexture_t *)(((byte *)this) + textureindex) + i; }; 

	int					numcdtextures;		// raw textures search paths
	int					cdtextureindex;
	inline char			*pCdtexture( int i ) const { return (((char *)this) + *((int *)(((byte *)this) + cdtextureindex) + i)); };

	int					numskinref;			// replaceable textures tables
	int					numskinfamilies;
	int					skinindex;
	inline short		*pSkinref( int i ) const { return (short *)(((byte *)this) + skinindex) + i; };

	int					numbodyparts;		
	int					bodypartindex;
	inline mstudiobodyparts_t	*pBodypart( int i ) const { return (mstudiobodyparts_t *)(((byte *)this) + bodypartindex) + i; };

	int					numattachments;		// queryable attachable points
	int					attachmentindex;
	inline mstudioattachment_t	*pAttachment( int i ) const { return (mstudioattachment_t *)(((byte *)this) + attachmentindex) + i; };

	int					numtransitions;		// animation node to animation node transition graph
	int					transitionindex;
	inline byte	*pTransition( int i ) const { return (byte *)(((byte *)this) + transitionindex) + i; };

	int					numflexdesc;
	int					flexdescindex;
	inline mstudioflexdesc_t *pFlexdesc( int i ) const { return (mstudioflexdesc_t *)(((byte *)this) + flexdescindex) + i; };

	int					numflexcontrollers;
	int					flexcontrollerindex;
	inline mstudioflexcontroller_t *pFlexcontroller( int i ) const { return (mstudioflexcontroller_t *)(((byte *)this) + flexcontrollerindex) + i; };

	int					numflexrules;
	int					flexruleindex;
	inline mstudioflexrule_t *pFlexRule( int i ) const { return (mstudioflexrule_t *)(((byte *)this) + flexruleindex) + i; };

	int					numikchains;
	int					ikchainindex;
	inline mstudioikchain_t *pIKChain( int i ) const { return (mstudioikchain_t *)(((byte *)this) + ikchainindex) + i; };

	int					nummouths;
	int					mouthindex;
	inline mstudiomouth_t *pMouth( int i ) const { return (mstudiomouth_t *)(((byte *)this) + mouthindex) + i; };

	int					numposeparameters;
	int					poseparamindex;
	inline mstudioposeparamdesc_t *pPoseParameter( int i ) const { return (mstudioposeparamdesc_t *)(((byte *)this) + poseparamindex) + i; };

	int					surfacepropindex;
	inline char * const pszSurfaceProp( void ) const { return ((char *)this) + surfacepropindex; }

	// Key values
	int					keyvalueindex;
	int					keyvaluesize;
	inline const char * KeyValueText( void ) const { return keyvaluesize != 0 ? ((char *)this) + keyvalueindex : NULL; }

	int					numikautoplaylocks;
	int					ikautoplaylockindex;
	inline mstudioiklock_t *pIKAutoplayLock( int i ) const { return (mstudioiklock_t *)(((byte *)this) + ikautoplaylockindex) + i; };

	float				mass;				// The collision model mass that jay wanted
	int					contents;
	int					unused[9];		// remove as appropriate
};

// header for demand loaded sequence group data
struct studioseqhdr_t
{
	int					id;
	int					version;

	char				name[64];
	int					length;
};

#if STUDIO_VERSION == 37
// header for shared sequence data (e.g. male_0101.mdl, cs_shared.mdl)
struct studiosharehdr_t
{
	int id;
	int version;

	char name[64];
	int length;

	int data;

	int 	numbonedesc;
	int 	bonedescindex;
	inline  mstudiobonedesc_t *pBoneDesc(int i) const { return (mstudiobonedesc_t *)(((byte *)this) + bonedescindex) + i; };

	int	numanim;		// animations/poses
	int	animdescindex;	// animation descriptions
	inline mstudioanimdesc_t *pAnimdesc( int i ) const { return (mstudioanimdesc_t *)(((byte *)this) + animdescindex) + i; };
};
#endif

// Vector	boundingbox[model][bone][2];	// complex intersection info

struct flexweight_t
{
	int					key;
	float				weight;
	float				influence;
};

//-----------------------------------------------------------------------------
// Purpose: A markov group basically indexes another flex setting and includes a
//  weighting factor which is used to factor how likely the specified member
//  is to be picked
//-----------------------------------------------------------------------------
struct flexmarkovgroup_t
{
	int					settingnumber;
	int					weight;
};

#define FS_NORMAL 0
#define FS_MARKOV 1

struct flexsetting_t
{
	int					nameindex;

	inline char *pszName( void ) const
	{ 
		return (char *)(((byte *)this) + nameindex); 
	}

	inline bool IsMarkov( void ) const
	{ 
		return type == FS_MARKOV ? true : false; 
	}

	// FS_NORMAL or FS_MARKOV
	int					type;

	// Number of flex settings for FS_NORMAL or Number of 
	//  Markov group members for FS_MARKOV
	int					numsettings;
	int					index;
	
	// For FS_MARKOV only, the client .dll writes the current index into here so that
	//  it can retain which markov group is being followed. This is reset every time the expression
	//  starts to play back during scene playback
	int					currentindex;

	// Index of start of contiguous array of flexweight_t or 
	//  flexmarkovgroup_t structures
	int					settingindex;

	//-----------------------------------------------------------------------------
	// Purpose: Retrieves the specified markov group header if the entry is a markov entry
	// Input  : member - 
	// Output : flexmarkovgroup_t *
	//-----------------------------------------------------------------------------
	inline flexmarkovgroup_t *pMarkovGroup( int member ) const
	{
		// type must be FS_MARKOV to return this pointer
		if ( !IsMarkov() )
			return NULL;

		if ( member < 0 || 
			member >= numsettings )
			return NULL;

		flexmarkovgroup_t *group = ( flexmarkovgroup_t * )(((byte *)this) + settingindex ) + member;
		return group;
	};

	//-----------------------------------------------------------------------------
	// Purpose: 
	// Input  : member - 
	// Output : int
	//-----------------------------------------------------------------------------
	inline int GetMarkovSetting( int member ) const
	{
		flexmarkovgroup_t *group = pMarkovGroup( member );
		if ( !group )
			 return -1;

		return group->settingnumber;
	};

	//-----------------------------------------------------------------------------
	// Purpose: Retrieves a pointer to the flexweight_t, including resolving
	//  any markov chain hierarchy.  Because of this possibility, we return
	//  the number of settings in the weights array returned.  We'll generally
	//  call this function with i == 0
	// Input  : *base - 
	//			i - 
	//			**weights - 
	// Output : int
	//-----------------------------------------------------------------------------
	inline int psetting( byte *base, int i, flexweight_t **weights ) const;
};


struct flexsettinghdr_t
{
	int					id;
	int					version;

	char				name[64];
	int					length;

	int					numflexsettings;
	int					flexsettingindex;
	inline flexsetting_t *pSetting( int i ) const { return (flexsetting_t *)(((byte *)this) + flexsettingindex) + i; };
	int					nameindex;

	// look up flex settings by "index"
	int					numindexes;
	int					indexindex;

	inline flexsetting_t *pIndexedSetting( int index ) const 
	{ 
		if ( index < 0 || index >= numindexes )
		{
			return NULL;
		}

		int i = *((int *)(((byte *)this) + indexindex) + index);
		
		if (i == -1) 
		{
			return NULL;
		}

		return pSetting( i );
	}

	// index names of "flexcontrollers"
	int					numkeys;
	int					keynameindex;
	inline char			*pLocalName( int i ) const { return (char *)(((byte *)this) + *((int *)(((byte *)this) + keynameindex) + i)); };

	int					keymappingindex;
	inline int			*pLocalToGlobal( int i ) const { return (int *)(((byte *)this) + keymappingindex) + i; };
	inline int			LocalToGlobal( int i ) const { return *pLocalToGlobal( i ); };

	//-----------------------------------------------------------------------------
	// Purpose: Same as pSetting( int i ) above, except it translates away any markov groups first
	// Input  : i - index to retrieve
	// Output : flexsetting_t * - a non-markov underlying flexsetting_t
	//-----------------------------------------------------------------------------
	inline flexsetting_t *pTranslatedSetting( int i ) const
	{ 
		flexsetting_t *setting = (flexsetting_t *)(((byte *)this) + flexsettingindex) + i;
		// If this one is not a markov setting, return it
		if ( !setting->IsMarkov() )
		{
			return setting;
		}

		int newindex = setting->GetMarkovSetting( setting->currentindex );
		// Ack, this should never happen (the markov references something that is gone)
		//  Since there was a problem, 
		//  just return this setting anyway, sigh.
		if ( newindex == -1 )
		{
			return setting;
		}

		// Otherwise, recurse on the translated index
		// NOTE:  It's theoretically possible to have an infinite recursion if two markov
		//  groups reference each other.  The faceposer shouldn't create such groups,
		//  so I don't think this will ever actually occur -- ywb
		return pTranslatedSetting( newindex );
	}
};

//-----------------------------------------------------------------------------
	// Purpose: Retrieves a pointer to the flexweight_t, including resolving
	//  any markov chain hierarchy.  Because of this possibility, we return
	//  the number of settings in the weights array returned.  We'll generally
	//  call this function with i == 0
// Input  : *base - flexsettinghdr_t * pointer
//			i - index of flex setting to retrieve
//			**weights - destination for weights array starting at index i.
// Output : int
//-----------------------------------------------------------------------------
inline int flexsetting_t::psetting( byte *base, int i, flexweight_t **weights ) const
{ 
	// Assume failure to find index
	*weights = NULL;

	// Recurse if this is a markov setting
	if ( IsMarkov() )
	{
		// Find the current redirected index
		int settingnum = GetMarkovSetting( currentindex );
		if ( settingnum == -1 )
		{
			// Couldn't find currentindex in the markov list for this flex setting
			return -1;
		}

		// Follow the markov link instead
		flexsetting_t *setting = ( (flexsettinghdr_t *)base)->pSetting( settingnum );
		if ( !setting )
		{
			return -1;
		}

		// Recurse ( could support more than one level of markov chains this way )
		return setting->psetting( base, i, weights );
	}

	// Grab array pointer
	*weights = (flexweight_t *)(((byte *)this) + settingindex) + i;
	// Return true number of settings
	return numsettings;
};

#define STUDIO_CONST	1	// get float
#define STUDIO_FETCH1	2	// get Flexcontroller value
#define STUDIO_FETCH2	3	// get flex weight
#define STUDIO_ADD		4
#define STUDIO_SUB		5
#define STUDIO_MUL		6
#define STUDIO_DIV		7
#define STUDIO_NEG		8	// not implemented
#define STUDIO_EXP		9	// not implemented
#define STUDIO_OPEN		10	// only used in token parsing
#define STUDIO_CLOSE	11

// motion flags
#define STUDIO_X		0x00000001
#define STUDIO_Y		0x00000002	
#define STUDIO_Z		0x00000004
#define STUDIO_XR		0x00000008
#define STUDIO_YR		0x00000010
#define STUDIO_ZR		0x00000020

#define STUDIO_LX		0x00000040
#define STUDIO_LY		0x00000080
#define STUDIO_LZ		0x00000100
#define STUDIO_LXR		0x00000200
#define STUDIO_LYR		0x00000400
#define STUDIO_LZR		0x00000800

#define STUDIO_TYPES	0x0003FFFF
#define STUDIO_RLOOP	0x00040000	// controller that wraps shortest distance

// sequence flags
#define STUDIO_LOOPING	0x0001		// ending frame should be the same as the starting frame
#define STUDIO_SNAP		0x0002		// do not interpolate between previous animation and this one
#define STUDIO_DELTA	0x0004		// this sequence "adds" to the base sequences, not slerp blends
#define STUDIO_AUTOPLAY	0x0008		// temporary flag that forces the sequence to always play
#define STUDIO_POST		0x0010		// 
#define STUDIO_ALLZEROS	0x0020		// this animation/sequence has no real animation data
#define STUDIO_WEIGHT	0x0040		// 
#define STUDIO_SPLINE	0x0080		// 
#define STUDIO_REALTIME	0x0100		// 

void Studio_ConvertStudioHdrToNewVersion( studiohdr_t *pStudioHdr );
int LoadOldAnimation( const mstudioseqdesc_t *pSeqDesc, int index1, int index2);
//void DumpOldAnimation( studiohdr_t *pStudioHdr );
studiosharehdr_t *LoadSharedModel( char *pModelName );


#endif // STUDIO_H
