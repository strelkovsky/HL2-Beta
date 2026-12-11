"""Exercise the Shader API query wrapper with a fake Direct3D device."""
from pathlib import Path
import subprocess, tempfile
source=(Path(__file__).resolve().parents[1]/'shaderapidx8.cpp').read_bytes().decode('latin1')
start=source.index('class CShaderOcclusionQuery :');end=source.index('\n};',start)+3
prefix=r'''
#include <cassert>
#include <cstddef>
typedef void *ShaderOcclusionQueryHandle_t;
enum { SHADER_OCCLUSION_QUERY_PENDING=-1, SHADER_OCCLUSION_QUERY_ERROR=-2 };
struct IShaderOcclusionQuery { virtual void *Create()=0; virtual void Destroy(void*)=0; virtual bool Begin(void*)=0; virtual bool End(void*)=0; virtual int GetPixels(void*,bool)=0; };
typedef unsigned long DWORD; typedef long HRESULT;
enum { S_FALSE=1, D3DQUERYTYPE_OCCLUSION=1, D3DISSUE_BEGIN=2, D3DISSUE_END=4, D3DGETDATA_FLUSH=8 };
#define SUCCEEDED(x) ((x)>=0)
#define FAILED(x) ((x)<0)
struct IDirect3DQuery9 {
 int releases=0, issued=0; HRESULT result=0, issueResult=0; DWORD pixels=0, flags=0;
 int Release() { return ++releases; }
 HRESULT Issue(int flag) { issued=flag; return issueResult; }
 HRESULT GetData(void *out, size_t n, DWORD f) { assert(n==sizeof(DWORD)); *(DWORD*)out=pixels; flags=f; return result; }
};
struct Device { IDirect3DQuery9 query; bool fails=false; HRESULT CreateQuery(int t,IDirect3DQuery9 **out) { assert(t==D3DQUERYTYPE_OCCLUSION); if(fails) return -1; *out=&query; return 0; } };
struct Shader { bool available=true; Device device; bool CanCreateOcclusionQuery() { return available; } Device *D3DDevice() { return &device; } } g_ShaderAPIDX8;
'''
checks=r'''
int main() {
 CShaderOcclusionQuery api; assert(!api.Begin(NULL) && !api.End(NULL) && api.GetPixels(NULL,false)==-2); api.Destroy(NULL);
 g_ShaderAPIDX8.available=false; assert(!api.Create()); g_ShaderAPIDX8.available=true;
 g_ShaderAPIDX8.device.fails=true; assert(!api.Create()); g_ShaderAPIDX8.device.fails=false;
 void *h=api.Create(); assert(h && api.Begin(h) && g_ShaderAPIDX8.device.query.issued==D3DISSUE_BEGIN);
 assert(api.End(h) && g_ShaderAPIDX8.device.query.issued==D3DISSUE_END);
 IDirect3DQuery9 &q=g_ShaderAPIDX8.device.query; q.result=S_FALSE; assert(api.GetPixels(h,false)==-1 && q.flags==0);
 q.result=-1; assert(api.GetPixels(h,true)==-2 && q.flags==D3DGETDATA_FLUSH);
 q.result=0;q.pixels=123;assert(api.GetPixels(h,false)==123);q.pixels=0x80000000u;assert(api.GetPixels(h,false)==0);
 q.issueResult=-1; assert(!api.Begin(h) && !api.End(h));api.Destroy(h);assert(q.releases==1);
}
'''
with tempfile.TemporaryDirectory(prefix='shader_query_') as tmp:
 cpp,exe=Path(tmp)/'test.cpp',Path(tmp)/'test.exe';cpp.write_text(prefix+source[start:end]+checks,encoding='utf-8')
 subprocess.run(['cl','/nologo','/EHsc','/Fe:'+str(exe),'/Fo:'+str(Path(tmp)/'test.obj'),str(cpp)],check=True)
 subprocess.run([str(exe)],check=True)
print('Shader occlusion query wrapper tests passed')
