"""Install the Orange Box Citadel mechanism cues and prisoner pod settings."""
import argparse
import re
import struct
from pathlib import Path

from import_orange_box_boxcar import install
from install_orange_box_city17 import archive_reader, wave_paths
from install_orange_box_prison import blocks, register


def citadel_cues(game):
    # The pod's door and vehicle sounds are requested by code, not map I/O.
    cues = {b"d3_citadel.pod_open", b"d3_citadel.pod_close", b"prisonerpod.nosound"}
    music = set()
    for name in [f"d3_citadel_{i:02}" for i in range(1, 6)] + ["d3_breen_01"]:
        bsp = (game / "maps" / (name + ".bsp")).read_bytes()
        offset, size = struct.unpack_from("<ii", bsp, 8)
        cues.update(re.findall(rb"\b(?:d3_)?citadel\.[\w.]+", bsp[offset:offset + size].lower()))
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    game = args.build_root / "hl2"
    install(resources(game, args.installation / "steamapps"), game, args.backup)


if __name__ == "__main__":
    main()
