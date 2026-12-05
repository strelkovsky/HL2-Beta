#include "../studio_animation_buffer_cache.h"
#include <cassert>
#include <memory>
#include <utility>

static StudioAnimationBufferCache::Buffer Bytes(unsigned char marker)
{
    StudioAnimationBufferCache::Buffer result(16,0);
    result.back()=marker;
    return result;
}

int main()
{
    StudioAnimationBufferCache cache;
    std::shared_ptr<const StudioAnimationBufferCache::Buffer> a=cache.Acquire("models/Shared.ani",Bytes(1));
    assert(a && a==cache.Acquire("MODELS/shared.ANI",Bytes(1)));
    assert(a==cache.Acquire("MODELS\\shared.ANI",Bytes(1)));
    std::weak_ptr<const StudioAnimationBufferCache::Buffer> old=a;
    std::shared_ptr<const StudioAnimationBufferCache::Buffer> b=cache.Acquire("models/shared.ani",Bytes(2));
    assert(b && b!=a && a->back()==1 && b->back()==2);
    assert(b==cache.Acquire("models/shared.ani",Bytes(2)));
    assert(!cache.Acquire("models/shared.ani",StudioAnimationBufferCache::Buffer()));
    assert(!cache.Acquire("",Bytes(1)));
    assert(b==cache.Acquire("models/shared.ani",Bytes(2)));
    cache.Prune();
    assert(!old.expired());
    a.reset();
    assert(old.expired());
    b.reset();
    cache.Prune();
    assert(cache.Acquire("models/shared.ani",Bytes(1)));
}
