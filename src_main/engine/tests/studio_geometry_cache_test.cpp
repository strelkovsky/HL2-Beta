#include "../studio_geometry_cache.h"
#include <cassert>
#include <memory>

struct Model {};
struct Source {};
struct Geometry {};
int main()
{
    typedef StudioGeometryCache<const Model *,Source,Geometry> Cache;
    Cache cache; Model a,b;
    std::shared_ptr<Source> first(new Source), second(new Source);
    std::shared_ptr<Geometry> geometry(new Geometry), other(new Geometry);
    std::weak_ptr<Geometry> lifetime=geometry;
    assert(!cache.Store(NULL,first,first,geometry));
    assert(!cache.Store(&a,first,second,geometry));
    assert(!cache.Store(&a,first,first,Cache::GeometryPtr()));
    assert(cache.Store(&a,first,first,geometry));
    assert(cache.Store(&b,first,first,other));
    assert(cache.Get(&a,first)==geometry && !cache.Get(&a,second));
    assert(!cache.Store(&a,first,second,other));
    assert(cache.Get(&a,first)==geometry);
    assert(cache.Store(&a,second,second,other));
    assert(!cache.Get(&a,first) && cache.Get(&a,second)==other);
    assert(cache.Store(&a,first,first,geometry));
    cache.Invalidate(&a); assert(!cache.Get(&a,first));
    assert(cache.Get(&b,first)==other && !lifetime.expired());
    geometry.reset(); assert(lifetime.expired());
    cache.Clear(); assert(!cache.Get(&b,first));
    // Replacing a model after detach must not expose the old entry, even if
    // an external owner still holds the old geometry and header.
    std::shared_ptr<Geometry> pinned(new Geometry);
    assert(cache.Store(&a,first,first,pinned));
    cache.Invalidate(&a);
    assert(!cache.Get(&a,first));
    assert(cache.Store(&a,second,second,other));
    assert(!cache.Get(&a,first) && cache.Get(&a,second)==other && pinned);
    assert(!cache.Store(&a,first,second,pinned));
    cache.Clear(); assert(!cache.Get(&a,second));
}
