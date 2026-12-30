"""Exercise the actual Shader API anisotropic state methods with test doubles."""
from pathlib import Path
import subprocess, tempfile
source=(Path(__file__).resolve().parents[1]/'shaderapidx8.cpp').read_bytes().decode('latin1')
def function(sig):
 start=source.index(sig); opening=source.index('{',start); depth=1; end=opening+1
 while depth:
  if source[end]=='{': depth+=1
  elif source[end]=='}': depth-=1
  end+=1
 return source[start:end]
prefix=r'''
#include <cassert>
#include <cstdarg>
enum ShaderTexFilterMode_t { SHADER_TEXFILTERMODE_NEAREST, SHADER_TEXFILTERMODE_LINEAR, SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST, SHADER_TEXFILTERMODE_LINEAR_MIPMAP_NEAREST, SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR, SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR, SHADER_TEXFILTERMODE_ANISOTROPIC };
enum { D3DTEXF_POINT=1, D3DTEXF_LINEAR=2, D3DTEXF_ANISOTROPIC=3, D3DSAMP_MAXANISOTROPY=4 };
void Warning(const char *,...) {}
struct HardwareCaps_t { bool m_bSupportsMagAnisotropicFiltering; int m_nMaxAnisotropy, m_NumTextureUnits; };
struct CHardwareConfig {
 HardwareCaps_t caps;
 const HardwareCaps_t &Caps() const { return caps; }
} hw={}, *g_pHardwareConfig=&hw;
struct CShaderAPIDX8 {
 struct Texture { int m_MagFilter; } texture;
 struct Stage { int m_nAnisotropyLevel; } stage[2];
 int calls=0;
 int GetModifyTextureIndex() { return 0; }
 Texture &GetTexture(int) { return texture; }
 Stage &TextureStage(int i) { return stage[i]; }
 void SetSamplerState(int i,int state,int value) { assert(i<2 && state==D3DSAMP_MAXANISOTROPY && value>=1); ++calls; }
 void TexMagFilter(ShaderTexFilterMode_t);
 void SetAnisotropicLevel(int);
};
'''
checks=r'''
int main() {
 CShaderAPIDX8 x={}; hw.caps.m_NumTextureUnits=2; hw.caps.m_nMaxAnisotropy=8;
 x.TexMagFilter(SHADER_TEXFILTERMODE_ANISOTROPIC); assert(x.texture.m_MagFilter==D3DTEXF_LINEAR);
 hw.caps.m_bSupportsMagAnisotropicFiltering=true; x.TexMagFilter(SHADER_TEXFILTERMODE_ANISOTROPIC); assert(x.texture.m_MagFilter==D3DTEXF_ANISOTROPIC);
 x.SetAnisotropicLevel(0); assert(x.stage[0].m_nAnisotropyLevel==1 && x.stage[1].m_nAnisotropyLevel==1);
 x.SetAnisotropicLevel(32); assert(x.stage[0].m_nAnisotropyLevel==8 && x.calls==4);
}
'''
code=prefix+function('void CShaderAPIDX8::TexMagFilter(')+function('void CShaderAPIDX8::SetAnisotropicLevel(')+checks
with tempfile.TemporaryDirectory(prefix='shader_filter_') as tmp:
 cpp,exe=Path(tmp)/'test.cpp',Path(tmp)/'test.exe';cpp.write_text(code,encoding='utf-8')
 subprocess.run(['cl','/nologo','/EHsc','/Fe:'+str(exe),'/Fo:'+str(Path(tmp)/'test.obj'),str(cpp)],check=True)
 subprocess.run([str(exe)],check=True)
print('Texture filtering capability tests passed')
