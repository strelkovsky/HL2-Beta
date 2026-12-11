"""Exercise the real command-buffer and alias functions without starting the game.

Run from an x86 VS developer prompt: python src_main/engine/tests/cmd_buffer_test.py
"""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'cmd.cpp').read_bytes().decode('latin1')
def function(signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth, end = 1, opening + 1
    while depth:
        if source[end] == '{': depth += 1
        elif source[end] == '}': depth -= 1
        end += 1
    return source[start:end]

prefix = r'''
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using std::string;
#define MAX_ALIAS_NAME 32
#define Q_strlen strlen
#define Q_memcpy memcpy
struct sizebuf_t { unsigned char *data; int maxsize, cursize; };
struct cmdalias_s { cmdalias_s *next; char name[MAX_ALIAS_NAME]; char *value; };
typedef cmdalias_s cmdalias_t;
static cmdalias_t *cmd_alias = NULL;
static bool cmd_wait = false;
static sizebuf_t cmd_text;
static char cmd_buffer[8192];
static std::vector<string> args, executed;
static int warnings = 0;
void Con_Printf(const char *, ...) { ++warnings; }
void SZ_Clear(sizebuf_t *b) { b->cursize=0; }
void SZ_Write(sizebuf_t *b, const void *p, int n) { assert(n>=0 && b->cursize+n<=b->maxsize); memcpy(b->data+b->cursize,p,n); b->cursize+=n; }
int Cmd_Argc() { return (int)args.size(); }
char *Cmd_Argv(int i) { return const_cast<char*>(args[i].c_str()); }
char *CopyString(const char *s) { char *p=new char[strlen(s)+1]; return strcpy(p,s); }
static string argumentText;
char *Cmd_Args() { return const_cast<char*>(argumentText.c_str()); }
#define Q_strcasecmp _stricmp
#define stricmp _stricmp
void Q_strncat(char *dst, const char *src, size_t cap) { size_t n=strlen(dst); strncat_s(dst,cap,src,_TRUNCATE); assert(n<cap); }
struct bf_write { int bytes=0; string sent; void WriteByte(int) { ++bytes; } void WriteString(const char *s) { sent=s; } };
struct { int state=0; struct { bf_write message; } netchan; bf_write datagram; } cls;
enum { ca_connected=1, ca_active=2, clc_stringcmd=3 };
bool isDedicated=false;
struct FileAssociationInfo { const char *extension; const char *command_to_issue; };
FileAssociationInfo g_FileAssociations[] = {{".dem","playdemo"},{".sav","load"},{".bsp","map"}};
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
struct CommandLineStub { std::vector<string> parms; int FindParm(const char *p) const { for (size_t i=0;i<parms.size();++i) if (!_stricmp(parms[i].c_str(),p)) return (int)i+1; return 0; } } commandLine;
CommandLineStub *CommandLine() { return &commandLine; }
void Q_strncpy(char *d,const char *s,int n) { strncpy_s(d,n,s,_TRUNCATE); }
void COM_FixSlashes(char *p) { for (;*p;++p) if (*p=='/') *p='\\'; }
void Q_strlower(char *p) { _strlwr_s(p,strlen(p)+1); }
const char *V_GetFileExtension(const char *s) { const char *dot=NULL; for (;*s;++s) { if (*s=='/' || *s=='\\') dot=NULL; else if (*s=='.') dot=s+1; } return dot; }
const char *va(const char *fmt,const char *s) { static char buf[64]; sprintf_s(buf,fmt,s); return buf; }
void COM_FileBase(const char *s,char *d) { const char *base=s; for (const char *p=s;*p;++p) if (*p=='/' || *p=='\\') base=p+1; strcpy_s(d,512,base); char *dot=strrchr(d,'.'); if (dot) *dot=0; }
#define Q_snprintf sprintf_s
enum { src_command };
void Cmd_ExecuteString(char *line,int) { if (!strcmp(line,"wait")) cmd_wait=true; else executed.push_back(line); }
'''
checks = r'''
void add(const string &s) { Cbuf_AddText(const_cast<char*>(s.c_str())); }
void insert(const string &s) { Cbuf_InsertText(const_cast<char*>(s.c_str())); }
void lines(const string &s) { Cbuf_InsertTextLines(const_cast<char*>(s.c_str())); }
int main() {
 Cbuf_Init(); add("first;echo \"a;b\";wait;last\n"); Cbuf_Execute();
 assert(executed.size()==2 && executed[0]=="first" && executed[1]=="echo \"a;b\"");
 Cbuf_Execute(); assert(executed.size()==3 && executed[2]=="last");
 executed.clear(); add("echo one // ignore ; unwanted \" quote\nnext;echo \"http://x;y\"\n"); Cbuf_Execute();
 assert(executed.size()==3 && executed[0]=="echo one " && executed[1]=="next" && executed[2]=="echo \"http://x;y\"");
 executed.clear(); add("// " + string(2000,'x') + ";ignored\nafter\n"); int commentWarnings=warnings; Cbuf_Execute();
 assert(warnings==commentWarnings && executed.size()==2 && executed[0].empty() && executed[1]=="after");
 executed.clear(); add("last// comment without newline;ignored"); Cbuf_Execute();
 assert(executed.size()==1 && executed[0]=="last");
 executed.clear(); add("later\n"); insert("now;"); Cbuf_Execute();
 assert(executed.size()==2 && executed[0]=="now" && executed[1]=="later");
 executed.clear(); add("later\n"); lines("inside"); Cbuf_Execute();
 assert(executed.size()==3 && executed[0].empty() && executed[1]=="inside" && executed[2]=="later");
 executed.clear(); add(string(1023,'x')+";ok\n"); Cbuf_Execute();
 assert(executed.size()==2 && executed[0].size()==1023 && executed[1]=="ok");
 executed.clear(); int before=warnings; add(string(1024,'x')+";ok\n"); Cbuf_Execute();
 assert(warnings==before+1 && executed.size()==1 && executed[0]=="ok");
 Cbuf_Init(); add(string(8180,'x')); int size=cmd_text.cursize; insert(string(20,'y'));
 assert(cmd_text.cursize==size && !memcmp(cmd_buffer,string(8180,'x').data(),size));
 lines(string(20,'z')); assert(cmd_text.cursize==size);
 Cbuf_Init(); args={"alias","test","say","hello"}; Cmd_Alias_f();
 assert(cmd_alias && string(cmd_alias->value)=="say hello \n");
 args={"alias","test",string(1022,'x')}; before=warnings; Cmd_Alias_f();
 assert(warnings==before+1 && string(cmd_alias->value)=="say hello \n");
 args={"alias","max",string(1021,'x')}; Cmd_Alias_f();
 assert(string(cmd_alias->value).size()==1023);
 cls.state=ca_connected; args={"say","hello"}; argumentText="hello"; Cmd_ForwardToServer(true);
 assert(cls.netchan.message.bytes==1 && cls.netchan.message.sent=="say hello");
 args={"cmd","status"}; argumentText="status"; Cmd_ForwardToServer(false);
 assert(cls.datagram.bytes==1 && cls.datagram.sent=="status");
 args={"cmd",string(1024,'x')}; argumentText=string(1024,'x'); before=warnings;
 Cmd_ForwardToServer(true); assert(warnings==before+1 && cls.netchan.message.bytes==1);
 args={"cmd",string(1023,'x')}; argumentText=string(1023,'x'); Cmd_ForwardToServer(true);
 assert(cls.netchan.message.bytes==2 && cls.netchan.message.sent.size()==1023);
 commandLine.parms.clear();
 assert(string(Cmd_TranslateFileAssociation("Maps/Foo.BSP"))=="+map foo");
 assert(string(Cmd_TranslateFileAssociation("maps/foo.bsp.bak"))=="maps/foo.bsp.bak");
 assert(string(Cmd_TranslateFileAssociation("maps.bsp/file"))=="maps.bsp/file");
 commandLine.parms={"+map_background"}; assert(string(Cmd_TranslateFileAssociation("foo.bsp"))=="+map foo");
 commandLine.parms={"+map"}; assert(string(Cmd_TranslateFileAssociation("foo.bsp"))=="foo.bsp");
 puts("Command buffer and alias tests passed");
}
'''
names = ['void Cbuf_Init (', 'void Cbuf_AddText(', 'void Cbuf_InsertText(',
         'void Cbuf_InsertTextLines (', 'void Cbuf_Execute (', 'void Cmd_Alias_f (',
         'void Cmd_ForwardToServer (', 'static char const *Cmd_TranslateFileAssociation(']
code = prefix + '\n'.join(function(name) for name in names) + checks
with tempfile.TemporaryDirectory(prefix='hl2_cmd_test_') as tmp:
    cpp, exe = Path(tmp)/'test.cpp', Path(tmp)/'test.exe'
    cpp.write_text(code, encoding='utf-8')
    subprocess.run(['cl','/nologo','/EHsc','/DSWDS','/Fe:'+str(exe),
                    '/Fo:'+str(Path(tmp)/'test.obj'),str(cpp)],check=True)
    subprocess.run([str(exe)],check=True)
