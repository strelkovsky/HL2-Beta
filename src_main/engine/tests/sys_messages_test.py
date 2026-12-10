"""Compile actual system utility bodies with lightweight test doubles.

Run from an x86 VS developer command prompt: python src_main/engine/tests/sys_messages_test.py
No engine or game DLL is loaded.
"""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "sys_dll.cpp").read_bytes().decode("latin1")
def function(signature, text=source):
    start = text.index(signature)
    opening = text.index("{", start)
    level = 1
    end = opening + 1
    while level:
        if text[end] == "{": level += 1
        elif text[end] == "}": level -= 1
        end += 1
    return text[start:end]

prefix = r'''
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#define MAX_OSPATH 260
struct FS {
 int calls=0, removes=0, creates=0, findIndex=0, findCloses=0; bool exists=false, directory=false; std::string checked, created;
 const char *FindFirst(const char *,int *handle) { *handle=7; findIndex=0; return "verylongname.sav"; }
 const char *FindNext(int) { return ++findIndex == 1 ? "short.sav" : NULL; }
 void FindClose(int) { ++findCloses; }
 bool FileExists(const char *p,const char *) { ++calls; checked=p; return exists; }
 bool IsDirectory(const char *,const char *) { return directory; }
 void RemoveFile(const char *,const char *) { ++removes; }
 void CreateDirHierarchy(const char *p,const char *) { ++creates; created=p; }
} fake, *g_pFileSystem=&fake;
void Q_strncpy(char *d,const char *s,int n) { std::strncpy(d,s,n); d[n-1]=0; }
void Warning(const char *,...) {}
enum SpewType_t { SPEW_MESSAGE, SPEW_WARNING, SPEW_ASSERT, SPEW_ERROR, SPEW_LOG };
enum SpewRetval_t { SPEW_CONTINUE, SPEW_DEBUGGER, SPEW_ABORT };
struct Color { Color(int,int,int,int) {} };
struct { int maxclients=1; } svs;
const int FILESYSTEM_INVALID_FIND_HANDLE = -1;
int g_hfind = FILESYSTEM_INVALID_FIND_HANDLE;
std::string captured, lastError;
void Capture(std::string &out,const char *fmt,va_list args) {
 char buf[40000]; std::vsnprintf(buf,sizeof(buf),fmt,args); out=buf;
}
void Con_ColorPrintf(Color &,const char *fmt,...) { va_list v;va_start(v,fmt);Capture(captured,fmt,v);va_end(v); }
void Con_Printf(const char *fmt,...) { va_list v;va_start(v,fmt);Capture(captured,fmt,v);va_end(v); }
void Sys_Error(const char *fmt,...) { va_list v;va_start(v,fmt);Capture(lastError,fmt,v);va_end(v); }
struct Log { void Printf(const char *fmt,...) { va_list v;va_start(v,fmt);Capture(captured,fmt,v);va_end(v); }} g_Log;
'''
checks = r'''
int main() {
 const char *danger="100% done: %s %n %%";
 assert(Sys_SpewFunc(SPEW_WARNING,danger)==SPEW_CONTINUE && captured==danger);
 assert(Sys_SpewFunc(SPEW_ASSERT,danger)==SPEW_DEBUGGER && captured==danger);
 assert(Sys_SpewFunc(SPEW_ERROR,danger)==SPEW_ABORT && captured==danger && lastError==danger);
 svs.maxclients=2; assert(Sys_SpewFunc(SPEW_LOG,danger)==SPEW_CONTINUE && captured==danger);
 svs.maxclients=1; std::string longmsg(12000,'%');
 assert(Sys_SpewFunc(SPEW_MESSAGE,longmsg.c_str())==SPEW_CONTINUE && captured==longmsg);
 assert(Sys_SpewFunc(SPEW_MESSAGE,NULL)==SPEW_CONTINUE && captured.empty());
 Sys_mkdir(NULL); Sys_mkdir(""); assert(fake.calls==0 && fake.creates==0);
 std::string tooLong(MAX_OSPATH,'x'); Sys_mkdir(tooLong.c_str()); assert(fake.calls==0 && fake.creates==0);
 Sys_mkdir("save\\"); assert(fake.checked=="save" && fake.created=="save\\" && fake.creates==1);
 fake=FS(); Sys_mkdir("/"); assert(fake.checked=="/" && fake.created=="/");
 fake=FS(); Sys_mkdir("C:\\"); assert(fake.checked=="C:\\");
 fake=FS(); fake.exists=true;fake.directory=true;Sys_mkdir("save/"); assert(fake.creates==0 && fake.removes==0);
 fake=FS(); fake.exists=true;Sys_mkdir("save/"); assert(fake.removes==1 && fake.creates==1);
 char guarded[5] = {'x','x','x','x','Z'};
 const char *found = Sys_FindFirst("*.sav", guarded, 4);
 assert(found && !std::strcmp(guarded, "ver") && guarded[4]=='Z');
 char next[16]; found = Sys_FindNext(next, sizeof(next));
 assert(found && !std::strcmp(next, "short"));
 assert(Sys_FindNext(NULL, 0) == NULL);
 Sys_FindClose(); assert(g_hfind == FILESYSTEM_INVALID_FIND_HANDLE && fake.findCloses == 1);
 std::puts("Sys_mkdir, Sys_SpewFunc and file search tests passed"); return 0;
}
'''
strtools = (Path(__file__).resolve().parents[2] / "tier1" / "strtools.cpp").read_bytes().decode("latin1")
code = (prefix + function("void V_FileBase(", strtools) + "\n" + function("void Sys_mkdir (") + "\n" +
        function("const char *Sys_FindFirst (") + "\n" + function("const char* Sys_FindNext (") + "\n" +
        function("void Sys_FindClose (") + "\n" + function("SpewRetval_t Sys_SpewFunc(") + checks)
with tempfile.TemporaryDirectory(prefix="hl2_sys_test_") as tmp:
    cpp = Path(tmp) / "test.cpp"
    exe = Path(tmp) / "test.exe"
    cpp.write_text(code, encoding="utf-8")
    subprocess.run(["cl", "/nologo", "/EHsc", "/W3", "/Fe:" + str(exe),
                    "/Fo:" + str(Path(tmp) / "test.obj"), str(cpp)], check=True)
    subprocess.run([str(exe)], check=True)
