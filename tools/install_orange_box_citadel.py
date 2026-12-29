"""Install the Orange Box Citadel and Breen finale scenes, sounds and pod settings."""
import argparse
import re
import struct
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read as read_gcf
from install_orange_box_city17 import archive_reader, dialogue, sound_entries, wave_paths
from install_orange_box_prison import blocks, register


def outro_resources(game, archives):
    path = "resource/ClientScheme.res"
    scheme = (game / path).read_bytes()
    engine = open_gcf(archives / "base source engine 2.gcf")
    source = read_gcf(engine, path)
    for name in (b"CreditsOutroLogos", b"CreditsOutroText"):
        pattern = rb'(?im)^[ \t]*"?' + name + rb'"?\s*\{'
        if re.search(pattern, scheme):
            continue
        block = re.search(pattern + rb'\s*"1"\s*\{[^{}]*\}\s*\}', source)
        anchor = re.search(rb'(?im)^[ \t]*"?CreditsText"?\s*\{', scheme)
        if not block or not anchor:
            raise ValueError(f"Missing closing credit font {name!r}")
        font = block.group().replace(b'"HalfLife2"', b'"HalfLife2OB"')
        scheme = scheme[:anchor.start()] + font + b"\r\n" + scheme[anchor.start():]
    files = {path: scheme}
    chapters = "scripts/ChapterBackgrounds.txt"
    if not (game / chapters).exists():
        data = read_gcf(engine, chapters)
        if not data or b"background01" not in data:
            raise ValueError(f"Missing {chapters}")
        files[chapters] = data
    return files


def citadel_cues(game):
    # The pod's door and vehicle sounds are requested by code, not map I/O.
    cues = {b"d3_citadel.pod_open", b"d3_citadel.pod_close", b"prisonerpod.nosound"}
    music = set()
    for name in [f"d3_citadel_{i:02}" for i in range(1, 6)] + ["d3_breen_01"]:
        bsp = (game / "maps" / (name + ".bsp")).read_bytes()
        offset, size = struct.unpack_from("<ii", bsp, 8)
        cues.update(re.findall(rb"\b(?:(?:d3_)?citadel|d3_breen)\.[\w.]+", bsp[offset:offset + size].lower()))
        music.update(re.findall(rb"\bsong[\w.]+", bsp[offset:offset + size].lower()))
    return cues, music


def resources(game, archives):
    _, read = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/")
    pod = "scripts/vehicles/prisoner_pod.txt"
    data = read(pod)
    if not data or b"PrisonerPod.NoSound" not in data:
        raise ValueError(f"Missing or incomplete {pod}")
    requested, music = citadel_cues(game)
    available = {}
    # Only register cues for tracks already mounted by the local game.
    mounted = game.parent / "ob_content"
    script = mounted / "scripts/level_sounds_music.txt"
    if script.is_file():
        for key, block in blocks(script.read_bytes()):
            if key not in music:
                continue
            paths = set(wave_paths(block))
            if paths and all(path.startswith("sound/music/") and ".." not in path.split("/")
                             and any((root / path).is_file() for root in (game, mounted))
                             for path in paths):
                requested.add(key)
                available[key] = block

    for filename in ("level_sounds_citadel.txt", "game_sounds_vehicles.txt"):
        source = read("scripts/" + filename)
        if not source:
            raise FileNotFoundError(filename)
        available.update(blocks(source))

    # The arm emits these from animation events in the model.
    requested.update(key for key in available if key.startswith(b"d3_citadel.podarm_"))

    for filename, prefix in (("game_sounds_world.txt", b"weapondissolve."),
                             ("game_sounds_weapons.txt", b"weapon_megaphyscannon.")):
        source = read("scripts/" + filename)
        if not source:
            raise FileNotFoundError(filename)
        for key, block in blocks(source):
            if key.startswith(prefix):
                requested.add(key)
                available[key] = block

    # Soundscapes use the same prefix but have a separate manifest.
    soundscapes = (game / "scripts/soundscapes_citadel.txt").read_bytes().lower()
    requested.difference_update(re.findall(rb'(?m)^"(d3_citadel\.[\w.]+)"', soundscapes))
    manifest = "scripts/game_sounds_manifest.txt"
    text = (game / manifest).read_bytes()
    output = "game_sounds_citadel_missing.txt"
    for filename in re.findall(rb'(?im)^\s*"(?:precache_file|declare_file)"\s*"scripts/([^"]+)"', text):
        if filename.lower() == output.encode():
            continue
        path = game / "scripts" / filename.decode()
        if not path.is_file():
            path = game.parent / "ob_content/scripts" / filename.decode()
        if path.is_file():
            requested.difference_update(key for key, _ in blocks(path.read_bytes()))

    missing = requested - available.keys()
    if missing:
        raise ValueError(f"Unknown Citadel events {sorted(missing)}")
    sounds = b"\r\n\r\n".join(available[key] for key in sorted(requested)) + b"\r\n"
    return {pod: data, "scripts/" + output: sounds,
            manifest: register(text, b"precache_file", output.encode())}


def choreography(game, archives, scripts_only=False):
    # The release depot includes extra reminder scenes referenced by talker
    # scripts. Some unused map cues (notably al_weak) have no shipped VCD.
    names, read = archive_reader(archives / "half-life 2 content.gcf", "hl2/scenes/")
    paths = {key for key in names if key.startswith("scenes/citadel/") and key.endswith(".vcd")}
    paths.add("scenes/breencast/disruptor.vcd")
    if "scenes/citadel/breenoffice01.vcd" not in paths:
        raise ValueError("Missing Breen office choreography")
    events = set()
    files = {}
    for key in sorted(paths):
        if not re.fullmatch(r"scenes/(citadel|breencast)/[\w-]+\.vcd", key):
            raise ValueError(key)
        data = read(key)
        if not data:
            raise FileNotFoundError(key)
        files[key] = data
        events.update(x.lower() for x in re.findall(
            rb'event\s+speak\s+[^{}]*\{[^{}]*?\bparam\s+"([^"]+)"', data, re.I))
    events.discard(b"null")
    _, scripts = archive_reader(archives / "source 2007 binaries.gcf", "hl2/scripts/")
    rules = "scripts/talker/nags_citadel.txt"
    files[rules] = scripts(rules)
    if not files[rules]:
        raise FileNotFoundError(rules)
    # The office also emits spark, furniture break and shutter sounds at runtime.
    events.update({b"ambient.electrical_random_zap_2", b"wood_furniture.break", b"doors.fullclose18"})
    # The reactor uses the helicopter alarm for citadel_sound_coretakingdamage1.
    events.add(b"npc_attackhelicopter.badlydamagedalert")
    # The final door requests this event on opening and closing.
    events.add(b"doors.move2")
    entries, waves = sound_entries(game, archives, events, set(), "game_sounds_breen_missing.txt")
    files.update(entries)
    if not scripts_only:
        files.update(dialogue(game, archives, waves))
    print(f"Checked {len(paths)} scenes, {len(events)} sound events and {len(waves)} sound paths")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    parser.add_argument("--scripts-only", action="store_true", help="Stage scenes and manifests without audio")
    args = parser.parse_args()
    game = args.build_root / "hl2"
    archives = args.installation / "steamapps"
    install(outro_resources(game, archives), game, args.backup)
    install(resources(game, archives), game, args.backup)
    install(choreography(game, archives, args.scripts_only), game, args.backup)


if __name__ == "__main__":
    main()
