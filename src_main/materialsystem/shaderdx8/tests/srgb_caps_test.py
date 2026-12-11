"""Compile the actual sRGB capability check with a fake Direct3D device."""
from pathlib import Path
import subprocess
import tempfile
source=(Path(__file__).resolve().parents[1]/'shaderapidx8.cpp').read_bytes().decode('latin1')
start=source.index('static bool SupportsSRGBFormats(')
end=source.index('\n}',start)+2
prefix=r'''
#include <cassert>
enum { S_OK=0, D3DFMT_X8R8G8B8=1, D3DUSAGE_QUERY_SRGBREAD=2,
       D3DUSAGE_QUERY_SRGBWRITE=4, D3DRTYPE_TEXTURE=8, D3DFMT_DXT1=16, D3DFMT_A8R8G8B8=32 };
typedef int D3DDEVTYPE;
struct IDirect3D {
 bool dxt, rgba; int calls=0;
 int CheckDeviceFormat(unsigned int adapter, int type, int back, int usage, int resource, int format) {
  assert(adapter==3 && type==7 && back==D3DFMT_X8R8G8B8 && resource==D3DRTYPE_TEXTURE); ++calls;
  if(format==D3DFMT_DXT1) { assert(usage==D3DUSAGE_QUERY_SRGBREAD); return dxt?S_OK:1; }
  assert(format==D3DFMT_A8R8G8B8 && usage==(D3DUSAGE_QUERY_SRGBREAD|D3DUSAGE_QUERY_SRGBWRITE)); return rgba?S_OK:1;
 }
};
'''
checks=r'''
int main() {
 IDirect3D d={true,true}; assert(SupportsSRGBFormats(&d,3,7) && d.calls==2);
 d={false,true}; assert(!SupportsSRGBFormats(&d,3,7) && d.calls==1);
 d={true,false}; assert(!SupportsSRGBFormats(&d,3,7) && d.calls==2);
}
'''
with tempfile.TemporaryDirectory(prefix='shader_srgb_') as tmp:
    cpp,exe=Path(tmp)/'test.cpp',Path(tmp)/'test.exe'
    cpp.write_text(prefix+source[start:end]+checks,encoding='utf-8')
    subprocess.run(['cl','/nologo','/EHsc','/Fe:'+str(exe),'/Fo:'+str(Path(tmp)/'test.obj'),str(cpp)],check=True)
    subprocess.run([str(exe)],check=True)
print('sRGB format capability tests passed')
