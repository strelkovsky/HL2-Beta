"""Install the three tested Ravenholm community maps from local archives. No scripts or binaries."""
import argparse
import io
import re
import struct
import zipfile
import zlib
from pathlib import Path, PurePosixPath
from ep3_leaves import legacy_leaves

PROJECT = 'styleguide_ravenholm_01_2_fix'
WORKSHOP = {'3119257422': 'gm_warren_spectors_ravenholm', '3437375356': 'unwelcome_company'}
ALLOWED = {'.mdl','.vtx','.vvd','.phy','.vmt','.vtf'}

def read_gma(path, name):
    with path.open('rb') as f:
        if f.read(5) != b'GMAD\x03':
            raise ValueError('Expected GMA 3')
        f.read(16)
        def string():
            s = bytearray()
            while len(s) < 65536:
                b = f.read(1)
                if b == b'\0':
                    return bytes(s)
                if not b:
                    break
                s.extend(b)
            raise ValueError('Bad GMA string')
        while string():
            pass
        for _ in range(3):
            string()
        f.read(4)
        offsets = {}
        offset = 0
        while struct.unpack('<I', f.read(4))[0]:
            key = string().decode('utf-8')
            size, crc = struct.unpack('<QI', f.read(12))
            offsets[key] = (offset, size, crc)
            offset += size
        offset, size, crc = offsets[f'maps/{name}.bsp']
        if size > 200_000_000:
            raise ValueError('Unexpected map size')
        f.seek(offset, 1)
        data = f.read(size)
        if len(data) != size or (crc and zlib.crc32(data) != crc):
            raise ValueError('Incomplete GMA entry')
        return data

def legacy_cube(t):
    # GMod VTF 7.5 stores six cubemap faces. The legacy loader strides past
    # a seventh spheremap at each mip. The renderer samples the first six.
    if t[:12] != b'VTF\0\x07\0\0\0\x05\0\0\0' or not struct.unpack_from('<I',t,20)[0] & 0x4000:
        return t
    offset,w,h = struct.unpack_from('<IHH',t,12)
    fmt,mips = struct.unpack_from('<IB',t,52)
    if t[80:84] != b'0\0\0\0' or offset not in (88,96) or fmt not in (3,15,24):
        raise ValueError('Unrecognized 7.5 cubemap')
    result = bytearray(t[:88])
    struct.pack_into("<I",result,12,88)
    struct.pack_into("<I",result,68,1)
    struct.pack_into("<I",result,84,88)
    result[8] = 4
    for level in reversed(range(mips)):
        x,y = max(w>>level,1),max(h>>level,1)
        size = x*y*(8 if fmt==24 else 3) if fmt!=15 else ((x+3)//4)*((y+3)//4)*16
        result.extend(t[offset:offset+6*size])
        result.extend(t[offset:offset+size])
        offset += 6*size
    if offset != len(t):
        raise ValueError('Truncated cubemap')
    return bytes(result)

def short_path(key):
    return key.replace('models/temp_file_deletion/','models/uc/')

def junction_apc_script():
    # The prototype's custom tuning was not included. Keep the low gear
    # needed on the church hill and limit speed through the switchback.
    path = Path(__file__).resolve().parents[1]/'build/hl2/scripts/vehicles/apc_npc.txt'
    data = path.read_bytes()
    for key, value in ((b'horsepower', b'750'), (b'maxspeed', b'17')):
        data, count = re.subn(rb'(?im)^([ \t]*"' + key + rb'"\s+)"[^"]+"',
                              rb'\g<1>"' + value + b'"', data)
        if count != 1:
            raise ValueError(f'Unexpected {key} in {path}')
    return data


def pak_assets(data, extra, junction=False):
    # Repack only map resources. Keep Project Beta overrides local to its BSP.
    dst = io.BytesIO()
    seen = set()
    with zipfile.ZipFile(io.BytesIO(data)) as original, zipfile.ZipFile(dst,'w') as new:
        if junction:
            new.writestr('scripts/vehicles/ravenholm_apc_npc.txt', junction_apc_script())
        for src in (original,extra):
            if not src:
                continue
            # Keep complete Orange Box model families where GMod ships MDL 49.
            use_base = {s[:-4].lower() for s in src.namelist() if s.endswith('.mdl')
                        and struct.unpack_from('<I',src.read(s),4)[0] == 49}
            for entry in src.infolist():
                key = entry.filename.lower().replace('\\','/')
                p = PurePosixPath(key)
                if not key.startswith(('materials/','models/')) or p.suffix not in ALLOWED:
                    continue
                if '..' in p.parts or ':' in key or key in seen or len(key) >= 128:
                    continue
                if entry.file_size > 32_000_000:
                    raise ValueError(key)
                seen.add(key)
                if key.startswith("models/") and key.split(".")[0] in use_base:
                    continue
                payload = src.read(entry)
                new.writestr(short_path(key),legacy_cube(payload) if p.suffix=='.vtf' else payload)
        if junction:
            # Missing displacement, ground and overlay materials in the
            # original archive. Keep substitutes local to this BSP.
            replacements = {
                'snow/blendgrasssnow001d': 'WorldVertexTransition\n{\n "$basetexture" "nature/grassfloor003a"\n "$basetexture2" "nature/snowfloor003a"\n "$surfaceprop" "snow"\n}',
                'snow/grassfloor003a_snow02': 'LightmappedGeneric\n{\n "$basetexture" "nature/snowfloor003a"\n "$surfaceprop" "snow"\n}',
            }
            for n in ('02', '03'):
                replacements['decals/vinesdead_' + n] = (
                    'LightmappedGeneric\n{\n "$basetexture" "decals/ivy' + n + '"\n'
                    ' "$vertexcolor" "1"\n "$vertexalpha" "1"\n "$translucent" "1"\n'
                    ' "$decal" "1"\n "$color" "[0.62 0.45 0.32]"\n}')
            for name, material in replacements.items():
                key = 'materials/' + name + '.vmt'
                if key not in seen:
                    new.writestr(key, (material + '\n').encode('ascii'))
        if 'materials/cable/rope_back.vmt' not in seen:
            new.writestr('materials/cable/rope_back.vmt',
                b'Cable\n{\n "$basetexture" "cable/rope"\n "$bumpmap" "cable/cablenormalmap"\n "$vertexcolor" "1"\n "$nocull" "1"\n}\n')
    return dst.getvalue()

# No raven_m1 sound script ships with the prototype. Use local Orange Box
# waves on these emitters only, retaining the original position and timing.
JUNCTION_AMBIENCE = {
    b'ravenholm.m1_indoor_generic': b'd1_town.ConcreteBuilding',
    b'ravenholm.m1_outdoor_generic': b'd1_town.Street',
    b'ravenholm.m1_outdoor_high': b'd1_town.Rooftop',
}

JUNCTION_SOUNDS = {
    b'warehouse_door_move': b'doors/heavy_metal_move1.wav',
    b'warehouse_door_stop': b'doors/heavy_metal_stop1.wav',
    b'broke_valve': b'physics/metal/metal_box_break1.wav',
    b'valve_placement': b'buttons/lever1.wav',
    b'watertower_roll': b'physics/metal/metal_box_strain1.wav',
    b'watertower_impactsound': b'physics/metal/metal_large_debris1.wav',
    b'watertower_fall': b'physics/metal/metal_large_debris2.wav',
    b'watertower_impacttruck': b'physics/metal/metal_sheet_impact_hard8.wav',
    b'trainexplode': b'ambient/explosions/explode_5.wav',
    b'place_fuse': b'buttons/lightswitch2.wav',
}


def junction_warehouse(e, fields):
    name = fields.get(b'targetname')
    # The included EP2 VCD lacks the prototype's events. Keep the actual
    # trigger_look and scripted reach, then let the relay start the wait.
    if fields.get(b'hammerid') == b'1604344':
        e = re.sub(rb'"OnTrigger" "_(?:test_valve|scooter_break_valve_ss),[^"]*"\s*', b'', e)
    elif name == b'scooter_break_valve_ss':
        # Reach from the walkable side of the pipe, not in front of its socket.
        e = e.replace(b'1059 -7412 -1532', b'1112 -7415 -1531')
        e = e.replace(b'0 225 0', b'0 205 0')
        e = re.sub(rb'"OnBeginSequence" "_scooter_break_valve_ss,[^"]*"\s*', b'', e)
    elif name == b'broken_valve_prop':
        # This is the cosmetic broken wheel parented to Scooter's hand.
        # TurnOff hides it but a solid attachment blocks his own hull trace.
        e = e.replace(b'"solid" "6"', b'"solid" "0"')
    elif name == b'break_valve_logic':
        e = e[:-1] + (b'"OnTrigger" "scooter_valve_idle_ss,BeginSequence,,0.6,1"\n'
                      b'"OnTrigger" "broken_valve_prop,TurnOff,,1.5,1"\n}')
    elif name == b'lcs_valve_start':
        e = re.sub(rb'"OnCompletion" "scooter_valve_idle_ss,[^"]*"\s*', b'', e)
    elif name == b'scooter_valve_idle_ss':
        # Remain at the reach mark until the replacement wheel is mounted.
        e = e.replace(b'"m_fMoveTo" "1"', b'"m_fMoveTo" "0"')
        e = e.replace(b'citizen4_valve', b'idle_subtle')
    elif name == b'scooter_valve_fixed_ss':
        e = e.replace(b'citizen4_valve', b'idle_subtle')
    elif name == b'scooter_valve_fixed_moveto_ss':
        e = e.replace(b'1109.16 -7447.82 -1531', b'1140 -7312 -1531')
    elif name == b'scooter_works_keypad':
        # The shutter only rises 50 units. Use the existing exit trigger to
        # silence the reminder as soon as the player ducks through it.
        e = e[:-1] + b'"OnEndSequence" "warehouse_exit_nags,TurnOn,,1.8,1"\n}'
    elif name == b'warehouse_valve_rotator':
        e = e.replace(b'scooter_follows_to_exit_,Activate', b'scooter_follows_to_exit,Activate')
    return e


def junction_vehicles(ents):
    # Both point_templates keep their original names. The map lost its
    # vehicle keys and its custom suspension file is absent from the archive.
    pairs = {b'test_apc_driver': b'test_apc', b'church_assault_apc_driver': b'church_assault_apc'}
    has_third = any(b'"targetname" "test_apc_path3"' in e for e in ents)
    # The archive has the brush tank but no impulse entity to knock it
    # towards the street when the legs break.
    impulse = not any(b'"targetname" "watertower2_physexplosion"' in e for e in ents)
    # At slower tick rates the original pickup timer freezes the freight
    # car while the locomotive is still pushing it past the third node.
    freeze = b'"OnPlayerPickup" "traincar1,DisableMotion,,4.6,-1"'
    end = b'trainyard_train1_path7'
    defer_freeze = (any(freeze in e for e in ents) and
                    any(b'"targetname" "' + end + b'"' in e for e in ents))
    # The street ambush names two groups that are absent from this BSP.
    # An empty set of eligible nodes prevents both cover and firing searches.
    street_groups = {b'combine_watertower_street': b'streets_combine_hints',
                     b'harry': b'watertower_rebel_hints'}
    hints = {match.group(1).lower() for e in ents
             if re.search(rb'"classname"\s+"info_(?:node_)?hint"', e, re.I)
             for match in re.finditer(rb'"group"\s+"([^"]+)"', e, re.I)}
    # The archive has the supports and the impact trigger, but the
    # animated tank and its driver are missing. Reuse the other tank.
    tank = next((e for e in ents if b'"targetname" "watertower2_tower"' in e
                 and b'"classname" "func_physbox"' in e), None)
    if any(b'"targetname" "watertower_tower"' in e or b'"targetname" "watertower_anim"' in e for e in ents):
        tank = None
    # The boards split the office and the catwalk into disconnected
    # navigation zones when the graph is built. Only open this link when
    # the office relay fires, so Scooter still waits for the player.
    office_link = (any(b'"nodeid" "684"' in e and b'1615 -7037 -1403' in e for e in ents)
                   and any(b'"nodeid" "21"' in e and b'1620 -7116 -1404' in e for e in ents))
    # Only one of the three catwalk destinations spawns the runner.
    runner_output = b'"OnSpawnNPC" "upper_combine0_aiss,StartSchedule,,0,-1"'
    runner = (any(runner_output in e and b'"targetname" "upper_building_combine_maker"' in e for e in ents)
              and any(b'"targetname" "upper_building_combine_destination"' in e
                      and b'"RenameNPC" "upper_building_combine0"' in e for e in ents))
    # Project Beta's demo exit is in the middle of the approach. Its
    # disconnect command is stripped, leaving a 999-second black screen.
    demo_exit = any(b'"targetname" "finalka"' in e and b'ae,Command,disconnect,' in e for e in ents)
    for e in ents:
        fields = dict(re.findall(rb'"([^"]+)"\s+"([^"]*)"',e))
        name = fields.get(b'targetname')
        if demo_exit:
            if name == b'finalka':
                continue
            e = e.replace(b'"OnTrigger" "finalka,Enable,,0,-1"\n', b'')
            if name == b'church_assault_apc':
                e = e[:-1] + b'"OnDeath" "jp_demo_end,ShowHudHint,,5,1"\n}'
        if name == b'apc_track3':
            # Leave clearance for the front bumper against the church wall.
            e = e.replace(b'"origin" "-304 -2028 -872"', b'"origin" "-304 -2060 -872"')
        # Keep the two basement victims clear of the tilted shelf and
        # each other when the Orange Box ragdolls settle and reload.
        if fields.get(b'classname') == b'prop_ragdoll':
            if fields.get(b'hammerid') == b'1498877':
                e = e.replace(b'59 -2713 -1085', b'50 -2673 -1085')
            if fields.get(b'hammerid') == b'1697423':
                e = e.replace(b'92 -2720 -1070', b'18 -2760 -1085')
                e = e.replace(b'-38.5 180 0', b'-85 180 0')
        # WC 21 is flush with the thin catwalk. Trace down from above
        # its surface so the graph does not put the node 128 units below.
        if office_link and fields.get(b'nodeid') == b'21':
            e = e.replace(b'1620 -7116 -1404', b'1620 -7116 -1396')
        if office_link and name == b'warehouse_office_resolved_relay':
            e = e[:-1] + b'"OnTrigger" "jp_office_link,TurnOn,,0,1"\n}'
        group = street_groups.get(name)
        if group and group not in hints and fields.get(b'hintgroup') == group:
            e = re.sub(rb'"hintgroup"\s+"[^"]*"\s*', b'', e)
        if tank:
            if name == b'watertower_constraint':
                continue  # Both ends of the old train hinge are gone.
            if name == b'watertower_legs_breakable' and b'watertower_anim,SetAnimation' in e:
                e = e.replace(b'watertower_anim,SetAnimation,map01_falling_watertower,0,',
                              b'watertower_tower,EnableMotion,,1.5,')
                e = e.replace(b'watertower_tower,SetParentAttachment,Attachment_1,0,',
                              b'jp_street_impact,Impact,,1.52,')
                e = e.replace(b'combine_watertower_street,SetHealth,0,3,',
                              b'jp_street_hit,Enable,,0,')
            if name == b'watertower_teleport_trigger' and fields.get(b'classname') == b'trigger_teleport':
                # Only close out the ambush if the tank actually reaches the street.
                yield (b'{\n"classname" "trigger_once"\n"targetname" "jp_street_hit"\n'
                       b'"model" "' + fields[b'model'] + b'"\n"origin" "824 -3400 -1230"\n'
                       b'"StartDisabled" "1"\n"spawnflags" "8"\n"filtername" "watertower_tower_filter"\n'
                       b'"OnTrigger" "combine_watertower_street,SetHealth,0,0,1"\n}')
        if name == b'combine_watertower_street_standoff':
            # The only covered nodes are on the far side of the fence.
            e = e[:-1] + b'"HoldPosition" "1"\n}'
        if name == b'bs_watertower':
            e = e.replace(b'"spawnflags" "4"', b'"spawnflags" "1048580"')  # SF_BULLSEYE_PERFECTACC
        # Kate needs to see the tower across the street (>1024 units).
        if name == b'kate' and fields.get(b'additionalequipment') == b'weapon_rpg':
            flags = int(fields.get(b'spawnflags', b'0')) | 256  # SF_NPC_LONG_RANGE
            e = re.sub(rb'"spawnflags" "[0-9]+"', b'"spawnflags" "%d"' % flags, e)
        if name == b'kate_move_for_shot_ss':
            e = e.replace(b'"angles" "0 0 0"', b'"angles" "0 79 0"')
        if name == b'watertower_trigger' and b'kate_move_for_shot_ss,BeginSequence' in e:
            # If the player runs, the first move is still active. Let the
            # second move finish naturally rather than cancelling after 1 s.
            e = e.replace(b'kate_move_for_shot_ss,CancelSequence,,1,',
                          b'kate_hide_move_ss,CancelSequence,,0,')
            e = e.replace(b'kate_move_for_shot_ss,BeginSequence,,0,',
                          b'kate_move_for_shot_ss,BeginSequence,,0.4,')
        if runner and name == b'upper_building_combine_maker':
            e = e.replace(runner_output, b'')
        if runner and name == b'upper_building_combine_destination' and fields.get(b'RenameNPC') == b'upper_building_combine0':
            e = e[:-1] + runner_output + b'\n}'
        if runner and name == b'upper_combine_aiss':
            # The two window gunners are behind the closed green door.
            # Retarget them after the catwalk without running into the door.
            e = e.replace(b'"schedule" "6"', b'"schedule" "3"')
        if runner and name == b'upper_combine0_aiss':
            # Let the runner switch to fire when the player enters the aisle.
            e = e.replace(b'"interruptability" "2"', b'"interruptability" "0"')
        # The lower destinations rename their soldiers into the attic
        # group. The second maker would then order survivors up a player-only
        # ladder. Keep the two ambushes independent.
        if name == b'lower_stairs_combine_spawn':
            e = e.replace(b'"RenameNPC" "upper_stairs_combine"', b'"RenameNPC" "lower_stairs_combine"')
        if name == b'lower_stairs_combine_aiss':
            e = e.replace(b'"m_iszEntity" "upper_stairs_combine"', b'"m_iszEntity" "lower_stairs_combine"')
            # Keep the rush, but allow a soldier to shoot when he meets
            # the player on the narrow stairs instead of pushing past.
            e = e.replace(b'"interruptability" "1"', b'"interruptability" "0"')
        # Both the depot catwalk and the attic ladder can leave the player
        # off the walk graph. Acquire the enemy without forcing a run to it.
        if name in (b'combine_wave3_aiss', b'upper_stairs_combine_aiss') and fields.get(b'goalent') == b'!player':
            e = e.replace(b'"schedule" "6"', b'"schedule" "3"')
        if defer_freeze and freeze in e:
            e = e.replace(freeze, b'')
        if defer_freeze and name == end:
            e = e[:-1] + b'"OnPass" "traincar1,DisableMotion,,0.5,1"\n}'
        if fields.get(b'classname') == b'env_soundscape':
            key = fields.get(b'soundscape')
            if key in JUNCTION_AMBIENCE:
                e = e.replace(b'"soundscape" "' + key + b'"',
                              b'"soundscape" "' + JUNCTION_AMBIENCE[key] + b'"')
        if fields.get(b'classname') == b'ambient_generic':
            key = fields.get(b'message', b'')
            prefix = b'raven_m1.ravsnd_'
            if key.startswith(prefix) and key[len(prefix):] in JUNCTION_SOUNDS:
                e = e.replace(b'"message" "' + key + b'"',
                              b'"message" "' + JUNCTION_SOUNDS[key[len(prefix):]] + b'"')
        if impulse and fields.get(b'filtername') == b'watertower2_filter' and fields.get(b'classname') == b'func_clip_vphysics':
            continue
        if impulse and name == b'watertower2_push_trigger':
            # Avoid pinning the surviving brush tank against the far rail.
            e = e.replace(b'"speed" "4000"', b'"speed" "1"')
        if impulse and name == b'watertower2_legs_breakable':
            e = e.replace(b'watertower2_physexplosion,Explode,,0.1,', b'jp_tower_impact,Impact,,0.15,')
        if fields.get(b'classname') == b'npc_apcdriver' and name in pairs and not fields.get(b'vehicle'):
            e = e[:-1] + b'"vehicle" "' + pairs[name] + b'"\n}'
        # The third wave supplies test_apc_exit via GotoPathCorner.
        if name == b'test_apc_path2' and not has_third:
            e = e.replace(b'"target" "test_apc_path3"', b'')
        yield junction_warehouse(e, fields)
    if demo_exit:
        yield (b'{\n"classname" "env_hudhint"\n"targetname" "jp_demo_end"\n'
               b'"origin" "-304 -2028 -872"\n"message" "JPS_End"\n}')
    if not any(b'"targetname" "warehouse_exit_nags"' in e for e in ents):
        yield (b'{\n"classname" "env_speaker"\n"targetname" "warehouse_exit_nags"\n'
               b'"origin" "820 -6850 -1360"\n"rulescript" "scripts/talker/fall_map01_nags.txt"\n'
               b'"spawnflags" "1"\n"concept" "WarehouseExitNag"\n"delaymin" "15"\n"delaymax" "20"\n}')
    if runner:
        # The direct segment from WC 558 to 557 clips the shelving.
        # Turn in the aisle the player actually walks through.
        yield (b'{\n"classname" "info_node"\n"nodeid" "760"\n"origin" "184 -2767 -991"\n}')
    if office_link:
        yield (b'{\n"classname" "info_node_link"\n"targetname" "jp_office_link"\n'
               b'"origin" "1617 -7076 -1404"\n"startnode" "684"\n"endnode" "21"\n'
               b'"spawnflags" "1"\n"linktype" "1"\n"initialstate" "0"\n}')
        # WC 162 on the stair flight loses both walk links in the
        # generated graph, leaving only jumps off the landing.
        for start, end in ((b'21', b'162'), (b'162', b'682')):
            yield (b'{\n"classname" "info_node_link"\n"origin" "1513 -7116 -1444"\n'
                   b'"startnode" "' + start + b'"\n"endnode" "' + end + b'"\n'
                   b'"spawnflags" "1"\n"linktype" "1"\n"initialstate" "1"\n}')
    if tank:
        copy = re.sub(rb'"hammerid" "[0-9]+"', b'', tank)
        copy = re.sub(rb'"origin" "[^"]+"', b'"origin" "1026 -3141 -872"', copy)
        yield copy.replace(b'watertower2_tower', b'watertower_tower')
        yield (b'{\n"classname" "env_physimpact"\n"targetname" "jp_street_impact"\n'
               b'"origin" "1026 -3141 -843"\n"angles" "-24 235 0"\n'
               b'"spawnflags" "15"\n"magnitude" "345"\n}')
    if impulse:
        yield (b'{\n"classname" "env_physimpact"\n"targetname" "jp_tower_impact"\n'
               b'"origin" "-137 -1980 -448"\n"angles" "0 180 0"\n'
               b'"spawnflags" "15"\n"magnitude" "155"\n}')


def convert(name,raw,extra=None):
    if raw[:8] != b'VBSP\x14\0\0\0':
        raise ValueError('Expected a BSP 20 release')
    data = bytearray(raw)
    def info(i):
        o,n,v,flags = struct.unpack_from('<4I',data,8+16*i)
        if o+n > len(raw) or flags:
            raise ValueError(f'Unsupported lump {i}')
        return o,n,v
    def lump(i):
        o,n,_ = info(i)
        return raw[o:o+n]
    def append(i,value):
        data.extend(bytes(-len(data)%4))
        struct.pack_into('<4I',data,8+16*i,len(data),len(value),0,0)
        data.extend(value)
    leaves = legacy_leaves(lump(10), info(10)[2], lump(52), lump(56))
    game,size,_ = info(35)
    for i in range(struct.unpack_from('<I',data,game)[0]):
        index = game+4+i*16
        tag,flags,v,pos,n = struct.unpack_from('<4sHHII',data,index)
        if tag != b'prps':
            continue
        if flags or v not in (6,10) or not (game <= pos < pos+n <= game+size):
            raise ValueError('Unsupported static props')
        # Both maps use the pre-Orange Box prefix followed by extra lighting flags.
        for j in range(struct.unpack_from('<I',data,pos)[0]):
            off = pos+4+128*j
            path = raw[off:off+128].split(b'\0')[0].decode('ascii')
            data[off:off+128] = short_path(path).encode('ascii').ljust(128,b'\0')
        at = pos+4+128*struct.unpack_from('<I',data,pos)[0]
        at += 4+2*struct.unpack_from('<I',data,at)[0]
        count = struct.unpack_from('<I',data,at)[0]
        at += 4
        stride = {6:64,10:72}[v]
        if at+count*stride != pos+n:
            raise ValueError('Unexpected static prop record layout')
        for j in range(count):
            offset = at+j*stride
            data[at+j*60:at+j*60+60] = raw[offset:offset+60]
        struct.pack_into('<H',data,index+6,5)
        struct.pack_into('<I',data,index+12,at-pos+count*60)
    ents = re.findall(rb'\{[^{}]*\}',lump(0))
    if not ents or b'"worldspawn"' not in ents[0]:
        raise ValueError('Missing worldspawn')
    if name == PROJECT:
        ents = list(junction_vehicles(ents))
        if b'"worldspawn"' not in ents[0]:
            raise ValueError('Junction worldspawn must remain the first entity')
    blocked = re.compile(rb'"classname"\s+"(?:point_(?:client|server)command|lua_run|trigger_changelevel|logic_autosave)"',re.I)
    ents = [e.replace(b'models/temp_file_deletion/',b'models/uc/').replace(b'\x1b',b',') for e in ents if not blocked.search(e)]
    ents[0] = ents[0].replace(b'"startdark" "1"',b'"startdark" "0"')
    # A zero-height fire in Unwelcome Company feeds 0/0 into the old damage bounds.
    ents = [e.replace(b'"firesize" "0"', b'"firesize" "1"') if b'"classname" "env_fire"' in e else e for e in ents]
    # Use existing retail decal names and the representable spotlight width.
    ents = [e.replace(b'"decals/soot_01"',b'"decals/scorch1"')
             .replace(b'"decals/stain006"',b'"decals/decalstain006a"')
             .replace(b'"spotlightwidth" "128"',b'"spotlightwidth" "102"')
             .replace(b'"spotlightwidth" "500"',b'"spotlightwidth" "102"') for e in ents]
    ents.append(b'{\n"classname" "ep3_range"\n"targetname" "ep3_field_kit"\n}')
    assets = pak_assets(lump(40),extra,name == PROJECT)
    o,n,_ = info(40)
    if all(not info(i)[1] or sum(info(i)[:2]) <= o for i in range(64) if i!=40):
        del data[o:]
    for i in (51,52,55,56):
        struct.pack_into('<4I',data,8+16*i,0,0,0,0)
    append(10,leaves)
    append(0,b'\n'.join(ents)+b'\n\0')
    append(40,assets)
    struct.pack_into('<I',data,4,19)
    return data

def install(dest,name,raw,extra=None):
    result = convert(name,raw,extra)
    output = dest/(name+'.bsp')
    temp = output.with_suffix('.bsp.new')
    temp.write_bytes(result)
    temp.replace(output)
    print(name,len(result))

if __name__ == '__main__':
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser()
    parser.add_argument('--archives',type=Path,default=root/'build/qa_ice/ravenholm')
    parser.add_argument('--dest',type=Path,default=root/'build/qa_ice/ravenholm/converted')
    args = parser.parse_args()
    args.dest.mkdir(exist_ok=True,parents=True)
    for item,name in WORKSHOP.items():
        path = args.archives/'steamcmd/steamapps/workshop/content/4000'/item
        gma, = path.glob('*.gma')
        install(args.dest,name,read_gma(gma,name))
    with zipfile.ZipFile(args.archives/'projectbeta-136.archive') as z:
        install(args.dest,PROJECT,z.read('maps/'+PROJECT+'.bsp'),z)
