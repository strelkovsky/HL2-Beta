"""Install the Orange Box canal scenes and physics materials."""
import argparse
import re
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read


SCENES = ('arrest_getgoing_nag01', 'arrest_stop', 'arrest_theyllbelookingforyou',
          'mary_01', 'mary_02', 'mary_nag01', 'mary_nag02', 'mary_nag03',
          'mudcops_converse', 'mudcops_startle', 'station1_radio', 'station1_radio_loop',
          'massacre_scene00', 'massacre_scene01b', 'massacre_scene01c',
          'massacre_scene01d', 'massacre_scene02', 'massacre_scene_die01',
          'matt_01', 'matt_02', 'matt_03', 'matt_survived', 'matt_goodluck',
          'matt_go_nag01', 'matt_go_nag02', 'matt_go_nag03', 'matt_go_nag04',
          'matt_go_nag05',
          # Station 6, the shelling and the airboat handoff. Include the
          # env_speaker response variants as well as the map's explicit VCDs.
          'shanty_greet01', 'shanty_greet02', 'shanty_greet03',
          'shanty_go_nag01', 'shanty_go_nag02', 'shanty_go_nag03',
          'female01/stn6_incoming', 'male01/stn6_shellingus',
          'airboat', 'airboat02', 'airboat03', 'arlene_lookatplayer',
          'arlene_postidle', 'arlene_postidle_headup',
          'airboat_go_nag01', 'airboat_go_nag02', 'airboat_go_nag03',
          'airboat_nag01', 'airboat_nag02', 'airboat_nag03',
          'gman_watching', 'gman_watching_short',
          # The resistance outpost, including the talker/nags_canals responses.
          'gc_gategreet1', 'gc_gategreet2', 'gc_gategreet3',
          'gc_pre_briefing1', 'gc_briefing1', 'gc_briefing1_post',
          'vort_canals_workloop', 'gc_vort_lookplayer', 'gc_goodbye1',
          'gc_nagpullboat_01', 'gc_nagmaproom_01', 'gc_nagmaproom_02',
          'gc_nagmaproom_03', 'gc_nagmaproom_f_02',
          'gc_nagleavecave_01', 'gc_nagleavecave_02', 'gc_nagleavecave_03',
          'gc_nagleavecave_f_02', 'gc_nagleavecave_m_01')


def add_canal_surfaces(current, retail):
    # The legacy engine reads a single file. Keep all existing material indices.
    for name, base in ((b'Wood_lowdensity', b'wood'), (b'Wood_Crate', b'wood'),
                       (b'slipperymetal', b'metal')):
        pattern = rb'(?im)^[ \t]*"' + name + rb'"\s*\{[^{}]*\}'
        if re.search(pattern, current):
            continue
        block = re.search(pattern, retail)
        if not block or not re.search(rb'(?i)"base"\s*"' + base + b'"', block.group()):
            raise ValueError(f'Missing Orange Box definition for {name!r}')
        # Our surface parser has no acoustic reflectivity field.
        data = re.sub(rb'(?im)^[ \t]*"audioreflectivity"[^\r\n]*\r?\n', b'', block.group())
        current = current.rstrip() + b'\r\n\r\n' + data + b'\r\n'
    # Keep both the base and the buoyant variant. Legacy sound slots inherit
    # from plastic except for the barrel impact bank already in the game.
    for name in (b'plastic_barrel', b'plastic_barrel_buoyant'):
        pattern = rb'(?im)^[ \t]*"' + name + rb'"\s*\{[^{}]*\}'
        if re.search(pattern, current):
            continue
        block = re.search(pattern, retail)
        if not block:
            raise ValueError(f'Missing Orange Box definition for {name!r}')
        fields = dict(re.findall(rb'(?m)^\s*"([^"]+)"\s*"([^"]+)"', block.group()))
        if name == b'plastic_barrel':
            props = [(b'base', b'plastic')]
            props.extend((key, fields[key]) for key in
                         (b'density', b'thickness', b'elasticity', b'friction', b'gamematerial'))
            props.append((b'impact', fields[b'impacthard']))
        else:
            if fields[b'base'].lower() != b'plastic_barrel':
                raise ValueError('Unexpected buoyant barrel base')
            props = [(key, fields[key]) for key in (b'base', b'density')]
        body = b''.join(b'\t"%s"\t"%s"\r\n' % pair for pair in props)
        current = current.rstrip() + b'\r\n\r\n"' + name + b'"\r\n{\r\n' + body + b'}\r\n'
    return current


def add_canal_propdata(current, retail):
    # The channel markers on d1_canals_10 inherit this class.
    pattern = rb'(?im)^[ \t]*"Wooden\.ExtraLarge"\s*\{[^{}]*\}'
    if re.search(pattern, current):
        return current
    block = re.search(pattern, retail)
    anchor = re.search(rb'(?im)^[ \t]*"Wooden\.Large"\s*\{[^{}]*\}', current)
    if not anchor or not block or not re.search(rb'(?i)"base"\s*"Wooden\.Base"', block.group()):
        raise ValueError('Missing wooden prop data for canal markers')
    return current[:anchor.end()] + b'\r\n\r\n' + block.group() + current[anchor.end():]


def add_chase_sounds(files, engine, installation, sounds):
    vehicles = read(engine, 'scripts/game_sounds_vehicles.txt')
    audio = open_gcf(installation / 'steamapps/source sounds.gcf')
    helicopter = read(engine, 'scripts/npc_sounds_attackheli.txt')
    for source, cue in ((vehicles, b'Airboat.FireGunLoop'),
                        (vehicles, b'Airboat.FireGunRevDown'),
                        (helicopter, b'NPC_AttackHelicopter.ChargeGun'),
                        (helicopter, b'NPC_AttackHelicopter.DropMine'),
                        (helicopter, b'NPC_AttackHelicopterGrenade.Ping')):
        name = rb'(?im)^"' + re.escape(cue) + rb'"\s*'
        match = re.search(name + rb'\{(?:[^{}]|\{[^{}]*\})*\}', source)
        if not match:
            raise ValueError(f'Missing vehicle sound {cue!r}')
        if not re.search(name, sounds):
            sounds = sounds.rstrip() + b'\r\n\r\n' + match.group() + b'\r\n'
        for wave in re.findall(rb'(?i)"wave"\s*"((?:weapons/airboat|npc/attack_helicopter)/\w+\.wav)"', match.group()):
            path = 'sound/' + wave.decode('ascii')
            files[path] = read(audio, path)
    return sounds


def apc_fragments(installation):
    # The 2007 overlay replaces just the hull. Keep each mesh, collision
    # model and vertex buffers together in the same depot as its MDL.
    shared = open_gcf(installation / 'steamapps/source 2007 shared models.gcf')
    base = open_gcf(installation / 'steamapps/source models.gcf')
    files = {}
    for number in range(1, 7):
        stem = f'models/combine_apc_destroyed_gib{number:02d}'
        depot = shared if shared.has_entry(f'hl2/{stem}.mdl') else base
        for ext in ('.mdl', '.vvd', '.phy', '.dx80.vtx', '.dx90.vtx', '.sw.vtx'):
            files[stem + ext] = read(depot, stem + ext)
    return files


def canal_scenes(installation):
    archive = open_gcf(installation / 'steamapps/half-life 2 content.gcf')
    files = {}
    for scene in SCENES:
        path = f'scenes/canals/{scene}.vcd'
        data = read(archive, path)
        if scene in ('mary_01', 'massacre_scene02'):
            # These cues need gender-specific localized VO from the canals bank.
            for cue in (b'help01', b'overhere01'):
                data = data.replace(b'npc_citizen.' + cue, b'canals.massacre_' + cue)
        files[path] = data
    # The hidden Vortigaunt on d1_canals_13 uses npc_vortigaunt.chant03.
    cave = 'scenes/npc/vortigaunt/cavechant.vcd'
    files[cave] = read(archive, cave)
    chant = 'sound/npc/vort/vort_pain3.wav'
    files[chant] = read(open_gcf(installation / 'steamapps/source sounds.gcf'), chant)
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('backup', type=Path)
    args = parser.parse_args()
    files = apc_fragments(args.installation)
    files.update(canal_scenes(args.installation))
    engine = open_gcf(args.installation / 'steamapps/base source engine 2.gcf')
    # Station 6 uses a named ambient_generic with a nested rndwave block.
    bank = 'scripts/game_sounds_canals_retail_missing.txt'
    sounds = add_chase_sounds(files, engine, args.installation, (args.output / bank).read_bytes())
    # The Vortigaunt borrows a line from the coast sound bank after the briefing.
    if not re.search(rb'(?im)^"barn\.vmech_accept"\s*\{', sounds):
        coast = read(engine, 'scripts/level_sounds_coast.txt')
        cue = re.search(rb'(?im)^"barn\.vmech_accept"\s*\{[^{}]*\}', coast)
        if not cue:
            raise ValueError('Missing post-briefing Vortigaunt cue')
        sounds = sounds.rstrip() + b'\r\n\r\n' + cue.group() + b'\r\n'
    voice = 'sound/vo/coast/barn/vmech_accept.wav'
    files[voice] = read(open_gcf(args.installation / 'steamapps/half-life 2_russian.gcf'), voice)
    files[bank] = sounds
    if not re.search(rb'(?im)^\s*"LoudSpark"\s*\{', sounds):
        ambient = read(engine, 'scripts/game_sounds_ambient_generic.txt')
        spark = re.search(rb'(?im)^"LoudSpark"\s*\{(?:[^{}]|\{[^{}]*\})*\}', ambient)
        if not spark:
            raise ValueError('Missing Orange Box LoudSpark sound')
        files[bank] = sounds.rstrip() + b'\r\n\r\n' + spark.group() + b'\r\n'
    props = 'scripts/propdata.txt'
    files[props] = add_canal_propdata((args.output / props).read_bytes(), read(engine, props))
    surfaces = 'scripts/surfaceproperties.txt'
    files[surfaces] = add_canal_surfaces((args.output / surfaces).read_bytes(), read(engine, surfaces))
    install(files, args.output, args.backup)


if __name__ == '__main__':
    main()
