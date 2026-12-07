// A pinned view of one validated studio model allocation.
#ifndef ENGINE_STUDIO_MODEL_DATA_H
#define ENGINE_STUDIO_MODEL_DATA_H

#include "studio_model_buffer.h"
#include <memory>

struct StudioModelData
{
private:
    // Copies pin this allocation even after cache detach or replacement.
    std::shared_ptr<const StudioModelBuffer> owner;

public:
    StudioModelData() : header(NULL), bytes(NULL), length(0) {}
    // Keep moved-from views valid as well: implicit moves would transfer the
    // owner but leave their raw pointers behind.
    StudioModelData(const StudioModelData &) = default;
    StudioModelData &operator=(const StudioModelData &) = default;

    explicit StudioModelData(const std::shared_ptr<const StudioModelBuffer> &buffer)
        : owner(buffer), header(buffer ? buffer->Header() : NULL),
          bytes(header ? buffer->Data() : NULL), length(header ? buffer->Size() : 0)
    {
        if (!header) owner.reset();
    }

    // Keep the exact cache generation when another cache uses it as a key.
    std::shared_ptr<const StudioModelBuffer> Buffer() const { return owner; }

    const Studio44::studiohdr_t *header;
    const unsigned char *bytes;
    size_t length;
};

#endif
