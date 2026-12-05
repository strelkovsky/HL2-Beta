#include "../studio_gpu_cache.h"
#include <cassert>
#include <memory>
struct Model {}; struct Geometry {}; struct Gpu {};
int main()
{
    typedef StudioGpuCache<const Model *,Geometry,Gpu> Cache;
    Cache cache; Model a,b;
    std::shared_ptr<Geometry> first(new Geometry), second(new Geometry);
    std::shared_ptr<Gpu> rigid(new Gpu), animated(new Gpu), other(new Gpu);
    std::weak_ptr<Gpu> rigidLife=rigid, animatedLife=animated;
    assert(!cache.Store(NULL,first,first,rigid,false));
    assert(!cache.Store(&a,first,second,rigid,false));
    assert(cache.Store(&a,first,first,rigid,false));
    assert(cache.Store(&a,first,first,animated,true));
    assert(cache.Store(&b,first,first,other,true));
    assert(cache.Get(&a,first,false)==rigid && cache.Get(&a,first,true)==animated);
    rigid.reset(); assert(rigidLife.expired() && !cache.Get(&a,first,false));
    animated.reset(); assert(!animatedLife.expired() && cache.Get(&a,first,true));
    assert(!cache.Get(&a,second,true));
    assert(!cache.Store(&a,first,second,other,true));
    assert(cache.Store(&a,second,second,other,false));
    assert(animatedLife.expired() && !cache.Get(&a,first,true));
    assert(cache.Get(&b,first,true)==other);
    cache.Invalidate(&b); assert(!cache.Get(&b,first,true));
    cache.Clear(); assert(!cache.Get(&a,second,false));
}
