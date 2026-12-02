// Owned, relocatable MDL 44 data. The header lives at the beginning of the
// same allocation as the offset-based records, like the SE2007 model cache.
#ifndef ENGINE_STUDIO_MODEL_BUFFER_H
#define ENGINE_STUDIO_MODEL_BUFFER_H
#include "studio44.h"
#include <cstring>
#include <new>

class StudioModelBuffer
{
public:
    StudioModelBuffer() : m_bytes(NULL), m_length(0) {}
    ~StudioModelBuffer() { Clear(); }
    void Clear() { delete[] m_bytes; m_bytes = NULL; m_length = 0; }

    bool Assign(const unsigned char *source, size_t size)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(source,size,sizeof(header),header)) return false;
        const size_t length=static_cast<size_t>(header.length);
        unsigned char *bytes=new (std::nothrow) unsigned char[length];
        if (!bytes) return false;
        std::memcpy(bytes,source,length);
        // Begin the lifetime of the typed header in its own aligned storage;
        // all offsets remain relative to this address.
        new (bytes) Studio44::studiohdr_t(header);
        delete[] m_bytes;
        m_bytes=bytes; m_length=length;
        return true;
    }
    const Studio44::studiohdr_t *Header() const
    { return m_bytes ? reinterpret_cast<const Studio44::studiohdr_t *>(m_bytes) : NULL; }
    const unsigned char *Data() const { return m_bytes; }
    size_t Size() const { return m_length; }
private:
    StudioModelBuffer(const StudioModelBuffer &);
    StudioModelBuffer &operator=(const StudioModelBuffer &);
    unsigned char *m_bytes;
    size_t m_length;
};
#endif
