#include "../studio_model_buffer_cache.h"
#include <cassert>
#include <cstring>
#include <vector>

static std::vector<unsigned char> Model(unsigned char marker)
{
    Studio44::studiohdr_t header={};
    std::memcpy(&header.id,"IDST",4);
    header.version=44;
    header.length=sizeof(header)+1;
    std::vector<unsigned char> bytes(header.length);
    std::memcpy(bytes.data(),&header,sizeof(header));
    bytes.back()=marker;
    return bytes;
}

int main()
{
    StudioModelBufferCache cache;
    const std::vector<unsigned char> one=Model(1), two=Model(2);
    std::shared_ptr<const StudioModelBuffer> a=cache.Acquire("models/Shared.mdl",one.data(),one.size());
    assert(a && a==cache.Acquire("MODELS/shared.MDL",one.data(),one.size()));
    assert(a==cache.Acquire("MODELS\\shared.MDL",one.data(),one.size()));
    // A standalone root and the same included MDL must share one allocation.
    std::shared_ptr<const StudioModelBuffer> root=cache.Acquire("models/shared.mdl",one.data(),one.size());
    assert(root==a && root->Data()==a->Data());
    root.reset();
    assert(a && a->Data()[a->Size()-1]==1);
    std::weak_ptr<const StudioModelBuffer> old=a;
    std::shared_ptr<const StudioModelBuffer> b=cache.Acquire("models/shared.mdl",two.data(),two.size());
    assert(b && b!=a && a->Data()[a->Size()-1]==1 && b->Data()[b->Size()-1]==2);
    assert(b==cache.Acquire("models/shared.mdl",two.data(),two.size()));
    std::vector<unsigned char> invalid=two;
    invalid[4]=37;
    assert(!cache.Acquire("models/shared.mdl",invalid.data(),invalid.size()));
    assert(b==cache.Acquire("models/shared.mdl",two.data(),two.size()));
    std::vector<unsigned char> trailing=two;
    trailing.push_back(3);
    // File padding is not part of the header's validated model allocation.
    assert(b==cache.Acquire("models/shared.mdl",trailing.data(),trailing.size()));
    trailing.resize(two.size()-1);
    assert(!cache.Acquire("models/shared.mdl",trailing.data(),trailing.size()));
    cache.Prune();
    assert(!old.expired());
    a.reset();
    assert(old.expired());
    b.reset();
    cache.Prune();
    assert(cache.Acquire("models/shared.mdl",one.data(),one.size()));
}
