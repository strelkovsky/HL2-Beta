"""Studio, primitives and materials for the EP3 Blender studies."""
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

def render(stem):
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
    sc.render.filepath=str(out/(stem+'.png'))
    sc.render.image_settings.file_format='PNG'
    sc.render.image_settings.color_mode='RGB'
    sc.render.use_file_extension=True
    b.ops.wm.save_as_mainfile(filepath=str(out/(stem+'.blend')))
    b.ops.render.render(write_still=True)
