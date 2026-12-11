"""Test the actual material query manager using a fake backend and vector."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
vector=r'''
#include <vector>
#include <cstddef>
template<class T> class CUtlVector { std::vector<T> v; public: int Count() const { return (int)v.size(); } T &operator[](int i) { return v[i]; } void AddToTail() { v.emplace_back(); } void RemoveAll() { v.clear(); } };
'''
checks=r'''
#include "occlusionquerymanager.h"
#include <cassert>
struct Backend : IShaderOcclusionQuery {
 int creates=0,destroys=0,result=SHADER_OCCLUSION_QUERY_PENDING; bool fail=false;
 void *Create() { if(fail)return NULL; return (void *)(size_t)(++creates); }
 void Destroy(void *p) { assert(p); ++destroys; }
 bool Begin(void *p) { return p!=NULL; } bool End(void *p) { return p!=NULL; }
 int GetPixels(void *p,bool) { assert(p); return result; }
};
int main() {
 COcclusionQueryManager m; assert(m.Create()==0); Backend b; m.SetBackend(&b);
 auto h=m.Create();assert(h && m.Begin(h) && !m.Begin(h) && m.End(h));
 assert(!m.Begin(h) && m.GetPixels(h,false)==MATERIAL_OCCLUSION_PENDING && !m.Begin(h));
 b.result=42;assert(m.GetPixels(h,false)==42 && m.Begin(h) && m.End(h));
 m.Release();assert(b.destroys==1 && !m.Begin(h));m.Restore();assert(b.creates==2 && m.Begin(h));
 m.Release();b.fail=true;m.Restore();assert(!m.Begin(h));b.fail=false;m.Restore();assert(m.Begin(h));
 m.Destroy(h);assert(!m.Begin(h)); auto h2=m.Create();assert(h2 && h2!=h && !m.Begin(h));
 m.Shutdown();assert(!m.Begin(h2) && b.destroys==4);
}
'''
with tempfile.TemporaryDirectory(prefix='material_query_') as t:
 tmp=Path(t);(tmp/'utlvector.h').write_text(vector);cpp=tmp/'test.cpp';cpp.write_text(checks);exe=tmp/'test.exe'
 subprocess.run(['cl','/nologo','/EHsc','/I'+str(tmp),'/I'+str(root/'materialsystem'),'/I'+str(root/'public'),'/Fe:'+str(exe),'/Fo:'+str(tmp/'test.obj'),str(cpp)],check=True)
 subprocess.run([str(exe)],check=True)
print('Material occlusion manager tests passed')
