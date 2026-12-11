"""Exercise the client pixel-query scheduling and proxy drawing with stubs."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
source=(root/'cl_dll/c_pixel_visibility.cpp').read_text(encoding='ascii')
source='\n'.join(line for line in source.splitlines() if not line.startswith('#include '))
prefix=r'''
#include <cassert>
#include <cmath>
#include <cstring>
#include "c_pixel_visibility.h"
struct Vector { float x,y,z; Vector(float a=0,float b=0,float c=0):x(a),y(b),z(c){} Vector operator+(const Vector &v) const {return Vector(x+v.x,y+v.y,z+v.z);} Vector operator-(const Vector &v) const {return Vector(x-v.x,y-v.y,z-v.z);} Vector operator*(float f) const {return Vector(x*f,y*f,z*f);} float *Base(){return &x;} };
float VectorNormalize(Vector &v){float n=sqrt(v.x*v.x+v.y*v.y+v.z*v.z); if(n) v=v*(1/n);return n;}
Vector CurrentViewOrigin(){return Vector();} Vector CurrentViewRight(){return Vector(0,1,0);} Vector CurrentViewUp(){return Vector(0,0,1);}
int ScreenTransform(const Vector &p,Vector &s){s=p*(0.01f);return 0;}
float clamp(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}
enum { MATERIAL_QUADS=4 };
bool shaderAvailable=true;
struct IMaterial { const char *shader=NULL; void SetShader(const char *s){shader=s;} void DecrementReferenceCount(){} void *FindVar(const char *name,bool *found,bool){*found=shaderAvailable && !strcmp(name,"$PIXELVISMARKER"); return NULL;} };
struct IMesh {} mesh;
struct CMeshBuilder { int vertices=0; void Begin(IMesh *m,int mode,int n){assert(m && mode==4 && n==1);} void Position3fv(float *p){assert(p);} void AdvanceVertex(){++vertices;} void End(bool,bool draw){assert(draw && vertices==4);} };
struct Manager : IMaterialOcclusionQuery {
 int created=0, destroyed=0, begun=0, ended=0; bool ready=false, fail=false;
 unsigned int Create(){return fail?0:++created;} void Destroy(unsigned int h){assert(h);++destroyed;}
 bool Begin(unsigned int h){++begun;return h!=0;} bool End(unsigned int h){++ended;return h!=0;}
 int GetPixels(unsigned int h,bool flush){assert(!flush);return ready?(h%2?25:100):MATERIAL_OCCLUSION_PENDING;}
} manager;
struct MaterialSystem { int flushes=0, draws=0, created=0; IMaterial mat[2];
 void *QueryInterface(const char *){return &manager;} void Flush(){++flushes;}
 void GetViewport(int &x,int &y,int &w,int &h){x=y=0;w=800;h=600;}
 IMesh *GetDynamicMesh(bool,int,int,IMaterial *m){assert(m && m->shader);++draws;return &mesh;}
 IMaterial *CreateMaterial(){assert(created<2);return &mat[created++];}
} systemInstance, *materials=&systemInstance;
'''
checks=r'''
int main(){ CPixelVisibility query; Vector p(100,0,0);
 assert(query.Update(p,2)<0 && manager.created==2 && manager.begun==2 && manager.ended==2);
 assert(systemInstance.draws==2 && systemInstance.flushes==4);
 assert(query.Update(p,2)<0 && systemInstance.draws==2);
 manager.ready=true; float value=query.Update(p,2); assert(fabs(value-0.25f)<0.001f && systemInstance.draws==4);
 query.Reset(); PixelVisibility_Shutdown(); assert(manager.destroyed==2); manager.fail=true; assert(query.Update(p,2)<0); manager.fail=false;
 systemInstance.created=0; shaderAvailable=false; int draws=systemInstance.draws;
 assert(query.Update(p,2)<0 && systemInstance.draws==draws);
 assert(query.Update(p,2)<0 && systemInstance.draws==draws);
 PixelVisibility_Shutdown();
}
'''
with tempfile.TemporaryDirectory(prefix='pixelvis_') as t:
 tmp=Path(t); cpp=tmp/'test.cpp';exe=tmp/'test.exe';cpp.write_text(prefix+source+checks,encoding='ascii')
 subprocess.run(['cl','/nologo','/EHsc','/I'+str(root/'cl_dll'),'/I'+str(root/'public'),'/Fe:'+str(exe),'/Fo:'+str(tmp/'test.obj'),str(cpp)],check=True)
 subprocess.run([str(exe)],check=True)
print('Client pixel visibility scheduling tests passed')
