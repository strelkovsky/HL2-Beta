from pathlib import Path
from itertools import count
from sys import argv

# Generate an editable Hammer map using only HL2 solids and shared props.
ids = count(1)
def kv(pairs):
    return ''.join(f'"{k}" "{v}"\n' for k,v in pairs)
def block(tag, data='', **fields):
    return tag+'\n{\n'+kv(fields.items())+data+'}\n'
def pt(v):
    return ' '.join(map(str,v))
def entity(kind, pos, **fields):
    ents.append(block('entity', id=next(ids), classname=kind, origin=pt(pos), **fields))
wall = 'concrete/concretewall001a'
slab = 'concrete/concretefloor005a'
metal = 'metal/metalroof004a'
deck = 'metal/metalfloor002a'
trim = 'dev/dev_measurewall01a'
lamp = 'lights/fluorescentwhite001a'
blue = 'dev/dev_measurewall01b'
solids,ents = [],[]
def box(x,y,z,X,Y,Z,mat=slab,scale=0.25,group=None):
    assert x<X and y<Y and z<Z
    faces = [
        ((x,y,Z),(x,Y,Z),(X,Y,Z),0),
        ((x,Y,z),(x,y,z),(X,y,z),0),
        ((x,y,z),(x,Y,z),(x,Y,Z),1),
        ((X,Y,z),(X,y,z),(X,y,Z),1),
        ((X,y,z),(x,y,z),(x,y,Z),2),
        ((x,Y,z),(X,Y,z),(X,Y,Z),2),
    ]
    sides = ''
    for idx,(a,b,c,i) in enumerate(faces):
        u = '0 1 0' if i==1 else '1 0 0'
        v = '0 0 -1' if i else '0 -1 0'
        sides += block('side',id=next(ids),plane=' '.join('('+pt(p)+')' for p in (a,b,c)),
            material=('tools/toolsnodraw' if mat==lamp and idx!=1 else mat),uaxis=f'[{u} 0] {scale}',vaxis=f'[{v} 0] {scale}',rotation=0,lightmapscale=16,smoothing_groups=0)
    (group if group is not None else solids).append(block('solid',sides,id=next(ids)))

def sign(x,y,n):
    box(x,y-54,172,x+8,y+54,300,deck)
    seg=[(-28,272,28,282),(18,240,28,272),(18,198,28,232),(-28,188,28,198),
         (-28,198,-18,232),(-28,240,-18,272),(-28,231,28,241)]
    for k in ('12','01643','01623')[n-1]:
        a,b,c,d=seg[int(k)]
        box(x-3,y-c,b,x,y-a,d,trim)
def props(x,y,z,model,angle=0):
    entity('prop_physics',(x,y,z),model='models/'+model+'.mdl',angles=f'0 {angle} 0')
def light(x,y,z,rgb):
    entity('light',(x,y,z),_light=rgb,_quadratic_attn=1,_linear_attn=0,_constant_attn=0)

# Range faces east. The bridge lane has a walkable escape staircase at its west end.
box(-896,-768,-176,960,768,-144)
box(-928,-800,-176,-896,800,480,wall)
box(960,-800,-176,992,800,480,wall)
box(-896,-800,-176,960,-768,480,wall)
box(-896,768,-176,960,800,480,wall)
box(-896,-768,448,960,768,480,deck)
box(-896,-768,-144,-224,768,0)
box(224,-768,-144,960,768,0)
for y in (-768,224):
    box(-224,y,-144,224,y+544,0)
for i in range(8):
    box(-224+16*i,-216,-144,-208+16*i,216,-16*(i+1),deck)
# Bullet-permeable grate in the lower lane, clear of the bridge and stairs.
grille = []
for y in range(-112,113,16):
    box(28,y-1,-144,31,y+1,-46,'metal/metalgrate001a',group=grille)
for z in range(-136,-46,16):
    box(31,-116,z,33,116,z+2,'metal/metalgrate001a',group=grille)
ents.append(block('entity',''.join(grille),id=next(ids),classname='func_detail'))
for y in (-122,116):
    box(26,y,-144,34,y+6,-42,metal)
box(26,-116,-46,34,116,-42,trim)
light(104,72,-32,'158 211 255 170')
for x in (-240,224):
    box(x,-224,0,x+16,224,2,trim)
for y in (-252,228):
    for x in (-216,208):
        box(x,y,0,x+8,y+16,51,metal)
    box(-216,y,46,216,y+16,52,trim)
for y in (-756,740):
    for x in (-832,-480,-128,224,576,912):
        box(x,y-12,0,x+28,y+16,426,metal)
for x in (-860,-510,-160,190,540,890):
    box(x,-768,411,x+24,768,448,metal)
for y in (-508,0,508):
    for x in (-660,24,712):
        box(x-110,y-20,416,x+110,y+20,448,metal)
        box(x-78,y-6,412,x+78,y+6,416,lamp)
        light(x,y,356,'213 235 255 610' if y==0 else '255 232 199 570')
for y in (-252,228):
    box(308,y,0,344,y+24,411,metal)
    box(872,y,0,908,y+24,411,metal)
    box(308,y,332,908,y+24,360,metal)
    box(308,y,0,908,y+24,112,wall)
    box(308,y,112,908,y+24,122,trim)
for n,y in enumerate((508,0,-508),1):
    box(924,y-176,0,960,y+176,336,deck)
    box(916,y-182,0,926,y-166,336,trim)
    box(916,y+166,0,926,y+182,336,trim)
    sign(908,y,n)
    light(756,y,150,'180 222 255 260')
# Raised teleport destination with backstop and low cover.
box(394,-152,0,778,152,88,wall)
box(390,-156,88,782,156,96,deck)
box(384,-156,76,394,156,84,trim)
for i in range(6):
    box(782+i*20,-100,0,802+i*20,100,96-16*i,metal)
for y in (-160,144):
    box(448,y,96,473,y+16,153,trim)
    box(448,y,153,473,y+16,159,metal)
# Firing lane. Thin barriers and staggered breakables.
box(240,312,0,252,486,94,wall)
box(432,562,0,448,702,110,wall)
for x,y in [(400,384),(590,600),(710,405),(790,485)]:
    props(x,y,42,'props_junk/wood_crate001a',12)
for x,y in [(630,-500),(716,-558),(766,-478)]:
    props(x,y,52,'props_c17/oildrum001_explosive')
for x,y in [(-380,-484),(-352,-568),(-380,484),(-352,568)]:
    props(x,y,42,'props_junk/wood_crate001a',15)
for y in (-380,380):
    props(-470,y,20,'props_debris/concrete_chunk02a')
    props(-390,y,24,'props_junk/metal_paintcan001a')
# Blob transfer line along the south wall. The opening faces north.
# Use convex 12-sided detail brushes so the pipes do not split the room's visleaves.
pipe_solids = []
def tube(axis, a, b, x, y, radius, mat):
    from math import cos, sin, tau
    def ring(d):
        result = []
        for n in range(12):
            u,v = round(radius*cos(n*tau/12)),round(radius*sin(n*tau/12))
            result.append((d,y+u,46+v) if axis==0 else (x+v,d,46+u))
        return result
    low,high = ring(a),ring(b)
    def face(p,q,r,uv):
        u,v = [('0 1 0','0 0 -1'),('1 0 0','0 0 -1'),('1 0 0','0 1 0')][uv]
        return block('side',id=next(ids),plane=' '.join('('+pt(t)+')' for t in (p,q,r)),
            material=mat,uaxis=f'[{u} 0] 0.25',vaxis=f'[{v} 0] 0.25',rotation=0,lightmapscale=12,smoothing_groups=0)
    sides = face(low[0],low[3],low[6],axis)+face(high[6],high[3],high[0],axis)
    for n in range(12):
        j = (n+1)%12
        uv = 2 if abs(low[j][2]-low[n][2])<abs(low[j][1-axis]-low[n][1-axis]) else 1-axis
        sides += face(low[n],high[n],high[j],uv)
    pipe_solids.append(block('solid',sides,id=next(ids)))
pipe_mat='metal/metalpipe001a'
tube(0,-752,-40,0,-700,30,pipe_mat)
for x in range(-691,-90,100):
    tube(0,x,x+9,0,-700,34,deck)
    box(x,-722,0,x+9,-678,24,metal,group=pipe_solids)
for x,name,dest,color,rgb in [(-720,'ep3_pipe_in','ep3_pipe_out',trim,'255 170 82 110'),
                              (-72,'ep3_pipe_out','ep3_pipe_in',blue,'72 185 255 110')]:
    tube(1,-700,-630,x,0,33,pipe_mat)
    tube(1,-650,-643,x,0,37,deck)
    tube(1,-638,-626,x,0,39,color)
    tube(1,-626,-624,x,0,30,'tools/toolsblack')
    for s in (-1,1):
        box(x+s*34-2,-627,43,x+s*34+2,-623,49,metal,group=pipe_solids)
    light(x,-560,114,rgb)
    entity('func_pipe_entrance',(x,-599,46),angles='0 90 0',targetname=name,target=dest,flowrate=15)
ents.append(block('entity',''.join(pipe_solids),id=next(ids),classname='func_detail'))
# Start and restock area.
for y in (-276,256):
    box(-884,y,0,-560,y+20,76,metal)
    box(-884,y,76,-560,y+20,84,trim)
    box(-875,y,84,-570,y+20,88,metal)
box(-852,-144,0,-792,144,6,deck)
box(-890,-146,0,-864,146,162,metal)
box(-864,-128,90,-857,128,112,blue)
light(-798,0,110,'112 202 255 245')
for y in (-172,156):
    box(-774,y,0,-300,y+16,1,trim)
for y in (-214,212):
    light(28,y,-48,'110 194 255 230')
entity('info_player_start',(-680,0,8),angles='0 0 0')
entity('ep3_range',(-700,0,32))
entity('info_node',(-380,500,12))
entity('info_node',(56,500,12))
entity('info_node',(520,500,12))
entity('info_node',(807,500,12))
world=block('world',''.join(solids),id=next(ids),mapversion=1,classname='worldspawn',skyname='sky_day01_01')
header=block('versioninfo',editorversion=400,editorbuild=6412,mapversion=1,formatversion=100,prefab=0)
Path(argv[1]).write_text(header+world+''.join(ents),encoding='ascii')
