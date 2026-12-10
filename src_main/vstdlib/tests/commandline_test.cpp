// Exercise the exported command-line API without launching the game.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "vstdlib/ICommandLine.h"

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
    std::puts("Command-line argument lookup tests passed"); return 0;
}
