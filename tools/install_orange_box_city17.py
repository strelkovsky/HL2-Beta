"""Install retail City 17 medic models, scenes, dialogue and sound cues."""
import argparse
import re
import struct
from pathlib import Path

from sourcepp import vpkpp
from import_orange_box_boxcar import install
from install_orange_box_prison import blocks, register


def archive_reader(path, prefix):
    names = {}

    def index(name, _entry):
        if name.lower().startswith(prefix):
            names[name[4:].lower()] = name

    archive = vpkpp.GCF.open(str(path), index)
    if archive is None:
        raise OSError(path)

    def read(key):
        if key not in names:
            return None
        data = archive.read_entry(names[key])
        if not data:
            raise OSError(f"Cannot read {key} in {path}")
        return data

    return names, read


def medic_models(archives):
    # Shared 2007 only contains three companion files for male_09. Use
    # complete sets from the base archive and verify the shared overrides.
    folder = "models/humans/group03m/"
    _, read = archive_reader(archives / "source models.gcf", "hl2/" + folder)
    _, shared = archive_reader(archives / "source 2007 shared models.gcf", "hl2/" + folder)
    heads = [f"male_{i:02}" for i in range(1, 10)]
    heads += [f"female_{i:02}" for i in (1, 2, 3, 4, 6, 7)]
    offsets = {".mdl": 8, ".vvd": 8, ".phy": 12, ".dx80.vtx": 16, ".dx90.vtx": 16, ".sw.vtx": 16}
    files = {}
    for head in heads:
        checksums = set()
        for suffix, offset in offsets.items():
            key = folder + head + suffix
            data = shared(key) or read(key)
            if not data or len(data) < offset + 4:
                raise ValueError(f"Missing or incomplete model file {key}")
            checksums.add(data[offset:offset + 4])
            files[key] = data
        if len(checksums) != 1:
            raise ValueError(f"Mismatched model files for {head}")
    return files


def concrete_chunks(game, archives):
    """Merge only the retail concrete group into the project's prop definitions."""
    key = "scripts/propdata.txt"
    _, read = archive_reader(archives / "source 2007 binaries.gcf", "hl2/" + key)
    group = re.compile(rb'"ConcreteChunks"\s*\{[^{}]*\}', re.I)
    retail = group.search(read(key)).group()
    local = (game / key).read_bytes()
    if group.search(local):
        local = group.sub(lambda _: retail, local, count=1)
    else:
        end = re.search(rb'(?m)^\t\}\s*\}\s*\Z', local)
        if not end or b'"BreakableModels"' not in local:
            raise ValueError("Cannot locate the end of BreakableModels in propdata.txt")
        local = local[:end.start()] + b"\t\t" + retail + b"\r\n" + local[end.start():]

    files = {key: local}
    _, models = archive_reader(archives / "source models.gcf", "hl2/models/props_debris/")
    _, materials = archive_reader(archives / "source materials.gcf", "hl2/materials/models/props_debris/")
    offsets = {".mdl": 8, ".vvd": 8, ".phy": 12, ".dx80.vtx": 16, ".dx90.vtx": 16, ".sw.vtx": 16}
    chunks = set(re.findall(rb'"(models[^"]+)\.mdl"', retail, re.I))
    if not chunks:
        raise ValueError("Empty ConcreteChunks in Orange Box")
    for chunk in sorted(chunks):
        stem = chunk.decode("ascii").lower().replace("\\", "/")
        checksums = set()
        for suffix, offset in offsets.items():
            name = stem + suffix
            data = models(name)
            if not data or len(data) < offset + 4:
                raise ValueError(f"Incomplete concrete model {name}")
            checksums.add(data[offset:offset + 4])
            files[name] = data
        if len(checksums) != 1:
            raise ValueError(f"Mismatched model files for {stem}")
    for ext in (".vmt", ".vtf"):
        name = "materials/models/props_debris/concretedebris_chunk01" + ext
        files[name] = materials(name)
        if not files[name]:
            raise ValueError(f"Missing material {name}")
    return files


def canister_models(archives):
    prefix = "models/props_combine/headcrabcannister01"
    _, read = archive_reader(archives / "source models.gcf", "hl2/" + prefix)
    offsets = {".mdl": 8, ".vvd": 8, ".phy": 12, ".dx80.vtx": 16, ".dx90.vtx": 16, ".sw.vtx": 16}
    files = {}
    for model in ("a", "a_skybox", "b"):
        checksums = set()
        for suffix, offset in offsets.items():
            key = prefix + model + suffix
            data = read(key)
            if not data or len(data) < offset + 4:
                raise ValueError(f"Incomplete canister model {key}")
            checksums.add(data[offset:offset + 4])
            files[key] = data
        if len(checksums) != 1:
            raise ValueError(f"Mismatched model files for {prefix}{model}")
    return files


def barney_lead_rules(game, archives):
    """Replace the prototype response matching every Barney concept with retail lead rules."""
    _, read = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/talker/")
    root = "scripts/talker/response_rules.txt"
    path = "scripts/talker/city17_barney_lead.txt"
    include = b'#include "talker/city17_barney_lead.txt"'
    data = (game / root).read_bytes()
    data = re.sub(rb'(?im)^rule\s+"odell_lead_success"\s*\{[^{}]*\}', b'', data)
    if include not in data:
        data = data.rstrip() + b"\r\n" + include + b"\r\n"

    retail = read(root)
    barney = read("scripts/talker/npc_barney.txt")
    lines = []
    for name in (b"IsBarney", b"ConceptLeadStart", b"ConceptLeadComingBack",
                 b"ConceptLeadCatchup", b"IsMap_d3_c17_09", b"IsMap_d3_c17_10b"):
        pattern = rb'(?im)^criterion\s+"' + name + rb'"[^\r\n]*'
        if not re.search(pattern, data):
            match = re.search(pattern, retail + b"\n" + barney)
            if not match:
                raise ValueError(f"Missing retail criterion {name!r}")
            lines.append(match[0].split(b"//")[0].rstrip())
    rules = barney[barney.index(b"// Barney Leader speech"):]
    lines.append(rules.replace(b"\r", b"").replace(b"\n", b"\r\n"))
    return {root: data, path: b"\r\n".join(lines)}


def city_scenes(game, archives):
    _, read = archive_reader(archives / "half-life 2 content.gcf", "hl2/scenes/")
    paths = set()
    ambient = set()
    for bsp in sorted((game / "maps").glob("d3_c17_*.bsp")):
        with bsp.open("rb") as f:
            f.seek(8)
            start, size = struct.unpack("<ii", f.read(8))
            f.seek(start)
            entities = f.read(size).replace(b"\\", b"/")
        for ent in re.findall(rb'\{[^{}]*\}', entities):
            if re.search(rb'"classname"\s+"ambient_generic"', ent, re.I):
                ambient.update(x.lower() for x in re.findall(rb'"message"\s+"([^"]+)"', ent, re.I))
            # Retail maps use legacy door keys as well as Orange Box overrides.
            elif re.search(rb'"classname"\s+"prop_door_rotating"', ent, re.I):
                ambient.update(x.lower() for x in re.findall(
                    rb'"sound(?:move|open|close|locked|unlocked)(?:override)?"\s+"([^"]+)"', ent, re.I))
            # Moving brushes keep their sound names in class-specific keyvalues.
            elif re.search(rb'"classname"\s+"func_(?:door|door_rotating|rotating|movelinear|tracktrain|button|rot_button)"', ent, re.I):
                ambient.update(x.lower() for x in re.findall(
                    rb'"(?:message|noise[12]|startsound|stopsound|movesound)"\s+"([^"]+)"', ent, re.I))
        paths.update(key.decode().lower() for key in re.findall(
            rb'"(scenes/[\w./-]+\.vcd)"', entities, re.I))
    if not paths:
        raise ValueError(f"No City 17 scenes found in {game}")
    files = barney_lead_rules(game, archives)
    paths.update(key.decode().lower() for key in re.findall(
        rb'"(scenes/[\w./-]+\.vcd)"', files["scripts/talker/city17_barney_lead.txt"], re.I))
    events = set()
    for key in sorted(paths):
        data = read(key)
        if not data or ".." in key.split("/"):
            raise ValueError(f"Invalid or missing scene {key}")
        files[key] = data
        events.update(x.lower() for x in re.findall(
            rb'event\s+speak\s+[^{}]*\{[^{}]*?\bparam\s+"([^"]+)"', data, re.I))
    events.discard(b"null")
    return files, events, ambient


def wave_paths(block):
    # Several retail random sound lists contain commented-out takes.
    active = re.sub(rb"//[^\r\n]*", b"", block)
    for wav in re.findall(rb'"wave"\s+"([^"]+)"', active, re.I):
        key = wav.decode().lower().replace("\\", "/").lstrip("#*!?^<>@()~+")
        for gender in ("male", "female"):
            yield "sound/" + key.replace("$gender", gender)


def streetwar_soundscapes(game, archives, scripts_only=False):
    # The last Street War map references Citadel ambience, which in turn
    # includes combat beds defined in the Street War script.
    _, scripts = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/")
    manifest = "scripts/soundscapes_manifest.txt"
    files = {manifest: (game / manifest).read_bytes()}
    waves = set()
    for chapter in ("streetwar", "citadel"):
        filename = f"soundscapes_{chapter}.txt"
        key = "scripts/" + filename
        data = scripts(key)
        if not data:
            raise FileNotFoundError(key)
        files[key] = data
        files[manifest] = register(files[manifest], b"file", filename.encode())
        waves.update(wave_paths(data))
    if not scripts_only:
        _, read = archive_reader(archives / "source sounds.gcf", "hl2/sound/ambient/")
        for wave in sorted(waves):
            data = read(wave)
            if not data:
                raise FileNotFoundError(wave)
            files[wave] = data
    return files


def sound_entries(game, archives, events, ambient):
    manifest = "scripts/game_sounds_manifest.txt"
    data = (game / manifest).read_bytes()
    supplement = "game_sounds_city17_missing.txt"
    existing = {}
    for name in re.findall(rb'(?im)^[ \t]*"(?:precache_file|declare_file)"\s*"scripts/([^"]+)"', data):
        path = game / "scripts" / name.decode()
        if path.name.lower() != supplement and path.is_file():
            for event, block in blocks(path.read_bytes()):
                existing.setdefault(event, block)
    names, read = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/")
    # Preserve the existing fallback for installations without a mounted script.
    events.update(ambient & {b"song27", b"song30"})
    missing = events - existing.keys()
    # Only import new ambient sound definitions shipped by retail. Existing
    # scripts can point at different WAVs. Leave raw filenames and music alone.
    candidates = {key for key in ambient - existing.keys()
                  if not key.startswith(b"song") and b"music" not in key
                  and not key.endswith((b".wav", b".mp3"))}
    added = {}
    # Use the same named ambient cues as the retail manifest, but only when
    # their audio is already available through the local game search paths.
    mounted = game.parent / "ob_content"
    music = mounted / "scripts/level_sounds_music.txt"
    mounted_waves = set()
    if music.is_file():
        for event, block in blocks(music.read_bytes()):
            if event not in ambient or event in existing:
                continue
            paths = set(wave_paths(block))
            if paths and all(path.startswith("sound/music/") and ".." not in path.split("/")
                             and any((root / path).is_file() for root in (game, mounted))
                             for path in paths):
                added[event] = block
                mounted_waves.update(paths)
    for key in sorted(names):
        if "sounds" in key and key.endswith(".txt"):
            for event, block in blocks(read(key)):
                if event in missing or (event in candidates and "music" not in key):
                    added.setdefault(event, block)
    # The sinking car in d3_c17_06a references a cue omitted from the retail
    # scripts. Use the loop and volume from d1_canals.util_toxic_slime, with
    # the same channel and attenuation as the nearby streetwar.slimegurgle cues.
    loop = b"streetwar.slimeloop01"
    if loop in candidates and loop not in added:
        added[loop] = b'\r\n'.join((
            b'"streetwar.slimeloop01"',
            b'{',
            b'    "channel"    "CHAN_STATIC"',
            b'    "volume"     "0.2"',
            b'    "pitch"      "PITCH_NORM"',
            b'    "soundlevel" "SNDLVL_80dB"',
            b'    "wave"       "ambient/levels/canals/toxic_slime_loop1.wav"',
            b'}',
        ))
    unresolved = missing - added.keys()
    if unresolved:
        raise ValueError(f"Missing retail sound events {sorted(unresolved)}")
    existing.update(added)
    events.update(added)
    waves = set()
    for event in events:
        waves.update(wave_paths(existing[event]))
    waves.difference_update(mounted_waves)
    # The engine already mounts this track from the local ob_content search path.
    waves.discard("sound/music/hl2_song27_trainstation2.mp3")
    return {
        manifest: register(data, b"precache_file", supplement.encode()),
        "scripts/" + supplement: b"\r\n\r\n".join(added.values()) + b"\r\n",
    }, waves


def dialogue(game, archives, waves):
    _, russian = archive_reader(archives / "half-life 2_russian.gcf", "hl2/sound/vo/")
    _, sound = archive_reader(archives / "source sounds.gcf", "hl2/sound/")
    files = {}
    for key in sorted(waves):
        if ".." in key.split("/") or ":" in key or not (key.endswith(".wav") or key == "sound/music/hl2_song30.mp3"):
            raise ValueError(key)
        if key.startswith("sound/vo/"):
            data = russian(key)
            if not data:
                # Some gendered scene cues only ship with a male take.
                print(f"No Russian take in archive: {key}")
                continue
        else:
            if (game / key).is_file():
                continue
            data = sound(key)
            if not data:
                raise ValueError(key)
        files[key] = data
    return files


def repair_effects(game, archives):
    # These events already exist in the manifest but reference obsolete WAVs.
    # Patch the source entries in place. Duplicate names are ignored by the engine.
    replacements = {
        "sounds.txt": {
            b"breakable.computer": "game_sounds_physics.txt",
            b"breakable.spark": "game_sounds_physics.txt",
            b"basecombatweapon.weapondrop": "game_sounds.txt",
        },
        "game_sounds_player.txt": {
            b"hl2player.flashlighton": "game_sounds_player.txt",
            b"hl2player.flashlightoff": "game_sounds_player.txt",
        },
    }
    _, scripts = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/")
    files, waves = {}, set()
    for name, entries in replacements.items():
        dest = "scripts/" + name
        data = (game / dest).read_bytes()
        local = dict(blocks(data))
        for event, src in entries.items():
            retail = dict(blocks(scripts("scripts/" + src)))[event]
            if event not in local or data.count(local[event]) != 1:
                raise ValueError(f"Missing or ambiguous {event!r} in {dest}")
            data = data.replace(local[event], retail)
            for wave in re.findall(rb'"wave"\s+"([^"]+)"', retail, re.I):
                waves.add("sound/" + wave.decode().lower())
        files[dest] = data
    return files, waves


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--effects-only", action="store_true", help="Repair legacy sound events and WAVs")
    mode.add_argument("--scripts-only", action="store_true", help="Stage scenes and manifests without audio")
    mode.add_argument("--medics-only", action="store_true", help="Install only the Group03m model sets")
    mode.add_argument("--concrete-only", action="store_true", help="Install concrete breakable models and material")
    mode.add_argument("--soundscapes-only", action="store_true", help="Install Street War and Citadel ambience")
    args = parser.parse_args()
    archives = args.installation / "steamapps"
    game = args.build_root / "hl2"
    if args.soundscapes_only:
        install(streetwar_soundscapes(game, archives), game, args.backup)
        return
    if args.concrete_only:
        install(concrete_chunks(game, archives), game, args.backup)
        return
    if args.medics_only:
        install(medic_models(archives), game, args.backup)
        return
    effects, effect_waves = repair_effects(game, archives)
    if args.effects_only:
        effects.update(dialogue(game, archives, effect_waves))
        install(effects, game, args.backup)
        return
    files, events, ambient = city_scenes(game, archives)
    # Mine sounds are emitted from code, so scene scanning cannot find them.
    events.update(b"npc_combinemine." + cue for cue in (
        b"hop", b"flipover", b"turnon", b"turnoff", b"openhooks", b"closehooks", b"activeloop",
    ))
    events.update(b"npc_sscanner." + cue for cue in (
        b"gib", b"shoot", b"alert", b"die", b"combat", b"idle", b"pain",
        b"takephoto", b"attackflash", b"flyloop", b"deploymine",
    ))
    events.update(b"npc_combinedropship." + cue for cue in (
        b"rotorloop", b"nearrotorloop", b"fireloop", b"ongroundrotorloop", b"descendingwarningloop",
    ))
    # The checkpoint gate plays these events from model animations, not BSP outputs.
    events.update(b"doors.combinegate_citizen_" + cue for cue in (
        b"unlock1", b"move1", b"stop1", b"stop2",
    ))
    # Additional animation events on the gate, APC, Lamarr and classic zombie.
    events.update({
        b"metal_barrel.impactsoft", b"metalvehicle.impacthard", b"npc_headcrab.footstep",
        b"flesh_bloody.impacthard", b"npc_fastzombie.pain", b"zombie.die",
    })
    events.update(b"headcrabcanister." + cue for cue in (
        b"launchsound", b"incomingsound", b"explosion", b"afterlanding", b"skyboxexplosion", b"open",
    ))
    events.update(b"npc_sniper." + cue for cue in (
        b"firebullet", b"sonicboom", b"reload", b"die",
    ))
    scripts, waves = sound_entries(game, archives, events, ambient)
    files.update(scripts)
    files.update(effects)
    files.update(streetwar_soundscapes(game, archives, args.scripts_only))
    waves.update(effect_waves)
    if not args.scripts_only:
        files.update(medic_models(archives))
        files.update(canister_models(archives))
        files.update(concrete_chunks(game, archives))
        files.update(dialogue(game, archives, waves))
    print(f"Checked {len(events)} sound events and {len(waves)} sound paths")
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
