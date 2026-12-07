// Bounded MDL 44 readers for virtual-model data.
#ifndef ENGINE_MDL44_VIRTUAL_H
#define ENGINE_MDL44_VIRTUAL_H
#include "studio_virtual_model.h"

namespace Mdl44Virtual
{
    using StudioVirtual::Attachment;
    inline bool ReadAttachments(const unsigned char *bytes, size_t size, std::vector<Attachment> &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(bytes,size,sizeof(header),header) || !Studio44::AttachmentTableValid(header)) return false;
        std::vector<Attachment> result;
        for (int i=0;i<header.numlocalattachments;++i)
        {
            Attachment item={}; const char *name=NULL;
            const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(i)*92;
            std::memcpy(&item.flags,bytes+at+4,sizeof(item.flags));
            std::memcpy(&item.bone,bytes+at+8,sizeof(item.bone));
            item.valid=item.bone>=0 && item.bone<header.numbones &&
                Studio44::AttachmentName(bytes,size,header,i,name) &&
                Studio44::AttachmentLocalTransform(bytes,size,header,i,item.local);
            if (item.valid) item.name=name;
            result.push_back(item);
        }
        out.swap(result); return true;
    }
    // Global mstudioiklock_t records are header-relative, not sequence-relative.
    inline bool ReadAutoplayLocks(const unsigned char *bytes, size_t size, std::vector<Mdl44Sequence::IKLock> &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(bytes,size,sizeof(header),header) || header.numlocalikautoplaylocks<0 ||
            header.numlocalikautoplaylocks>256 || header.localikautoplaylockindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localikautoplaylockindex), stride=32;
        const size_t count=static_cast<size_t>(header.numlocalikautoplaylocks);
        if (start>length || count>(length-start)/stride) return false;
        std::vector<Mdl44Sequence::IKLock> result; result.reserve(count);
        for (size_t i=0;i<count;++i)
        {
            const size_t at=start+i*stride; Mdl44Sequence::IKLock lock;
            lock.chain=Mdl44Skeleton::ReadI32(bytes,at); lock.flags=Mdl44Skeleton::ReadI32(bytes,at+12);
            std::memcpy(&lock.positionWeight,bytes+at+4,4); std::memcpy(&lock.localRotationWeight,bytes+at+8,4);
            if (lock.chain<0 || !std::isfinite(lock.positionWeight) || !std::isfinite(lock.localRotationWeight) ||
                lock.positionWeight<0 || lock.positionWeight>1 || lock.localRotationWeight<0 || lock.localRotationWeight>1) return false;
            result.push_back(lock);
        }
        out.swap(result); return true;
    }

}
#endif
