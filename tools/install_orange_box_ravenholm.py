"""Install the Orange Box Ravenholm soundscapes, scene and missing sound events."""
import argparse
import re
import struct
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read
from install_orange_box_prison import blocks, register


def map_events(game, scene):
    events = {b"coast.crane_carsallready", b"coast.crane_magnet_hum"}
    for suffix in ("01", "01a", "02", "02a", "03", "04", "05"):
        bsp = (game / "maps" / f"d1_town_{suffix}.bsp").read_bytes()
        offset, length = struct.unpack_from("<ii", bsp, 8)
        entities = bsp[offset:offset + length].replace(b"\\", b"/")
        events.update(x.lower() for x in re.findall(rb'"([a-z][\w-]*\.[\w.-]+|song_[\w-]+)"', entities, re.I))
        for value in set(re.findall(rb'"(scenes/[\w./-]+\.vcd)"', entities, re.I)):
            path = Path(value.decode().lower())
            if ".." in path.parts:
                raise ValueError(path)
            data = scene if path == Path("scenes/npc/citizen/busy02.vcd") else (game / path).read_bytes()
            events.update(x.lower() for x in re.findall(
                rb'event\s+speak\s+[^{}]*\{[^{}]*?\bparam\s+"([^"]+)"', data, re.I))
    return events


def missing_sounds(scripts, retail, manifest, events):
    existing = set()
    for name in re.findall(rb'(?im)^[ \t]*"(?:precache_file|declare_file)"\s*"scripts/([^"]+)"', manifest):
        if name.lower() == b"game_sounds_ravenholm_missing.txt":
            continue
        path = scripts / name.decode()
        if not path.exists():
            path = retail / name.decode()
        if path.is_file():
            existing.update(key for key, _ in blocks(path.read_bytes()))

    sounds = {}
    for path in sorted(retail.glob("*.txt")):
        for name, block in blocks(path.read_bytes()):
            if name in events and name not in existing:
                sounds.setdefault(name, block)
    if not (retail / "level_sounds_coast.txt").is_file():
        raise FileNotFoundError(retail / "level_sounds_coast.txt")
    return b"\r\n\r\n".join(sounds.values()) + b"\r\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    game = args.build_root / "hl2"
    scripts = game / "scripts"
    retail = args.build_root / "ob_content" / "scripts"
    archives = args.installation / "steamapps"
    base = open_gcf(archives / "base source engine 2.gcf")
    content = open_gcf(archives / "half-life 2 content.gcf")
    scene = Path("scenes/npc/citizen/busy02.vcd")
    files = {scene: read(content, scene.as_posix())}
    manifest = (scripts / "soundscapes_manifest.txt").read_bytes()
    for chapter in ("town", "coast"):
        name = f"soundscapes_{chapter}.txt"
        data = read(base, "scripts/" + name)
        # d1_town_01a still names an obsolete corridor soundscape. Reuse
        # the retail wood interior placed next to it in that same corridor.
        if chapter == "town" and b'"d1_town_indoor_corridor"' not in data.lower():
            data += (b'\r\n"d1_town_indoor_corridor"\r\n{\r\n'
                     b'    "playsoundscape" { "name" "d1_town.WoodBuilding" "volume" "1.0" }\r\n}\r\n')
        files[Path("scripts") / name] = data
        manifest = register(manifest, b"file", name.encode())
    files[Path("scripts/soundscapes_manifest.txt")] = manifest

    manifest = (scripts / "game_sounds_manifest.txt").read_bytes()
    name = "game_sounds_ravenholm_missing.txt"
    files[Path("scripts") / name] = missing_sounds(scripts, retail, manifest, map_events(game, files[scene]))
    files[Path("scripts/game_sounds_manifest.txt")] = register(manifest, b"precache_file", name.encode())

    # The beta rule matches unrelated speech concepts and repeatedly requests
    # a missing WAV, interrupting Grigori's authored dialogue.
    rules = Path("scripts/talker/response_rules.txt")
    data = (game / rules).read_bytes()
    data = re.sub(rb'(?im)^response offer_help wav "sound/vo/monk/monk_moveon.wav"[ \t]*\r?\n', b"", data)
    data = re.sub(rb'(?im)^rule "offer_help"\s*\{\s*criteria "PlayerWounded" "NPCAlive" "NPCAlert" "IsMonk"\s*response "offer_help"\s*\}\s*\r?\n', b"", data)
    files[rules] = data
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
