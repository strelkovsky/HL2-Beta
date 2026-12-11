"""Exercise the real overlay projection for parallel and intersecting planes."""
from pathlib import Path
import subprocess, tempfile
text = (Path(__file__).resolve().parents[1] / 'Overlay.cpp').read_text(encoding='latin1')
start = text.rindex('void Overlay_OverlayPlaneToWorld(')
left = text.index('{', start); depth = 1; end = left + 1
while depth:
    depth += (text[end] == '{') - (text[end] == '}'); end += 1
function = text[start:end]
harness = r'''
#include <cassert>
#include <cmath>
struct Vector { float x,y,z; Vector(float a=0,float b=0,float c=0):x(a),y(b),z(c){} float Dot(const Vector& v) const {return x*v.x+y*v.y+z*v.z;} Vector operator*(float f) const {return Vector(x*f,y*f,z*f);} Vector operator-(const Vector& v)const{return Vector(x-v.x,y-v.y,z-v.z);} };
struct cplane_t {Vector normal;float dist;}; cplane_t plane;
cplane_t MSurf_Plane(int) {return plane;}
void VectorNormalize(Vector& a){float n=sqrtf(a.Dot(a)); if(n){a.x/=n;a.y/=n;a.z/=n;}}
''' + function + r'''
int main(){ Vector out; plane.normal=Vector(0,0,1); plane.dist=2;
 Overlay_OverlayPlaneToWorld(Vector(0,0,1),0,Vector(1,2,7),out); assert(fabs(out.z-2)<0.0001f);
 Overlay_OverlayPlaneToWorld(Vector(1,0,0),0,Vector(1,2,7),out); assert(std::isfinite(out.x)&&std::isfinite(out.y)&&std::isfinite(out.z)); }
'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'test.cpp'; exe=Path(d)/'test.exe'; cpp.write_text(harness)
    subprocess.run(['cl','/nologo','/EHsc',str(cpp),'/Fe:'+str(exe)],cwd=d,check=True)
    subprocess.run([str(exe)],check=True)
print('Overlay projection tests passed')
