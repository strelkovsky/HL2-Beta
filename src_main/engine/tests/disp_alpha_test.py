"""Exercise the production displacement-alpha code with guarded buffers."""
from pathlib import Path
import subprocess, tempfile
text=(Path(__file__).resolve().parents[1]/'disp_interface.cpp').read_text(encoding='latin1')
start=text.index('void CDispInfo::UpdateLightmapAlpha('); pos=text.index('{',start); depth=1; end=pos+1
while depth:
 depth += (text[end]=='{')-(text[end]=='}'); end+=1
body=text[start:end]
harness=r'''
#include <cassert>
#include <vector>
#include <algorithm>
struct Vector4D {float x,y,z,w;};
struct Alpha {std::vector<unsigned char> data; int Count()const{return (int)data.size();} int Size()const{return Count();} unsigned char& operator[](int i){return data.at(i);}} g_DispLMAlpha;
int dims[2]; int *MSurf_LightmapExtents(int){return dims;}
void Sys_Error(const char*){throw 1;}
template<class T> T clamp(T x,int a,int b){return (std::min)((std::max)(x,(T)a),(T)b);}
struct CDispInfo {int m_ParentSurfID,m_iLightmapAlphaStart;void UpdateLightmapAlpha(Vector4D*,int);};
''' + body + r'''
int main(){ CDispInfo d={0,0}; Vector4D pixels[3]={{0,0,0,1},{0,0,0,1},{0,0,0,777}};
 dims[0]=1;dims[1]=0;d.UpdateLightmapAlpha(pixels,2);assert(pixels[0].w==1 && pixels[2].w==777);
 g_DispLMAlpha.data={0,255};d.UpdateLightmapAlpha(pixels,2);assert(pixels[0].w==0 && pixels[1].w>0.99f && pixels[2].w==777);
 d.m_iLightmapAlphaStart=-1;try{d.UpdateLightmapAlpha(pixels,2);assert(false);}catch(int){}
 d.m_iLightmapAlphaStart=1;try{d.UpdateLightmapAlpha(pixels,2);assert(false);}catch(int){}
 g_DispLMAlpha.data.clear();dims[0]=2000000000;dims[1]=3;try{d.UpdateLightmapAlpha(pixels,2);assert(false);}catch(int){}
}
'''
with tempfile.TemporaryDirectory() as d:
 cpp=Path(d)/'test.cpp';exe=Path(d)/'test.exe';cpp.write_text(harness)
 subprocess.run(['cl','/nologo','/EHsc',str(cpp),'/Fe:'+str(exe)],cwd=d,check=True)
 subprocess.run([str(exe)],check=True)
print('Displacement alpha bounds tests passed')
