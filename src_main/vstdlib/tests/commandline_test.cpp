// Exercise the exported command-line API without launching the game.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "vstdlib/ICommandLine.h"

struct TempFile {
    std::string path;
    ~TempFile() { if (!path.empty()) DeleteFileA(path.c_str()); }
};

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    HMODULE module = LoadLibraryA(argv[1]); CHECK(module != NULL);
    typedef ICommandLine *(__cdecl *Factory)();
    Factory factory = reinterpret_cast<Factory>(GetProcAddress(module, "CommandLine")); CHECK(factory != NULL);
    ICommandLine *cmd = factory(); CHECK(cmd != NULL);
    const char *beforeInit = "not reset";
    CHECK(cmd->CheckParm("-missing", &beforeInit) == NULL && beforeInit == NULL);
    cmd->CreateCmdLine("hl2.exe -windowed -w 1280 -game \"folder with spaces\" -x -1 -empty");
    CHECK(cmd->CheckParm("-window") == NULL);
    CHECK(cmd->CheckParm("-windowed") != NULL && cmd->CheckParm("-WINDOWED") != NULL);
    const char *value = "not reset";
    CHECK(cmd->CheckParm("-missing", &value) == NULL && value == NULL);
    CHECK(cmd->CheckParm(NULL, &value) == NULL && value == NULL);
    CHECK(cmd->CheckParm("", &value) == NULL && value == NULL);
    CHECK(cmd->CheckParm("-game", &value) && value && !std::strcmp(value, "folder with spaces"));
    const char *gameValue = value;
    CHECK(cmd->CheckParm("-w", &value) && value && !std::strcmp(value, "1280"));
    CHECK(!std::strcmp(gameValue, "folder with spaces"));
    CHECK(cmd->CheckParm("-x", &value) && value && !std::strcmp(value, "-1"));
    CHECK(cmd->CheckParm("-empty", &value) && value == NULL);
    cmd->CreateCmdLine("hl2.exe -name abc-window-def -windowed -window 1 -window 2");
    CHECK(cmd->CheckParm("-window", &value) && value && !std::strcmp(value, "1"));
    CHECK(cmd->CheckParm("-win") == NULL);
    std::string longValue(500, 'x');
    std::string line = "hl2.exe -path \"" + longValue + "\"";
    cmd->CreateCmdLine(line.c_str());
    CHECK(cmd->CheckParm("-path", &value) && value && longValue == value);
    const char *argvTest[] = {"hl2.exe", "-mode", "safe"};
    cmd->CreateCmdLine(3, const_cast<char **>(argvTest));
    CHECK(cmd->CheckParm("-mode", &value) && value && !std::strcmp(value, "safe"));
    // A standalone @file expands, while an @ inside a normal argument does not.
    char tempDir[MAX_PATH], tempFile[MAX_PATH];
    CHECK(GetTempPathA(MAX_PATH, tempDir) != 0);
    CHECK(GetTempFileNameA(tempDir, "hl2", 0, tempFile) != 0);
    std::string responseFile = std::string(tempFile) + " response.txt";
    CHECK(MoveFileA(tempFile, responseFile.c_str()));
    TempFile cleanup; cleanup.path = responseFile;
    FILE *response = std::fopen(responseFile.c_str(), "wb"); CHECK(response != NULL);
    const char contents[] = "-infile yes\n-path \"from file\"\n";
    CHECK(std::fwrite(contents, 1, sizeof(contents)-1, response) == sizeof(contents)-1);
    std::fclose(response);
    line = "hl2.exe -email person@example.com \"@" + responseFile + "\" -after ok";
    cmd->CreateCmdLine(line.c_str());
    CHECK(cmd->CheckParm("-email", &value) && value && !std::strcmp(value, "person@example.com"));
    CHECK(cmd->CheckParm("-infile", &value) && value && !std::strcmp(value, "yes"));
    CHECK(cmd->CheckParm("-path", &value) && value && !std::strcmp(value, "from file"));
    CHECK(cmd->CheckParm("-after", &value) && value && !std::strcmp(value, "ok"));
    char unquotedFile[MAX_PATH];
    CHECK(GetTempFileNameA(tempDir, "hl2", 0, unquotedFile) != 0);
    TempFile unquotedCleanup; unquotedCleanup.path = unquotedFile;
    CHECK(CopyFileA(responseFile.c_str(), unquotedFile, FALSE));
    if (!std::strchr(unquotedFile, ' ')) {
        std::string unquoted = std::string("hl2.exe @") + unquotedFile + " -after ok";
        cmd->CreateCmdLine(unquoted.c_str());
        CHECK(cmd->CheckParm("-infile", &value) && value && !std::strcmp(value, "yes"));
        CHECK(cmd->CheckParm("-after", &value) && value && !std::strcmp(value, "ok"));
    }
    cmd->CreateCmdLine("hl2.exe -name \"name@example.com\"");
    CHECK(cmd->CheckParm("-name", &value) && value && !std::strcmp(value, "name@example.com"));
    cmd->CreateCmdLine(line.c_str());
    // The string overload may receive its own stored command line.
    cmd->CreateCmdLine(cmd->GetCmdLine());
    CHECK(cmd->CheckParm("-after", &value) && value && !std::strcmp(value, "ok"));
    const char *argsWithSpaces[] = {"C:\\Program Files\\hl2.exe", "-game", "folder with spaces", "-x", "-1"};
    cmd->CreateCmdLine(5, const_cast<char **>(argsWithSpaces));
    CHECK(cmd->ParmCount() == 5 && !std::strcmp(cmd->GetParm(0), argsWithSpaces[0]));
    CHECK(cmd->CheckParm("-game", &value) && value && !std::strcmp(value, "folder with spaces"));
    std::string many = "hl2.exe";
    for (int i = 0; i < 300; ++i) many += " -a";
    cmd->CreateCmdLine(many.c_str()); CHECK(cmd->ParmCount() == 256);
    std::string oversized = "hl2.exe -long " + std::string(10000, 'z');
    cmd->CreateCmdLine(oversized.c_str()); CHECK(std::strlen(cmd->GetCmdLine()) <= 4095);
    std::string giantArg(10000, 'z');
    const char *argsLong[] = {"hl2.exe", "-long", giantArg.c_str()};
    cmd->CreateCmdLine(3, const_cast<char **>(argsLong)); CHECK(std::strlen(cmd->GetCmdLine()) <= 4095);
    std::string badFile = "hl2.exe @" + std::string(400, 'x') + " -after ok";
    cmd->CreateCmdLine(badFile.c_str());
    CHECK(cmd->CheckParm("-after", &value) && value && !std::strcmp(value, "ok"));
    response = std::fopen(responseFile.c_str(), "wb"); CHECK(response != NULL);
    std::string bulk = "-bulk " + std::string(9000, 'q');
    CHECK(std::fwrite(bulk.data(), 1, bulk.size(), response) == bulk.size()); std::fclose(response);
    line = "hl2.exe \"@" + responseFile + "\"";
    cmd->CreateCmdLine(line.c_str()); CHECK(std::strlen(cmd->GetCmdLine()) <= 4095);
    CHECK(cmd->CheckParm("-bulk", &value) && value && std::strlen(value) > 1000);
    CHECK(DeleteFileA(responseFile.c_str())); cleanup.path.clear();
    // Removal must match whole arguments and preserve quoted values and other switches.
    cmd->CreateCmdLine("hl2.exe -windowed -full -fullscreen -window -w 1280");
    cmd->RemoveParm("-window");
    CHECK(cmd->CheckParm("-window") == NULL && cmd->CheckParm("-windowed") != NULL);
    CHECK(cmd->CheckParm("-w", &value) && value && !std::strcmp(value, "1280"));
    cmd->RemoveParm("-full"); CHECK(cmd->CheckParm("-fullscreen") != NULL);
    cmd->CreateCmdLine("hl2.exe -GAME \"folder-with-hyphen\" -keep \"plus+minus-value\" +map test");
    cmd->RemoveParm("-game");
    CHECK(cmd->CheckParm("-game") == NULL);
    CHECK(cmd->CheckParm("-keep", &value) && value && !std::strcmp(value, "plus+minus-value"));
    CHECK(cmd->CheckParm("+map", &value) && value && !std::strcmp(value, "test"));
    cmd->CreateCmdLine("hl2.exe -w 1 -keep yes -w 2");
    cmd->RemoveParm("-W"); CHECK(cmd->CheckParm("-w") == NULL);
    CHECK(cmd->CheckParm("-keep", &value) && value && !std::strcmp(value, "yes"));
    cmd->CreateCmdLine("hl2.exe -game folder -w 1280");
    const char *aliasName = cmd->CheckParm("-game", &value); CHECK(aliasName && value);
    cmd->AppendParm(aliasName, value);
    CHECK(cmd->CheckParm("-game", &value) && value && !std::strcmp(value, "folder"));
    cmd->AppendParm("-game", "\"folder with spaces\"");
    CHECK(cmd->CheckParm("-game", &value) && value && !std::strcmp(value, "folder with spaces"));
    CHECK(cmd->CheckParm("-w", &value) && value && !std::strcmp(value, "1280"));
    cmd->CreateCmdLine("-only"); cmd->RemoveParm("-only"); CHECK(!std::strcmp(cmd->GetCmdLine(), ""));
    cmd->RemoveParm(""); cmd->RemoveParm(NULL); cmd->AppendParm(NULL, NULL);
    cmd->CreateCmdLine(static_cast<const char *>(NULL)); CHECK(cmd->ParmCount() == 0);
    std::puts("Command-line argument lookup and creation tests passed"); return 0;
}
