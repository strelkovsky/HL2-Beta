"""Blender background exporter for the two EP3 studies. Outputs SMD, QC and VTF 7.2."""
from pathlib import Path
import math
import struct
import sys
import bpy
import bmesh
import numpy as np
from mathutils import Vector

work = Path(__file__).resolve().parents[1] / 'build' / 'qa_ice' / 'modelbuild'
out = work / 'content'
matdir = out / 'materials' / 'ep3'
matdir.mkdir(parents=True, exist_ok=True)
(out / 'gameinfo.txt').write_text('''GameInfo
{
    game "EP3"
    FileSystem
    {
        SteamAppId 220
        SearchPaths
        {
            Game "|gameinfo_path|."
        }
    }
}
''', encoding='ascii')

# Palette slots in the shared atlas. RGB is sRGB, A controls local self-illumination.
palette = {
    'Brushed alloy': (158, 177, 182, 9), 'Blue-black steel': (53, 69, 81, 8),
    'Rubber': (28, 33, 39, 3), 'Ceramic enamel': (221, 225, 209, 15),
    'Petrol enamel': (30, 106, 122, 12), 'Signal orange': (253, 107, 25, 16),
    'Copper': (195, 106, 56, 13), 'Coolant': (48, 223, 250, 243),
    'Indicator': (187, 252, 255, 255), 'Fuel': (255, 158, 29, 229),
    'Arc': (183, 92, 255, 248), 'Enamel': (222, 129, 23, 16),
    'Cast housing': (85, 100, 110, 8),
}

def make_atlas():
    rng = np.random.default_rng(349)
    data = np.zeros((1024, 1024, 4), dtype=np.uint8)
    y, x = np.indices((256, 256))
    edge = np.minimum.reduce([x, y, 255-x, 255-y])
    for i, (name, color) in enumerate(palette.items()):
        grain = rng.normal(0, 1, x.shape)
        dirt = rng.normal(0, 1, (16, 16)).repeat(16, 0).repeat(16, 1)
        for radius in (1, 2, 4, 8, 12):
            dirt = (dirt + np.roll(dirt, radius, 0) + np.roll(dirt, radius, 1)) / 3
        value = grain * 2.4 + dirt * 9
        if color[3] > 128:
            value = 20 * np.sin(y * .025) + 4 * np.cos(x * .5)
        elif name == 'Rubber':
            value += 3 * np.sign(np.sin((x+y) * 1.4) * np.sin((x-y) * 1.4))
        else:
            if name in ('Brushed alloy', 'Copper', 'Cast housing', 'Blue-black steel'):
                value += rng.normal(0, 4, (256, 1)) + 13*np.sin(y*.049)
            # Oxidized corners, hairline milling marks and paint worn off the edges.
            value += np.where(edge < 11, 12 + grain*6, 0)
            value -= 21 * np.exp(-((edge-15)/5)**2) * np.maximum(.3,dirt+1)
            for _ in range(34):
                row, col = rng.integers(0, 256, 2)
                length = rng.integers(3, 35)
                value[row, col:col+length] += rng.uniform(-20, 32)
        tile = data[i//4*256:i//4*256+256, i%4*256:i%4*256+256]
        tile[:, :, :3] = np.clip(np.array(color[:3]) + value[:, :, None], 0, 255)
        tile[:, :, 3] = color[3]
    levels = []
    while True:
        levels.append(data.tobytes())
        if len(data) == 1:
            break
        n = len(data)//2
        data = np.rint(data.reshape(n, 2, n, 2, 4).mean(axis=(1,3))).astype(np.uint8)
    header = bytearray(80)
    struct.pack_into('<4sIIIHHIHH', header, 0, b'VTF\0', 7, 2, 80, 1024, 1024, 0x2000, 1, 0)
    struct.pack_into('<3f', header, 32, .25, .26, .27)
    struct.pack_into('<fIBIBBH', header, 48, 1., 0, len(levels), 13, 0, 0, 1)
    (matdir/'instrument.vtf').write_bytes(header + b''.join(reversed(levels)))
    (matdir/'instrument.vmt').write_text('''"VertexLitGeneric"
{
    "$basetexture" "ep3/instrument"
    "$selfillum" "1"
    "$model" "1"
    "$surfaceprop" "metal"
}
''', encoding='ascii')

    (matdir/'trim.vmt').write_bytes((matdir/'instrument.vmt').read_bytes())

def xyz(v):
    return ' '.join('%.6f' % a for a in v)

def mesh_parts(world):
    # Keep machined silhouettes and weighted corner normals at a lower game tessellation.
    for obj in bpy.context.scene.objects:
        if obj.type == 'CURVE':
            obj.data.resolution_u = 3 if world else 6
            obj.data.bevel_resolution = 1
        for mod in obj.modifiers:
            if mod.type == 'BEVEL':
                mod.segments = 1
                if world or max(obj.dimensions)<.36 or min(obj.dimensions)<.13 or obj.name.startswith(("Retainer","Tank guard","Rib","Inductor","Cooling vane")):
                    mod.show_viewport = False
    graph = bpy.context.evaluated_depsgraph_get()
    for obj in bpy.context.scene.objects:
        if obj.type not in ('MESH', 'CURVE', 'FONT') or obj.name == 'Ground':
            continue
        name = obj.name.split('.')[0]
        if world and (obj.type == 'FONT' or name in ('Socket recess','Telemetry','Allen bolt')):
            continue
        key = obj.active_material.name
        index = list(palette).index(key)
        eval_obj = obj.evaluated_get(graph)
        mesh = eval_obj.to_mesh()
        if obj.type == 'MESH' and len(mesh.vertices) > 60:
            bm = bmesh.new()
            bm.from_mesh(mesh)
            bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(33 if world else 26),
                                     verts=list(bm.verts), edges=list(bm.edges))
            bm.to_mesh(mesh)
            bm.free()
        mesh.calc_loop_triangles()
        points = [obj.matrix_world @ v.co for v in mesh.vertices]
        low = [min(p[i] for p in points) for i in range(3)]
        span = [max(p[i] for p in points)-low[i] for i in range(3)]
        normals = obj.matrix_world.to_3x3().inverted().transposed()
        corners = mesh.corner_normals
        for tri in mesh.loop_triangles:
            if tri.area < 1e-9:
                continue
            axis = max(range(3), key=lambda i: abs((normals @ tri.normal)[i]))
            u, v = ((1,2), (0,2), (0,1))[axis]
            face = []
            for loop in tri.loops:
                p = points[mesh.loops[loop].vertex_index]
                normal = (normals @ corners[loop].vector).normalized()
                s = (p[u]-low[u])/max(span[u], .001)
                t = (p[v]-low[v])/max(span[v], .001)
                uv = ((index%4 + .035 + .93*s)/4, 1-(index//4 + .965 - .93*t)/4)
                face.append((p, normal, uv))
            yield name, obj.location, face
        eval_obj.to_mesh_clear()
def dress_view(key):
    # Sight-side fittings are built in game LOD only. Do not write to the source blend.
    def part(name, material, pos, size, angle=0):
        bpy.ops.mesh.primitive_cube_add(size=1, location=pos)
        o = bpy.context.object
        o.name = name
        o.dimensions = size
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        o.rotation_euler.x = angle
        o.data.materials.append(bpy.data.materials[material])
    def disc(x, r, mat):
        bpy.ops.mesh.primitive_cylinder_add(vertices=32, radius=r, depth=.028,
            location=(x,0,1.305), rotation=(0,math.pi/2,0))
        bpy.context.object.name = 'Gauge'
        bpy.context.object.data.materials.append(bpy.data.materials[mat])
    if key == 'icegun':
        for obj in bpy.context.scene.objects:
            if obj.name.startswith('Dewar collar') and obj.active_material.name == 'Petrol enamel':
                obj.scale.y *= .89
                obj.scale.x *= .89
            if obj.name == 'Cryogenic vessel':
                obj.scale.y *= .91
                obj.scale.x *= .91
        for x,r,mat in [(1.862,.223,'Brushed alloy'),(1.882,.19,'Rubber'),
                        (1.902,.064,'Blue-black steel'),(1.925,.038,'Coolant')]:
            disc(x,r,mat)
        for j in range(13):
            a = math.radians(218-21*j)
            part('Gauge tick','Coolant' if j<10 else 'Signal orange',
                 (1.906,.145*math.cos(a),1.305+.145*math.sin(a)),(.012,.046,.017),a)
        part('Needle','Indicator',(1.919,.039,1.362),(.017,.132,.014),.97)
    else:
        bpy.data.objects.remove(bpy.context.scene.objects['Latch'], do_unlink=True)
        part('Control panel','Blue-black steel',(1.22,0,1.118),(.87,.75,.07))
        part('Display','Rubber',(1.22,0,1.16),(.74,.59,.024))
        for i in range(7):
            for j,mat in enumerate(('Fuel','Arc')):
                part('Power meter',mat if i<6-2*j else 'Cast housing',
                     (.936+.092*i,-.126+j*.252,1.178),(.059,.19,.018))
        for side in (-1,1):
            part('Edge protector','Blue-black steel',(.35,.461*side,1.034),(2.21,.074,.067))
            for x in (-.58,.4,1.33):
                part('Fastener','Brushed alloy',(x,.461*side,1.075),(.065,.068,.017))


def export(key, world):
    cryo = key == 'icegun'
    stem = ('w_' if world else 'v_') + key
    folder = work / stem
    folder.mkdir(exist_ok=True)
    scale = 4.1 if world else 3.8
    yaw = 0 if world else .155
    pitch = 0 if world else (.135 if cryo else .165)
    def direction(p):
        p = Vector((p.x*math.cos(pitch)+p.z*math.sin(pitch),p.y,p.z*math.cos(pitch)-p.x*math.sin(pitch)))
        return Vector((p.y*math.cos(yaw)+p.x*math.sin(yaw),
                       p.y*math.sin(yaw)-p.x*math.cos(yaw), p.z))
    origin = Vector((0,5.3,3.8) if world else (6.10,25.25,-8.02 if cryo else -7.65))
    def point(p):
        return origin+scale*direction(Vector(p))
    bones = [('root', Vector((0,0,0))), ('muzzle', point((-3.28 if cryo else -2.52,0,.33))),
             ('trigger', point((.85,0,-.55))), ('lock',point((1.8,0,.55)))]
    # One independent pivot for each cryogenic jaw or mixer fork.
    jaws = [(0,1),(-.866,-.5),(.866,-.5)] if cryo else [(i,j) for i in (-1,1) for j in (-1,1)]
    for i, (y,z) in enumerate(jaws):
        bones.append(('fork%d'%i,point((-2.42 if cryo else -1.28,y*.45,.34+z*.45))))
    def binding(name, center):
        if world:
            return 0
        if name in ('Collimator','Vectoring arm'):
            return 4+max(range(len(jaws)), key=lambda i: jaws[i][0]*center.y+jaws[i][1]*(center.z-.34))
        if name in ('Emitter','Mixer'):
            return 1
        if name == 'Trigger':
            return 2
        if name in ('Latch','Control panel','Display','Power meter'):
            return 3
        return 0
    if world:
        bones = bones[:1]
    nodes = 'version 1\nnodes\n'+''.join('%d "%s" %d\n'%(i,name,0 if i else -1)
        for i,(name,_) in enumerate(bones))+'end\nskeleton\n'
    def frame(seq, number, length):
        t = number / length
        pulse = math.sin(math.pi*t)**2
        kick = math.sin(math.pi*t)*math.exp(-5*t)*4.55
        lift = 0.
        amount = 0.
        slide = 0.
        recoil = 0.
        roll = 0.
        if seq == 'idle':
            lift = .062*math.sin(math.tau*t)
            roll = .003*math.sin(math.tau*t)
        elif seq in ('draw','holster'):
            a = 1-t if seq=='draw' else t
            lift = -6*a*a
            roll = -.24*a*a
            slide = -2.2*a*a
            amount = .24*pulse
        elif seq in ('fire','alt','scan'):
            amount = (.72*pulse + .41*kick) if seq != 'scan' else 1.4*pulse
            recoil = kick * {'fire':.73,'alt':1.32,'scan':.25}[seq]
            slide = -recoil + (.64*pulse if seq=='scan' else 0)
            roll = -.018*recoil
        elif seq == 'reload':
            roll = .29*pulse
            slide = -1.46*pulse
            amount = pulse
            lift = 1.17*pulse
        lines = ['time %d'%number]
        for i,(name,base) in enumerate(bones):
            pos = base.copy()
            rot = Vector((0,0,0))
            if i == 0:
                pos += Vector((0,slide,lift))
                rot = Vector((.019*recoil,roll,.004*recoil))
            elif i == 1:
                pos.y -= .59*recoil
            elif i == 2:
                rot.x = -.35*amount
            elif i == 3:
                pos.y += .57*amount
            else:
                y,z = jaws[i-4]
                if cryo:
                    pos += Vector((y*.29,-.39,z*.29))*amount
                else:
                    rot = Vector((z*.09,0,-y*.09))*amount
            lines.append('%d %s %s'%(i,xyz(pos),xyz(rot)))
        return '\n'.join(lines)+'\n'
    bind = frame('bind',0,1)
    count = 0
    with (folder/'mesh.smd').open('w',encoding='ascii') as f:
        f.write(nodes+bind+'end\ntriangles\n')
        for name, center, face in mesh_parts(world):
            b = binding(name,center)
            f.write('trim\n' if count >= 7600 else 'instrument\n')
            for p,n,uv in face:
                f.write('%d %s %s %s\n'%(b,xyz(point(p)),xyz(direction(n)),xyz(uv)))
            count += 1
        f.write('end\n')
    qc = ['$origin 0 0 0 180', '$modelname "ep3/%s.mdl"'%stem, '$body "body" "mesh.smd"',
          '$cdmaterials "ep3/"', '$surfaceprop "metal"']
    if world:
        qc.append('$attachment "muzzle" "root" %s'%xyz(bones[0][1]+point((-3.2,0,.34))))
        sequences = [('idle','IDLE',1)]
    else:
        qc += ['$attachment "muzzle" "muzzle" 0 0 0', '$attachment "eject" "lock" 0 0 0']
        sequences = [('idle','IDLE',72),('draw','DRAW',11),('holster','HOLSTER',7),
                     ('fire','PRIMARYATTACK',9),('alt','SECONDARYATTACK',10),
                     ('reload','RELOAD',24),('scan','FIDGET',14)]
    for seq,act,n in sequences:
        anim = ''.join(frame(seq,i,n) for i in range(n+1))
        (folder/(seq+'.smd')).write_text(nodes+anim+'end\n',encoding='ascii')
        activity = 'ACT_IDLE' if world else 'ACT_VM_'+act
        qc.append('$sequence %s "%s.smd" %s 1 fps 30 fadein 0.04 fadeout 0.04%s'%
                  (seq,seq,activity,' loop' if seq=='idle' else ''))
    (folder/'weapon.qc').write_text('\n'.join(qc)+'\n',encoding='ascii')
    if count > 15200:
        raise ValueError(stem+' exceeds the two dynamic mesh budgets')
    print(stem, count, 'triangles')

make_atlas()
for key, stem in (('icegun','cryo01'),('weaponizer','mix02')):
    bpy.ops.wm.open_mainfile(filepath=str(work.parent/'art'/(stem+'.blend')),load_ui=False)
    export(key,True)
    dress_view(key)
    export(key,False)
