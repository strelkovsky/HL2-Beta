"""Compile and exercise the real BSP HDR selection predicate."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'modelloader.cpp').read_text(encoding='latin1')
start = source.index('static bool Mod_UseHDRLighting()')
open_brace = source.index('{', start)
depth = 1
end = open_brace + 1
while depth:
    depth += (source[end] == '{') - (source[end] == '}')
    end += 1
function = source[start:end]
harness = r'''
#include <cassert>
const int LUMP_LIGHTING_HDR = 53, LUMP_FACES_HDR = 58;
struct Hardware { bool enabled; bool SupportsHDR() const { return enabled; } };
Hardware hw; Hardware *g_pMaterialSystemHardwareConfig = &hw;
struct CMapLoadHelper { static int light, faces; static int LumpSize(int n) { return n == LUMP_LIGHTING_HDR ? light : faces; } };
int CMapLoadHelper::light = 0; int CMapLoadHelper::faces = 0;
''' + function + r'''
int main() {
  hw.enabled = true;
  assert(!Mod_UseHDRLighting());
  CMapLoadHelper::light = 1; assert(!Mod_UseHDRLighting());
  CMapLoadHelper::faces = 1; assert(Mod_UseHDRLighting());
  hw.enabled = false; assert(!Mod_UseHDRLighting());
  g_pMaterialSystemHardwareConfig = 0; assert(!Mod_UseHDRLighting());
}
'''
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / 'test.cpp'; exe = Path(d) / 'test.exe'
    cpp.write_text(harness)
    subprocess.run(['cl', '/nologo', '/EHsc', str(cpp), '/Fe:' + str(exe)], cwd=d, check=True)
    subprocess.run([str(exe)], check=True)
print('BSP HDR selection tests passed')
