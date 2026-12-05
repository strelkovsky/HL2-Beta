// Canonical key for model-cache files on the Source filesystem.
#ifndef ENGINE_STUDIO_CACHE_PATH_H
#define ENGINE_STUDIO_CACHE_PATH_H
#include <cctype>
#include <string>

inline std::string StudioCachePathKey(const std::string &name)
{
    std::string key=name;
    for (size_t i=0;i<key.size();++i)
        key[i]=key[i]=='\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(key[i])));
    return key;
}
#endif
