// MDL v44 on-disk studio header, based on Valve SE2007 studiohdr_t.
// Legacy game code still uses the v37 studiohdr_t in studio.h. This namespace
// makes the ABI distinction explicit while consumers are migrated.
#ifndef STUDIO44_H
#define STUDIO44_H
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace Studio44
{
    // Caller validates the containing span. memcpy permits unaligned MDL/ANI data.
    inline uint32_t ReadU32(const unsigned char *data,size_t offset)
    { uint32_t value; std::memcpy(&value,data+offset,sizeof(value)); return value; }
    inline int32_t ReadI32(const unsigned char *data,size_t offset)
    { int32_t value; std::memcpy(&value,data+offset,sizeof(value)); return value; }
    struct studiohdr_t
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
    static_assert(sizeof(studiohdr_t)==408,"MDL 44 disk header layout");
    static_assert(offsetof(studiohdr_t,length)==76,"MDL 44 length layout");
    static_assert(offsetof(studiohdr_t,numbones)==156,"MDL 44 bone layout");
    static_assert(offsetof(studiohdr_t,numlocalanim)==180,"MDL 44 animation layout");
    static_assert(offsetof(studiohdr_t,numlocalseq)==188,"MDL 44 sequence layout");
    static_assert(offsetof(studiohdr_t,numtextures)==204,"MDL 44 material layout");
    static_assert(offsetof(studiohdr_t,numbodyparts)==232,"MDL 44 body layout");
    static_assert(offsetof(studiohdr_t,numincludemodels)==336,"MDL 44 include layout");
    static_assert(offsetof(studiohdr_t,numanimblocks)==352,"MDL 44 block layout");
    static_assert(offsetof(studiohdr_t,animblockModel)==360,"MDL 44 anim block runtime slot");
    static_assert(offsetof(studiohdr_t,bonetablebynameindex)==364,"MDL 44 bone table layout");
    static_assert(offsetof(studiohdr_t,vertexBase)==368,"MDL 44 vertex runtime slot");
    static_assert(offsetof(studiohdr_t,constdirectionallightdot)==376,"MDL 44 lighting layout");
    static_assert(offsetof(studiohdr_t,reserved)==380,"MDL 44 reserved layout");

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
    inline bool Bone(const unsigned char *bytes, size_t size, const studiohdr_t &header, int index,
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
    inline bool LocalSequenceActivityWeight(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool LocalSequenceFade(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool LocalSequenceBounds(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool LocalSequenceString(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool TextureName(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool TexturePath(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool SkinMaterial(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool HitboxSet(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool Hitbox(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool SurfaceProperty(const unsigned char *bytes, size_t size, const studiohdr_t &header, const char *&name)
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
    inline bool Bounds(const studiohdr_t &header, bool render, float mins[3], float maxs[3])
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
    inline bool FlexDescription(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool BoneController(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool AttachmentTableValid(const studiohdr_t &header)
    {
        if (header.length<0 || header.numlocalattachments<0 || header.localattachmentindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localattachmentindex);
        return start<=length && static_cast<size_t>(header.numlocalattachments)<=(length-start)/92;
    }

    // Attachment names are relative to their 92-byte records and belong to the MDL buffer.
    inline bool AttachmentName(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline int MatchingAttachments(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool AttachmentFlags(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool AttachmentLocalTransform(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool GeometryBodyPart(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool GeometryModel(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool GeometryMesh(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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

    inline bool BodyPart(const unsigned char *bytes, size_t size, const studiohdr_t &header,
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
    inline bool VertexCount(const unsigned char *bytes, size_t size, const studiohdr_t &header, int64_t &out)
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
    inline bool BodyVariations(const unsigned char *bytes, size_t size, const studiohdr_t &header, int &out)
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
    inline bool ReadHeader(const unsigned char *bytes, size_t size, size_t required, studiohdr_t &out)
    {
        if (!bytes || required<80 || required>sizeof(out) || size<required || std::memcmp(bytes,"IDST",4)) return false;
        studiohdr_t header={};
        // Read the fixed prefix first; never copy bytes outside the declared MDL.
        std::memcpy(&header,bytes,80);
        if((header.version<44 || header.version>48) || header.length<0 || static_cast<size_t>(header.length)<required ||
           static_cast<size_t>(header.length)>size) return false;
        const size_t length=static_cast<size_t>(header.length);
        std::memcpy(&header,bytes,length<sizeof(header)?length:sizeof(header));
        out=header; return true;
    }

    // Validate the on-disk bone array and its parent graph before publishing
    // views. Input storage must outlive the returned table.
    inline bool ReadBoneTable(const unsigned char *data,size_t size,BoneTable &out)
    {
        studiohdr_t header;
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
#endif
