#ifndef ENGINE_STUDIO_MODEL_FILE_H
#define ENGINE_STUDIO_MODEL_FILE_H
#include <string>
#include <vector>
bool StudioReadModelFile(const std::string &name, std::vector<unsigned char> &out);
#endif
