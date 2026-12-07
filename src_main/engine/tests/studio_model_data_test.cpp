#include "../studio_model_data.h"
#include <cassert>
#include <cstring>
#include <memory>
#include <utility>

static std::shared_ptr<StudioModelBuffer> MakeModel(int checksum)
{
    Studio44::studiohdr_t disk = {};
    std::memcpy(&disk.id, "IDST", 4);
    disk.version = 44;
    disk.checksum = checksum;
    disk.length = sizeof(disk);
    std::shared_ptr<StudioModelBuffer> model(new StudioModelBuffer);
    assert(model->Assign(reinterpret_cast<const unsigned char *>(&disk), sizeof(disk)));
    return model;
}

int main()
{
    StudioModelData empty;
    assert(!empty.header && !empty.bytes && empty.length == 0);
    std::shared_ptr<StudioModelBuffer> original = MakeModel(17);
    std::weak_ptr<StudioModelBuffer> originalLifetime = original;
    StudioModelData view(original);
    assert(view.Buffer() == original);
    StudioModelData copy = view;
    StudioModelData moved = std::move(view);
    assert(view.header && view.header->checksum == 17);
    assert(view.header && view.header->checksum == 17);
    assert(reinterpret_cast<const unsigned char *>(view.header) == view.bytes);
    assert(view.length == sizeof(Studio44::studiohdr_t));

    // Replacing/detaching a cache entry must not invalidate an existing view.
    original = MakeModel(42);
    assert(!originalLifetime.expired());
    assert(copy.header->checksum == 17);
    StudioModelData replacement(original);
    assert(replacement.header->checksum == 42);
    view = StudioModelData();
    moved = StudioModelData();
    assert(!originalLifetime.expired());
    copy = StudioModelData();
    assert(originalLifetime.expired());

    std::shared_ptr<StudioModelBuffer> uninitialized(new StudioModelBuffer);
    StudioModelData invalid(uninitialized);
    assert(!invalid.header && !invalid.bytes && invalid.length == 0);
    assert(!invalid.Buffer() && !empty.Buffer());
}
