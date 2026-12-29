// Integration test for stored files in a BSP ZIP. Run with the test DLL and fixture paths.
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <climits>
#include <io.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include <thread>
#include <string>
#include <vector>
#include "filesystem.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 3 || argc == 4 || argc == 5 || argc == 7);
    HMODULE module = LoadLibraryA(argv[1]);
    CHECK(module != NULL);
    CreateInterfaceFn factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
    CHECK(factory != NULL);
    IFileSystem *fs = static_cast<IFileSystem *>(factory(FILESYSTEM_INTERFACE_VERSION, NULL));
    CHECK(fs != NULL);
    CHECK(fs->Connect(NULL));
    CHECK(fs->Init() == INIT_OK);
    char directory[MAX_PATH];
    std::strncpy(directory, argv[2], sizeof(directory) - 1);
    directory[sizeof(directory) - 1] = 0;
    char *slash = std::strrchr(directory, '\\');
    CHECK(slash != NULL);
    *slash = 0;
    fs->AddSearchPath(directory, "GAME");
    fs->AddSearchPath(argv[2], "GAME");
    if (argc == 5) {
        CHECK(!std::strcmp(argv[3], "reject"));
        CHECK(!fs->FileExists("a.txt", "GAME"));
        fs->AddSearchPath(argv[4], "GAME");
        FileHandle_t file = fs->Open("a.txt", "rb", "GAME");
        CHECK(file != NULL);
        char bytes[10];
        CHECK(fs->Read(bytes, sizeof(bytes), file) == sizeof(bytes));
        CHECK(!std::memcmp(bytes, "abcdefghij", sizeof(bytes)));
        fs->Close(file); fs->Shutdown(); fs->Disconnect();
        std::puts("Invalid archive rejected; valid archive mounted"); return 0;
    }
    if (argc == 4) {
        CHECK(!std::strcmp(argv[3], "mapid"));
        bool found = fs->FileExists("a.txt", "GAME");
        fs->Shutdown(); fs->Disconnect();
        if (!found) { std::fputs("FAIL: map entry unavailable through GAME\n", stderr); return 1; }
        std::puts("Map GAME path ID test passed"); return 0;
    }
    if (argc == 7) {
        std::vector<char> expected[2];
        FileHandle_t handles[2] = {};
        for (int i = 0; i < 2; ++i) {
            FILE *input = std::fopen(argv[5 + i], "rb"); CHECK(input != NULL);
            std::fseek(input, 0, SEEK_END); long n = std::ftell(input); CHECK(n > 5);
            std::rewind(input); expected[i].resize(n);
            CHECK(std::fread(expected[i].data(), 1, n, input) == static_cast<size_t>(n));
            std::fclose(input);
            handles[i] = fs->Open(argv[3 + i], "rb", "GAME"); CHECK(handles[i] != NULL);
            CHECK(fs->Size(handles[i]) == expected[i].size());
        }
        char tmp[17]; size_t pos[2] = {};
        while (pos[0] < expected[0].size() || pos[1] < expected[1].size()) {
            for (int i = 0; i < 2; ++i) {
                int count = fs->Read(tmp, sizeof(tmp), handles[i]);
                CHECK(count >= 0 && pos[i] + count <= expected[i].size());
                CHECK(!std::memcmp(tmp, expected[i].data() + pos[i], count)); pos[i] += count;
            }
        }
        for (int i = 0; i < 2; ++i) {
            CHECK(fs->EndOfFile(handles[i]));
            fs->Seek(handles[i], -5, FILESYSTEM_SEEK_TAIL);
            CHECK(fs->Read(tmp, sizeof(tmp), handles[i]) == 5);
            CHECK(!std::memcmp(tmp, expected[i].data() + expected[i].size() - 5, 5));
            fs->Close(handles[i]);
        }
        fs->Shutdown(); fs->Disconnect();
        std::puts("Real BSP archive tests passed"); return 0;
    }
    // Absolute disk paths are resolved directly, as in SE2007, independent of path ID.
    std::string absoluteFile = std::string(directory) + "\\loose.txt";
    std::string absoluteDir = std::string(directory) + "\\find_a";
    CHECK(fs->IsFileWritable(absoluteFile.c_str(), "WRONG"));
    CHECK(_chmod(absoluteFile.c_str(), _S_IREAD) == 0);
    bool readonlyRejected = !fs->IsFileWritable(absoluteFile.c_str(), "GAME");
    CHECK(_chmod(absoluteFile.c_str(), _S_IREAD | _S_IWRITE) == 0);
    CHECK(readonlyRejected);
    CHECK(!fs->IsFileWritable((absoluteFile + ".missing").c_str(), "GAME"));
    CHECK(fs->IsDirectory(absoluteDir.c_str(), "WRONG"));
    CHECK(fs->IsDirectory((absoluteDir + "\\").c_str(), "GAME"));
    CHECK(!fs->IsDirectory(absoluteFile.c_str(), "GAME"));
    CHECK(fs->IsDirectory("find_a/", "GAME"));
    CHECK(fs->IsFileWritable("loose.txt", "GAME"));
    CHECK(!fs->IsFileWritable("a.txt", "GAME"));
    // Search path ID and ZIP ordering match the directory that owns the archives.
    std::string packages = std::string(directory) + "\\packages";
    fs->AddSearchPath(packages.c_str(), "PACKTEST", PATH_ADD_TO_HEAD);
    CHECK(fs->FileExists("priority.txt", "PACKTEST"));
    CHECK(!fs->FileExists("priority.txt", "GAME"));
    FileHandle_t priority = fs->Open("priority.txt", "rb", "PACKTEST");
    FileHandle_t old = fs->Open("only0.txt", "rb", "PACKTEST");
    FileHandle_t newer = fs->Open("only1.txt", "rb", "PACKTEST");
    FileHandle_t inDirectory = fs->Open("loose_priority.txt", "rb", "PACKTEST");
    CHECK(priority && old && newer && inDirectory);
    char zipbuf[20] = {};
    CHECK(fs->Read(zipbuf, 8, priority) == 8 && !std::memcmp(zipbuf, "archive1", 8));
    CHECK(fs->Read(zipbuf, 6, old) == 6 && !std::memcmp(zipbuf, "entry0", 6));
    CHECK(fs->Read(zipbuf, 6, newer) == 6 && !std::memcmp(zipbuf, "entry1", 6));
    CHECK(fs->Read(zipbuf, 9, inDirectory) == 9 && !std::memcmp(zipbuf, "directory", 9));
    fs->Close(inDirectory); fs->Close(newer); fs->Close(old); fs->Close(priority);
    CHECK(fs->RemoveSearchPath(packages.c_str(), "PACKTEST"));
    CHECK(!fs->FileExists("priority.txt", "PACKTEST"));
    fs->AddSearchPath(packages.c_str(), "PACKTAIL", PATH_ADD_TO_TAIL);
    priority = fs->Open("priority.txt", "rb", "PACKTAIL");
    CHECK(priority && fs->Read(zipbuf, 8, priority) == 8 && !std::memcmp(zipbuf, "archive1", 8));
    fs->Close(priority);
    CHECK(fs->RemoveSearchPath(packages.c_str(), "PACKTAIL"));

    // A read-only overlay wins reads but must never receive writes.
    std::string writeRoot = std::string(directory) + "\\find_a";
    std::string readRoot = std::string(directory) + "\\find_b";
    std::string baseFile = writeRoot + "\\overlay_probe.txt";
    std::string overlayFile = readRoot + "\\overlay_probe.txt";
    FILE *disk = std::fopen(baseFile.c_str(), "wb"); CHECK(disk); CHECK(std::fwrite("base", 1, 4, disk) == 4); std::fclose(disk);
    disk = std::fopen(overlayFile.c_str(), "wb"); CHECK(disk); CHECK(std::fwrite("local", 1, 5, disk) == 5); std::fclose(disk);
    fs->AddSearchPath(writeRoot.c_str(), "ROTEST", PATH_ADD_TO_HEAD);
    fs->AddSearchPath(readRoot.c_str(), "ROTEST", PATH_ADD_TO_HEAD_READONLY);
    FileHandle_t overlayRead = fs->Open("overlay_probe.txt", "rb", "ROTEST"); CHECK(overlayRead);
    char overlayBytes[6] = {}; CHECK(fs->Read(overlayBytes, 5, overlayRead) == 5 && !std::memcmp(overlayBytes, "local", 5)); fs->Close(overlayRead);
    FileHandle_t overlayWrite = fs->Open("write_probe.txt", "wb", "ROTEST"); CHECK(overlayWrite);
    CHECK(fs->Write("output", 6, overlayWrite) == 6); fs->Close(overlayWrite);
    std::string expectedWrite = writeRoot + "\\write_probe.txt";
    std::string forbiddenWrite = readRoot + "\\write_probe.txt";
    CHECK(_access(expectedWrite.c_str(), 0) == 0 && _access(forbiddenWrite.c_str(), 0) != 0);
    CHECK(fs->RemoveSearchPath(readRoot.c_str(), "ROTEST")); CHECK(fs->RemoveSearchPath(writeRoot.c_str(), "ROTEST"));
    CHECK(std::remove(baseFile.c_str()) == 0); CHECK(std::remove(overlayFile.c_str()) == 0); CHECK(std::remove(expectedWrite.c_str()) == 0);

    // Closing one search must not invalidate another search's handle.
    FileFindHandle_t findA = FILESYSTEM_INVALID_FIND_HANDLE, findB = FILESYSTEM_INVALID_FIND_HANDLE;
    CHECK(fs->FindFirst("find_a/*.txt", &findA) && findA != FILESYSTEM_INVALID_FIND_HANDLE);
    CHECK(fs->FindFirst("find_b/*.txt", &findB) && findB != FILESYSTEM_INVALID_FIND_HANDLE && findA != findB);
    CHECK(!fs->FindIsDirectory(findB));
    fs->FindClose(findA);
    CHECK(fs->FindNext(findB) != NULL);
    CHECK(fs->FindNext(findB) != NULL);
    CHECK(fs->FindNext(findB) == NULL);
    fs->FindClose(findB);
    CHECK(fs->FindNext(findB) == NULL && !fs->FindIsDirectory(findB));
    fs->FindClose(findB);
    CHECK(fs->FindNext(FILESYSTEM_INVALID_FIND_HANDLE) == NULL);
    CHECK(!fs->FindIsDirectory(FILESYSTEM_INVALID_FIND_HANDLE));
    fs->FindClose(FILESYSTEM_INVALID_FIND_HANDLE);
    // Reusing a closed slot must not disturb another live search.
    CHECK(fs->FindFirst("find_a/*.txt", &findA));
    CHECK(fs->FindFirst("find_b/*.txt", &findB));
    fs->FindClose(findA);
    FileFindHandle_t reused = FILESYSTEM_INVALID_FIND_HANDLE;
    CHECK(fs->FindFirst("find_a/*.txt", &reused) && reused != findB);
    CHECK(fs->FindNext(findB) != NULL);
    fs->FindClose(reused);
    CHECK(fs->FindNext(findB) != NULL);
    fs->FindClose(findB);
    FileFindHandle_t missing = 42;
    CHECK(fs->FindFirst("find_a/*.does-not-exist", &missing) == NULL);
    CHECK(missing == FILESYSTEM_INVALID_FIND_HANDLE);

    // Distinct search paths may contain the same filename. Return the first
    // match only, including for wildcard patterns without a directory prefix.
    std::string primary = std::string(directory) + "\\dup_primary";
    std::string secondary = std::string(directory) + "\\dup_secondary";
    fs->AddSearchPath(secondary.c_str(), "DUP", PATH_ADD_TO_HEAD);
    fs->AddSearchPath(primary.c_str(), "DUP", PATH_ADD_TO_HEAD);
    FileHandle_t shared = fs->Open("shared.dem", "rb", "DUP"); CHECK(shared != NULL);
    CHECK(fs->Read(zipbuf, 11, shared) == 11 && !std::memcmp(zipbuf, "dup_primary", 11));
    fs->Close(shared);
    FileFindHandle_t dupA = FILESYSTEM_INVALID_FIND_HANDLE, dupB = FILESYSTEM_INVALID_FIND_HANDLE;
    const char *entryA = fs->FindFirst("*.dem", &dupA); CHECK(entryA != NULL);
    std::vector<std::string> namesA; namesA.push_back(entryA);
    const char *entryB = fs->FindFirst("*.dem", &dupB); CHECK(entryB != NULL);
    std::vector<std::string> namesB; namesB.push_back(entryB);
    while ((entryA = fs->FindNext(dupA)) != NULL) namesA.push_back(entryA);
    fs->FindClose(dupA);
    while ((entryB = fs->FindNext(dupB)) != NULL) namesB.push_back(entryB);
    fs->FindClose(dupB);
    CHECK(namesA.size() == 3 && namesB.size() == 3);
    std::vector<FileFindHandle_t> searches;
    for (int i = 0; i < 64; ++i) {
        FileFindHandle_t h = FILESYSTEM_INVALID_FIND_HANDLE;
        CHECK(fs->FindFirst("*.dem", &h) != NULL); searches.push_back(h);
    }
    for (size_t i = 0; i < searches.size(); i += 2) fs->FindClose(searches[i]);
    for (size_t i = 1; i < searches.size(); i += 2) {
        int count = 1;
        while (fs->FindNext(searches[i])) ++count;
        CHECK(count == 3); fs->FindClose(searches[i]);
    }
    bool sawShared = false;
    for (size_t i = 0; i < namesA.size(); ++i) {
        if (_stricmp(namesA[i].c_str(), "shared.dem") == 0) {
            CHECK(namesA[i] == "shared.dem"); sawShared = true; // Higher-priority spelling.
        }
        for (size_t j = i + 1; j < namesA.size(); ++j)
            CHECK(_stricmp(namesA[i].c_str(), namesA[j].c_str()) != 0);
    }
    CHECK(sawShared);
    for (size_t i = 0; i < namesB.size(); ++i)
        for (size_t j = i + 1; j < namesB.size(); ++j)
            CHECK(_stricmp(namesB[i].c_str(), namesB[j].c_str()) != 0);
    FileFindHandle_t nested = FILESYSTEM_INVALID_FIND_HANDLE;
    CHECK(fs->FindFirst("nested/*.cfg", &nested) != NULL);
    CHECK(fs->FindNext(nested) == NULL); fs->FindClose(nested);
    CHECK(fs->RemoveSearchPath(primary.c_str(), "DUP"));
    CHECK(fs->RemoveSearchPath(secondary.c_str(), "DUP"));

    // File operations must reject overlong relative paths without changing files.
    char processName[40]; std::sprintf(processName, "fs_write_%08lx", GetCurrentProcessId());
    // GameInfo service paths are only visible through their explicit path IDs.
    for (const char *id : { "GAMEBIN", "MOD", "EXECUTABLE_PATH", "DEFAULT_WRITE_PATH" }) {
        fs->AddSearchPath(primary.c_str(), id, PATH_ADD_TO_HEAD);
        CHECK(fs->FileExists("primary.dem", id));
        std::string qualified = std::string("//") + id + "/primary.dem";
        char path[MAX_PATH];
        int length = fs->GetLocalPathLen(qualified.c_str());
        CHECK(length > 0 && length < MAX_PATH);
        CHECK(fs->GetLocalPath(qualified.c_str(), path) == path);
        CHECK(std::strlen(path) == length && _access(path, 0) == 0);
        CHECK(!fs->GetLocalPathLen("primary.dem") && !fs->GetLocalPath("primary.dem", path));
        CHECK(!fs->FileExists("primary.dem") && !fs->Open("primary.dem", "rb"));
        CHECK(fs->FindFirst("primary.dem", &missing) == NULL);
        CHECK(fs->RemoveSearchPath(primary.c_str(), id));
    }
    fs->AddSearchPath(secondary.c_str(), "DEFAULT_WRITE_PATH");
    for (const char *id : { "", "GAME" }) {
        FileHandle_t file = fs->Open(processName, "wb", *id ? id : NULL);
        CHECK(file != NULL);
        fs->Close(file);
        CHECK(fs->FileExists(processName, "DEFAULT_WRITE_PATH"));
        CHECK(!fs->FileExists(processName, "GAME"));
        fs->RemoveFile(processName, "DEFAULT_WRITE_PATH");
    }
    CHECK(fs->RemoveSearchPath(secondary.c_str(), "DEFAULT_WRITE_PATH"));

    std::string ioDir = std::string(processName) + "\\nested";
    fs->CreateDirHierarchy(ioDir.c_str(), "GAME");
    std::string original = ioDir + "\\original.txt";
    std::string renamed = ioDir + "\\renamed.txt";
    FileHandle_t output = fs->Open(original.c_str(), "wb", "GAME"); CHECK(output != NULL);
    CHECK(fs->Write("payload", 7, output) == 7); fs->Close(output);
    std::string tooLong = std::string(processName) + "\\" + std::string(MAX_PATH + 50, 'x');
    CHECK(fs->Open(tooLong.c_str(), "wb", "GAME") == NULL);
    fs->CreateDirHierarchy(tooLong.c_str(), "GAME");
    fs->RemoveFile(tooLong.c_str(), "GAME");
    fs->RenameFile(original.c_str(), tooLong.c_str(), "GAME");
    CHECK(fs->FileExists(original.c_str(), "GAME"));
    fs->RenameFile(tooLong.c_str(), renamed.c_str(), "GAME");
    CHECK(fs->FileExists(original.c_str(), "GAME") && !fs->FileExists(renamed.c_str(), "GAME"));
    fs->RenameFile(original.c_str(), renamed.c_str(), "GAME");
    CHECK(!fs->FileExists(original.c_str(), "GAME") && fs->FileExists(renamed.c_str(), "GAME"));
    FileHandle_t input = fs->Open(renamed.c_str(), "rb", "GAME"); CHECK(input != NULL);
    CHECK(fs->Read(zipbuf, 7, input) == 7 && !std::memcmp(zipbuf, "payload", 7)); fs->Close(input);
    fs->RemoveFile(renamed.c_str(), "GAME"); CHECK(!fs->FileExists(renamed.c_str(), "GAME"));
    CHECK(RemoveDirectoryA((std::string(directory) + "\\" + ioDir).c_str()));
    CHECK(RemoveDirectoryA((std::string(directory) + "\\" + processName).c_str()));
    // Exactly MAX_PATH-1 bytes including the write directory must fit.
    size_t baseLength = std::strlen(directory) + 1;
    CHECK(baseLength < MAX_PATH - 2 && MAX_PATH - 1 - baseLength <= 255);
    std::string exact(MAX_PATH - 1 - baseLength, 'q');
    output = fs->Open(exact.c_str(), "wb", "GAME"); CHECK(output != NULL); fs->Close(output);
    CHECK(fs->FileExists(exact.c_str(), "GAME")); fs->RemoveFile(exact.c_str(), "GAME");
    CHECK(!fs->FileExists(exact.c_str(), "GAME"));
    std::string oneTooLong = exact + "q";
    CHECK(fs->Open(oneTooLong.c_str(), "wb", "GAME") == NULL);

    CHECK(fs->FileExists("a.txt", "GAME"));
    CHECK(!fs->FileExists("a.txt", "WRONG"));
    FileHandle_t a = fs->Open("a.txt", "rb", "GAME");
    FileHandle_t b = fs->Open("b.txt", "rb", "GAME");
    FileHandle_t empty = fs->Open("empty.txt", "rb");
    FileHandle_t same = fs->Open("a.txt", "rb");
    FileHandle_t loose = fs->Open("loose.txt", "rb");
    CHECK(a && b && empty && same && loose);
    CHECK(fs->Size(a) == 10 && fs->Size(b) == 8 && fs->Size(empty) == 0);
    char buf[64] = {};
    CHECK(fs->Read(buf, 3, a) == 3 && !std::memcmp(buf, "abc", 3));
    CHECK(fs->Read(buf, 2, b) == 2 && !std::memcmp(buf, "01", 2));
    CHECK(fs->Tell(a) == 3 && fs->Tell(b) == 2 && fs->Tell(same) == 0);
    CHECK(fs->Read(buf, 2, same) == 2 && !std::memcmp(buf, "ab", 2));
    CHECK(fs->Tell(a) == 3);
    CHECK(fs->Read(buf, 2, loose) == 2 && !std::memcmp(buf, "lo", 2));
    fs->Seek(loose, -2, FILESYSTEM_SEEK_TAIL);
    CHECK(fs->Tell(loose) == 3 && fs->Read(buf, 2, loose) == 2 && !std::memcmp(buf, "se", 2));
    CHECK(fs->Read(buf, 3, a) == 3 && !std::memcmp(buf, "def", 3));
    fs->Seek(a, -2, FILESYSTEM_SEEK_CURRENT);
    CHECK(fs->Tell(a) == 4 && fs->Read(buf, 3, a) == 3 && !std::memcmp(buf, "efg", 3));
    fs->Seek(a, -3, FILESYSTEM_SEEK_TAIL);
    CHECK(fs->Tell(a) == 7 && fs->Read(buf, sizeof(buf), a) == 3 && !std::memcmp(buf, "hij", 3));
    CHECK(fs->EndOfFile(a) && fs->Read(buf, 1, a) == 0);
    CHECK(fs->Tell(b) == 2 && fs->Read(buf, 2, b) == 2 && !std::memcmp(buf, "23", 2));
    fs->Seek(a, -100, FILESYSTEM_SEEK_HEAD); CHECK(fs->Tell(a) == 0);
    fs->Seek(a, 100, FILESYSTEM_SEEK_HEAD); CHECK(fs->Tell(a) == 10);
    fs->Seek(a, INT_MAX, FILESYSTEM_SEEK_CURRENT); CHECK(fs->Tell(a) == 10);
    fs->Seek(a, INT_MIN, FILESYSTEM_SEEK_CURRENT); CHECK(fs->Tell(a) == 0);
    fs->Seek(a, 1, FILESYSTEM_SEEK_TAIL); CHECK(fs->Tell(a) == 10);
    CHECK(fs->Read(buf, -1, a) == 0 && fs->Tell(a) == 10);
    CHECK(fs->EndOfFile(empty) && fs->Read(buf, 1, empty) == 0);
    FileHandle_t lines = fs->Open("lines.txt", "rb");
    CHECK(lines != NULL);
    CHECK(fs->ReadLine(buf, 3, lines) && !std::strcmp(buf, "on"));
    CHECK(fs->Tell(lines) == 2);
    CHECK(fs->ReadLine(buf, sizeof(buf), lines) && !std::strcmp(buf, "e\n"));
    CHECK(fs->Read(buf, 2, b) == 2 && !std::memcmp(buf, "45", 2));
    CHECK(fs->ReadLine(buf, sizeof(buf), lines) && !std::strcmp(buf, "tail"));
    CHECK(fs->EndOfFile(lines) && fs->ReadLine(buf, sizeof(buf), lines) == NULL);
    std::atomic<bool> good(true);
    auto worker = [&](FileHandle_t f, const char *expected, int length) {
        char tmp[16];
        for (int i = 0; i < 20000; ++i) {
            fs->Seek(f, 0, FILESYSTEM_SEEK_HEAD);
            if (fs->Read(tmp, length, f) != length || std::memcmp(tmp, expected, length)) { good = false; break; }
        }
    };
    std::thread t1(worker, a, "abcdefghij", 10), t2(worker, b, "01234567", 8);
    t1.join(); t2.join(); CHECK(good);
    fs->Close(loose); fs->Close(same); fs->Close(lines); fs->Close(empty); fs->Close(b); fs->Close(a);
    // Map paths retain GAME, can be removed by name, and recognize .BSP case-insensitively.
    CHECK(!fs->RemoveSearchPath(argv[2], "WRONG"));
    CHECK(fs->FileExists("a.txt", "GAME"));
    CHECK(fs->RemoveSearchPath(argv[2], "GAME"));
    CHECK(!fs->FileExists("a.txt", "GAME"));
    std::string uppercaseMap = argv[2];
    std::transform(uppercaseMap.begin(), uppercaseMap.end(), uppercaseMap.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    fs->AddSearchPath(uppercaseMap.c_str(), "GAME");
    CHECK(fs->FileExists("a.txt", "GAME"));
    CHECK(fs->RemoveSearchPath(uppercaseMap.c_str(), "GAME"));
    CHECK(!fs->FileExists("a.txt", "GAME"));
    fs->AddSearchPath("fixture.BSP", "GAME");
    CHECK(fs->FileExists("a.txt", "GAME"));
    CHECK(fs->RemoveSearchPath("FIXTURE.bSp", "GAME"));
    CHECK(!fs->FileExists("a.txt", "GAME"));
    fs->AddSearchPath(directory, "SCOPE");
    CHECK(fs->RemoveSearchPath(NULL, "SCOPE"));
    CHECK(fs->FileExists("loose.txt", "GAME"));
    // Empty search paths are valid and must be removable without indexing before the buffer.
    fs->AddSearchPath("", "EMPTY");
    CHECK(fs->RemoveSearchPath("", "EMPTY"));
    fs->Shutdown(); fs->Disconnect();
    std::puts("Filesystem archive and search tests passed");
    return 0;
}
