// Synthetic on-disk bone record with an adjacent, relative name.
#ifndef ENGINE_TEST_STUDIO_TEST_BONE_H
#define ENGINE_TEST_STUDIO_TEST_BONE_H
#include "../../public/studio.h"
#include <cstring>
struct StudioTestBone
{
    StudioFormat::bone_t record;
    char name[32];
    explicit StudioTestBone(const char *text) : record{}, name{}
    {
        record.nameOffset=static_cast<int>(offsetof(StudioTestBone,name));
        record.parent=-1;
        std::strncpy(name,text,sizeof(name)-1);
    }
    const unsigned char *Data() const { return reinterpret_cast<const unsigned char *>(&record); }
};
#endif
