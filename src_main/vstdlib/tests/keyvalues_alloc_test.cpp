// Exercise the exported KeyValues allocator through the original vstdlib interface.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "vstdlib/IKeyValuesSystem.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    HMODULE module = LoadLibraryA(argv[1]);
    CHECK(module != NULL);
    typedef IKeyValuesSystem *(__cdecl *Factory)();
    Factory factory = reinterpret_cast<Factory>(GetProcAddress(module, "KeyValuesSystem"));
    CHECK(factory != NULL);
    IKeyValuesSystem *kv = factory();
    CHECK(kv != NULL);
    void *first = kv->AllocKeyValuesMemory(16);
    CHECK(first != NULL);
    kv->FreeKeyValuesMemory(NULL);
    std::memset(first, 0x37, 16);
    // Register a larger version after the first allocation, then request sizes
    // both below and above it. Older clients must remain safe to free.
    kv->RegisterSizeofKeyValues(512);
    void *big = kv->AllocKeyValuesMemory(8192);
    if (!big) { kv->FreeKeyValuesMemory(first); std::fputs("FAIL: large allocation after first allocation\n", stderr); return 1; }
    std::memset(big, 0xA6, 8192);
    kv->FreeKeyValuesMemory(first);
    CHECK(static_cast<unsigned char *>(big)[8191] == 0xA6);
    kv->FreeKeyValuesMemory(big);
    CHECK(kv->AllocKeyValuesMemory(-1) == NULL);
    const int sizes[] = {1, 24, 48, 513, 4096, 65536, 1048576};
    std::vector<void *> blocks;
    for (int i = 0; i < 7; ++i) {
        void *block = kv->AllocKeyValuesMemory(sizes[i]); CHECK(block != NULL);
        std::memset(block, i + 1, sizes[i]); blocks.push_back(block);
    }
    for (int i = 6; i >= 0; --i) {
        CHECK(static_cast<unsigned char *>(blocks[i])[0] == i + 1);
        CHECK(static_cast<unsigned char *>(blocks[i])[sizes[i] - 1] == i + 1);
        kv->FreeKeyValuesMemory(blocks[i]);
    }
    blocks.clear();
    for (int i = 0; i < 2048; ++i) {
        int size = 8 + (i % 257);
        void *block = kv->AllocKeyValuesMemory(size); CHECK(block != NULL);
        std::memset(block, i & 0xFF, size); blocks.push_back(block);
    }
    for (int i = 2047; i >= 0; --i) {
        int size = 8 + (i % 257);
        CHECK(static_cast<unsigned char *>(blocks[i])[size - 1] == (i & 0xFF));
        kv->FreeKeyValuesMemory(blocks[i]);
    }
    HKeySymbol name = kv->GetSymbolForString("KeyValuesAllocTest");
    HKeySymbol same = kv->GetSymbolForString("keyvaluesalloctest");
    CHECK(name == same && !std::strcmp(kv->GetStringForSymbol(name), "KeyValuesAllocTest"));
    std::puts("KeyValues allocator integration test passed");
    return 0;
}
