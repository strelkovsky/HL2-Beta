"""Original cryogenic tool concept. Run with blender -b -t 6 -P this_file."""
import bpy as b, math
from mathutils import Vector
from math import sin,cos,pi
from pathlib import Path
out=Path(__file__).resolve().parents[1]/'build'/'qa_ice'/'art'
out.mkdir(parents=True,exist_ok=True)
b.ops.wm.read_factory_settings(use_empty=True)
sc=b.context.scene
sc.render.engine='CYCLES'
sc.cycles.samples=12
sc.cycles.use_denoising=True
sc.render.resolution_x=1440
sc.render.resolution_y=920
sc.render.resolution_percentage=100
sc.view_settings.view_transform='AgX'
sc.view_settings.look='AgX - Medium High Contrast'
sc.world=b.data.worlds.new("Studio")
sc.world.use_nodes=True
sc.world.node_tree.nodes.get('Background').inputs[0].default_value=(.19,.25,.32,1)
def paint(name,rgb,m=0,r=.32,light=0):
    a=b.data.materials.new(name)
    a.use_nodes=True
    p=a.node_tree.nodes.get("Principled BSDF")
    p.inputs['Base Color'].default_value=(*rgb,1)
    p.inputs['Metallic'].default_value=m
    p.inputs['Roughness'].default_value=r
    if light:
        p.inputs['Emission Color'].default_value=(*rgb,1)
        p.inputs['Emission Strength'].default_value=light
    a.diffuse_color=(*rgb,1)
    return a
steel=paint('Brushed alloy',(.28,.36,.4),.88)
dark=paint('Blue-black steel',(.035,.058,.075),.82)
black=paint('Rubber',(.011,.018,.022),.05,.64)
white=paint('Ceramic enamel',(.75,.79,.74),.38,.26)
blue=paint('Petrol enamel',(.015,.14,.19),.5)
orange=paint('Signal orange',(.98,.17,.025),.24)
copper=paint('Copper',(.55,.21,.08),.86)
lit=paint('Coolant',(.028,.72,.95),.12,.17,2.4)
pale=paint('Indicator',(.51,.96,1),.18,.2,3.8)
floor=paint('Studio floor',(.025,.038,.053),.1,.55)
def finish(name,mat,bevel):
    o=b.context.object
    o.name=name
    o.data.materials.append(mat)
    if bevel:
        f=o.modifiers.new('Machined edges','BEVEL')
        f.width=bevel
        f.segments=3
        f.harden_normals=True
        o.modifiers.new('Face normals','WEIGHTED_NORMAL')
    return o
def box(name,p,d,mat,bevel=.04,rot=0):
    b.ops.mesh.primitive_cube_add(size=1,location=p)
    o=b.context.object
    o.dimensions=d
    b.ops.object.transform_apply(location=False,rotation=False,scale=True)
    o.rotation_euler[1]=rot
    return finish(name,mat,bevel)
def cyl(name,p,r,l,mat,axis='x',bevel=.014,n=48):
    b.ops.mesh.primitive_cylinder_add(vertices=n,radius=r,depth=l,location=p,rotation={'x':(0,pi/2,0),'y':(pi/2,0,0),'z':(0,0,0)}[axis])
    return finish(name,mat,bevel)
def hose(name,points,r,mat):
    data=b.data.curves.new(name,'CURVE')
    data.dimensions='3D'
    data.bevel_depth=r
    data.bevel_resolution=4
    s=data.splines.new('BEZIER')
    s.bezier_points.add(len(points)-1)
    for k,p in zip(s.bezier_points,points):
        k.co=p
        k.handle_left_type=k.handle_right_type='AUTO'
    o=b.data.objects.new(name,data)
    sc.collection.objects.link(o)
    data.materials.append(mat)
def label(value,p,size,mat):
    b.ops.object.text_add(location=p,rotation=(pi/2,0,0))
    o=b.context.object
    o.name=value
    o.data.body=value
    o.data.size=size
    o.data.align_x='CENTER'
    o.data.align_y='CENTER'
    o.data.extrude=.002
    o.data.materials.append(mat)
# Axial cold head with adjustable three-jaw collimator.
cyl('Pressure core',(-.48,0,.32),.42,4.52,dark)
for x,r,w,m in [(-2.87,.42,.4,steel),(-3.1,.38,.09,black),(-3.16,.31,.05,lit),(-3.19,.26,.04,blue),(-3.22,.19,.04,black),(-3.25,.092,.03,pale),(-2.62,.55,.16,orange),(-2.45,.58,.21,dark),(-2.26,.55,.10,steel),(-1.69,.422,1.08,lit),(-1.1,.58,.18,steel),(-.98,.61,.09,black),(-.83,.64,.21,blue)]:
    cyl('Emitter', (x,0,.32),r,w,m)
for j in range(10):
    cyl('Cooling vane',(-2.2+j*.108,0,.32),.54,.04,copper if j in (0,1,8,9) else dark)
for j in range(6):
    a=pi*(j+.5)/3
    y,z=.56*cos(a),.32+.56*sin(a)
    cyl('Retainer',(-1.7,y,z),.038,1.54,steel)
    cyl('Allen bolt',(-2.56,y,z),.066,.084,dark,n=6)
for i in range(3):
    a=2*pi*i/3+pi/2
    for x,r,l,w,mat in [(-2.77,.63,.94,.18,white),(-3.12,.615,.19,.2,dark),(-3.23,.617,.045,.155,lit),(-2.49,.62,.32,.21,blue)]:
        o=box('Collimator',(x,r*cos(a),.32+r*sin(a)),(l,.22,w),mat,.032)
        o.rotation_euler[0]=a-pi/2
# Split insulated housing and marked removable cartridge.
box('Spine',(.63,0,.27),(3.22,1.03,1.1),dark,.19)
box('Rear cap',(2.03,0,.32),(.68,1.12,1.16),blue,.18)
box('Upper cowling',(.61,0,.67),(2.87,1.18,.67),white,.145)
box('Lower shell',(.52,0,-.045),(2.93,1.13,.53),blue,.125)
for x in (-.6,1.55):
    box('Clamp',(x,0,.37),(.13,1.21,1.29),steel,.05)
    for z in (.79,.02):
        cyl('Socket',(x,-.628,z),.059,.064,dark,'y',n=6)
        cyl('Socket recess',(x,-.66,z),.029,.009,black,'y',n=6)
for i in range(6):
    box('Vent',(.83+.097*i,-.589,.69),(.051,.035,.29),black,.017,.23)
box('Rating plate',(.045,-.599,.697),(.97,.033,.365),dark,.04)
label('CRYO   /   01',(.045,-.62,.71),.142,white)
label('ICE   PROJECTOR',(.045,-.62,.598),.046,lit)
box('Latch',(1.87,-.57,.32),(.21,.1,.4),orange,.028)
for i in range(12):
    box('Charge scale',(-.28+.132*i,-.58,-.045),(.073,.026,.13),lit if i<9 else dark,.012,-.15)
cyl('Cryogenic vessel',(.51,0,1.305),.34,2.33,steel)
for x,r,w,m in [(.48,.346,1.55,blue),(-.52,.38,.23,dark),(-.68,.22,.21,copper),(1.54,.38,.23,dark),(1.75,.25,.22,orange),(.48,.35,1.27,lit),(-.16,.36,.04,white),(1.13,.36,.04,white)]:
    cyl('Dewar collar',(x,0,1.305),r,w,m)
for x in (-.3,1.27):
    box('Tank cradle',(x,0,1.03),(.13,.73,.32),steel,.045)
for j in range(5):
    a=j*2*pi/5
    cyl('Tank guard',(.54,.353*cos(a),1.305+.353*sin(a)),.03,1.96,steel)
for i in (-1,1):
    hose('Heat exchanger',[(-.74,0,1.3),(-1.03,.22*i,1.22),(-1.16,.54*i,.86),(-1.5,.59*i,.77),(-2.4,.51*i,.64)],.051,copper)
    hose('Return hose',[(1.94,.41*i,.11),(2.28,.64*i,-.28),(1.28,.68*i,-.53),(-.35,.67*i,-.54),(-1.07,.62*i,-.02)],.074,black)
    for x in (-.23,.67,1.63):
        cyl('Compression nut',(x,.67*i,-.53),.092,.075,copper,n=8)
# Isolated shock grips. All panels remain editable.
box('Rear grip mount',(1.21,0,-.4),(1.36,.74,.36),steel,.1)
box('Handle',(1.35,0,-.99),(.57,.61,1.46),black,.11,-.23)
for i in range(7):
    box('Grip insert',(1.27+i*.035,0,-.72-i*.137),(.58,.65,.065),dark,.021,-.23)
box('Heel',(1.51,0,-1.7),(.74,.69,.19),blue,.06)
box('Trigger',(.84,0,-.75),(.13,.18,.44),orange,.05,-.34)
hose('Trigger guard',[(.23,0,-.22),(.26,0,-.92),(.5,0,-1.08),(1.14,0,-1.08)],.057,steel)
box('Grip rail',(-1.15,0,-.4),(1.72,.59,.22),dark,.05)
box('Front grip',(-1.24,0,-.86),(.57,.59,1.06),black,.095,.15)
for i in range(6):
    box('Foregrip insert',(-1.19-i*.02,0,-.59-i*.13),(.595,.61,.06),dark,.02,.15)
box('Front grip cap',(-1.32,0,-1.38),(.64,.64,.14),orange,.03)
box('Ground',(0,0,-1.92),(200,200,.22),floor,0)
def aim(o,pos):
    o.rotation_euler=(Vector(pos)-o.location).to_track_quat('-Z','Y').to_euler()
for xyz,energy,color,size in [((-3,-4,7),850,(1,.9,.78),5),((4,2,6),1150,(.58,.81,1),4),((-5,3,1),730,(.31,.69,1),3),((2,-6,1),370,(.95,.96,1),4)]:
    b.ops.object.light_add(type='AREA',location=xyz)
    o=b.context.object
    o.data.energy=energy
    o.data.color=color
    o.data.shape='DISK'
    o.data.size=size
    aim(o,(0,0,0))
b.ops.object.camera_add(location=(-6.1,-11,4.25))
sc.camera=b.context.object
sc.camera.data.type='ORTHO'
sc.camera.data.ortho_scale=7.65
aim(sc.camera,(-.4,0,.03))
sc.render.filepath=str(out/'cryo01.png')
sc.render.image_settings.file_format='PNG'
sc.render.image_settings.color_mode='RGB'
sc.render.use_file_extension=True
b.ops.wm.save_as_mainfile(filepath=str(out/'cryo01.blend'))
b.ops.render.render(write_still=True)
