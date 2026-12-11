"""Exercise the HDR histogram scheduler and adaptation using fake GPU queries."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
source=(root/'cl_dll/c_hdr_autoexposure.cpp').read_text(encoding='ascii')
source='\n'.join(line for line in source.splitlines() if not line.startswith('#include '))
prefix=r'''
#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include "hdr_exposure.h"
#include "c_hdr_autoexposure.h"
#include "materialsystem/imaterialocclusionquery.h"
using std::max;
#define FCVAR_CHEAT 0
struct ConVar { float value; ConVar(const char*,const char*v,int=0):value((float)atof(v)){} float GetFloat()const{return value;} bool GetBool()const{return value!=0;} void SetValue(float f){value=f;} };
ConVar tone("tone","1");
struct Cvars { const ConVar *FindVar(const char*){return &tone;} } cv,*cvar=&cv;
struct Globals { float frametime=0.016f; } globalData,*gpGlobals=&globalData;
void Msg(const char*,...) {}
struct ITexture {} texture;
ITexture *GetFullFrameFrameBufferTexture(){return &texture;}
struct IMaterialVar { float value=0; void SetFloatValue(float f){value=f;} void SetTextureValue(ITexture *t){assert(t);} };
struct IMaterial {
 IMaterialVar texture,minv,maxv; void SetShader(const char*s){assert(!strcmp(s,"HDRLuminance"));}
 IMaterialVar *FindVar(const char*n,bool*f,bool){if(f)*f=true; if(!strcmp(n,"$FBTEXTURE"))return &texture;if(!strcmp(n,"$LUMINANCEMIN"))return &minv;return &maxv;}
 void DecrementReferenceCount(){}
} material;
struct Manager: IMaterialOcclusionQuery {
 int created=0,destroyed=0,active=0; std::map<int,int> results;
 unsigned int Create(){return ++created;} void Destroy(unsigned int h){assert(h);++destroyed;}
 bool Begin(unsigned int h){active=h;return true;} bool End(unsigned int h){assert(active==(int)h);active=0;return true;}
 int GetPixels(unsigned int h,bool){return results[h];}
} manager;
struct Mats { int draws=0; void *QueryInterface(const char*){return &manager;} IMaterial *CreateMaterial(){return &material;}
 void CopyRenderTargetToTexture(ITexture*t){assert(t);} void Flush(){} void DrawScreenSpaceQuad(IMaterial*m){assert(m==&material && manager.active); ++draws; manager.results[manager.active]=(m->minv.value<=0.9f && m->maxv.value>=0.9f)?100:0;}
} mats,*materials=&mats;
'''
checks=r'''
int main(){
 for(int i=0;i<80;i++)HDRExposure_Update(); assert(manager.created==16 && mats.draws>=16); assert(tone.value<0.95f && tone.value>=0.5f);
 HDRTonemapSettings settings; settings.useManual=true; settings.manualScale=0.25f; settings.useBloom=true; settings.bloom=2.0f;
 HDRExposure_SetController(settings); HDRExposure_Update(); assert(tone.value==0.25f && HDRExposure_GetMapBloomScale()>1.0f);
 settings.useManual=false; settings.useMin=true; settings.minimum=1.2f; settings.useMax=true; settings.maximum=1.3f; settings.rate=0;
 HDRExposure_SetController(settings); for(int i=0;i<40;i++) HDRExposure_Update(); assert(tone.value>=1.2f && tone.value<=1.3f);
 HDRExposure_ClearController(); assert(HDRExposure_GetMapBloomScale()<0);
 HDRExposure_Reset(); assert(manager.destroyed==16 && tone.value==1.0f); HDRExposure_Shutdown();
}
'''
with tempfile.TemporaryDirectory(prefix='hdr_exposure_') as t:
 tmp=Path(t); cpp=tmp/'test.cpp';exe=tmp/'test.exe';cpp.write_text(prefix+source+checks,encoding='ascii')
 subprocess.run(['cl','/nologo','/EHsc','/I'+str(root/'cl_dll'),'/I'+str(root/'public'),'/Fe:'+str(exe),'/Fo:'+str(tmp/'test.obj'),str(cpp)],check=True)
 subprocess.run([str(exe)],check=True)
print('HDR histogram and adaptation tests passed')
