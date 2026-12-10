#include <cassert>
#include <cstdarg>
#include <cstring>
#include "tier1/strtools.h"

static int FormatV(char *dst, int cap, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = Q_vsnprintf(dst, cap, fmt, args);
    va_end(args);
    return result;
}

int main()
{
    char text[] = "ABC";
    Q_strnlwr(text, 0);
    assert(!strcmp(text, "ABC"));
    Q_strnlwr(text, 2);
    assert(!strcmp(text, "abC"));
    char guarded[] = {'A', 'B', 'C', 'Z'};
    Q_strnlwr(guarded, 3);
    assert(guarded[0]=='a' && guarded[1]=='b' && guarded[2]=='c' && guarded[3]=='Z');

    char out[5] = "ab";
    Q_strncat(out, "cdef", sizeof(out));
    assert(!strcmp(out, "abcd"));
    Q_strncat(out, "z", 0);
    assert(!strcmp(out, "abcd"));
    char unterminated[] = {'a', 'b', 'X'};
    Q_strncat(unterminated, "x", 2);
    assert(unterminated[0]=='a' && unterminated[1]=='b' && unterminated[2]=='X');
    char limited[8] = "a";
    V_strncat(limited, "bcde", sizeof(limited), 2);
    assert(!strcmp(limited, "abc"));

    char byte = 'X';
    assert(Q_snprintf(&byte, 0, "%s", "abc") == 0 && byte == 'X');
    assert(FormatV(&byte, 0, "%s", "abc") == 0 && byte == 'X');
    char small[4];
    assert(Q_snprintf(small, sizeof(small), "%s", "abcdef") == sizeof(small));
    assert(!strcmp(small, "abc"));
    Q_strncpy(&byte, "a", 0);
    assert(byte == 'X');
    assert(Q_strncasecmp("a", "B", 0) == 0);
    assert(Q_strncasecmp("a", "B", 1) < 0);
    assert(Q_strncasecmp("b", "A", 1) > 0);
    char path[] = "materials/models/example.vmt";
    V_FixSlashes(path, '\\');
    assert(!strcmp(path, "materials\\models\\example.vmt"));
    assert(!strcmp(V_GetFileExtension(path), "vmt"));
    assert(V_GetFileExtension("dir.name/file") == NULL);
    char stem[32];
    V_StripExtension("dir.name/file.mdl", stem, sizeof(stem));
    assert(!strcmp(stem, "dir.name/file"));
    V_StripExtension(stem, stem, sizeof(stem));
    assert(!strcmp(stem, "dir.name/file"));

    char base[64];
    V_FileBase("maps/d1_trainstation_05.bsp", base, sizeof(base));
    assert(!strcmp(base, "d1_trainstation_05"));
    V_FileBase("C:\\path.name\\file", base, sizeof(base));
    assert(!strcmp(base, "file"));
    V_FileBase("dir.name/file.ext", base, sizeof(base));
    assert(!strcmp(base, "file"));
    V_FileBase(".hidden", base, sizeof(base)); assert(!strcmp(base, ""));
    V_FileBase("folder/", base, sizeof(base)); assert(!strcmp(base, ""));
    V_FileBase(NULL, base, sizeof(base)); assert(!strcmp(base, ""));
    V_FileBase("", base, sizeof(base)); assert(!strcmp(base, ""));
    V_FileBase("file.tar.gz", base, sizeof(base)); assert(!strcmp(base, "file.tar"));
    char shortBase[] = {'X','X','X','Z'};
    V_FileBase("abcdef.mdl", shortBase, 3);
    assert(!strcmp(shortBase, "ab") && shortBase[3] == 'Z');
    char untouched = 'X'; V_FileBase("abc", &untouched, 0); assert(untouched == 'X');
    V_FileBase("abc", &untouched, -1); assert(untouched == 'X');
    V_FileBase("abc", &untouched, 1); assert(untouched == 0);
    char overlap[] = "folder/example.model.vmt";
    V_FileBase(overlap, overlap, sizeof(overlap)); assert(!strcmp(overlap, "example.model"));
    V_FileBase("abc.txt", NULL, 0);
    return 0;
}
