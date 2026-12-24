"""Restore the Orange Box Black Mesa East choreography and sound definitions."""
import argparse
import re
import struct
from pathlib import Path

from sourcepp import vpkpp
from import_orange_box_boxcar import install, open_gcf, read
from install_orange_box_prison import blocks, register


def chapter_data(game, archive, nags):
    return collect_scenes(game, archive, ("d1_eli_01", "d1_eli_02"), [nags])


def collect_scenes(game, archive, maps, extra_sources=()):
    names = {}

    def index(name, _entry):
        if name.lower().startswith("hl2/scenes/"):
            names[name[4:].lower()] = name[4:]

    content = vpkpp.GCF.open(str(archive), index)
    if content is None:
        raise RuntimeError(f"Cannot open archive: {archive}")
    files, events = {}, set()
    sources = list(extra_sources)
    for name in maps:
        bsp = (game / "maps" / (name + ".bsp")).read_bytes()
        offset, size = struct.unpack_from("<ii", bsp, 8)
        entities = bsp[offset:offset + size].replace(b"\\", b"/")
        sources.append(entities)
    for entities in sources:
        events.update(x.lower() for x in re.findall(rb'"([\w-]+\.[\w.-]+)"', entities))
        paths = re.findall(rb'"(scenes/[\w./-]+\.vcd)"', entities, re.I)
        for value in paths:
            path = Path(value.decode().lower())
            if ".." in path.parts:
                raise ValueError(path)
            if path in files:
                continue
            data = read(content, names[path.as_posix()])
            files[path] = data
            events.update(x.lower() for x in re.findall(
                rb'event\s+speak\s+[^{}]*\{[^{}]*?\bparam\s+"([^"]+)"', data, re.I))
    if not files:
        raise ValueError(f"No scenes found for {maps}")
    return files, events


ELI_PREFIXES = (b"eli_lab.", b"npc_dog.", b"npc_eli.", b"npc_mossman.", b"npc_alyx.")


def sound_entries(scripts, retail, manifest, events, filename, prefixes=ELI_PREFIXES):
    existing = set()
    for name in re.findall(rb'(?im)^[ \t]*"(?:precache_file|declare_file)"\s*"scripts/([^"]+)"', manifest):
        if name.decode().lower() == filename:
            continue
        path = scripts / name.decode()
        if not path.is_file():
            path = retail / name.decode()
        if path.is_file():
            existing.update(key for key, _ in blocks(path.read_bytes()))

    # Model events (footsteps, work at the ladder, Dog's servos) are
    # not present in the BSP or the scene speech tracks.
    sounds = {}
    for path in sorted(retail.glob("*.txt")):
        for key, block in blocks(path.read_bytes()):
            if (key in events or key.startswith(prefixes)) and key not in existing:
                sounds.setdefault(key, block)
    required = b"npc_dog." if prefixes == ELI_PREFIXES else prefixes[0]
    if not any(key.startswith(required) for key in existing.union(sounds)):
        raise ValueError(f"Missing sound definitions for {required!r}")
    return b"\r\n\r\n".join(sounds.values()) + b"\r\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    archives = args.installation / "steamapps"
    base = open_gcf(archives / "base source engine 2.gcf")
    game = args.build_root / "hl2"
    rules = Path("scripts/talker/nags_eli_lab.txt")
    nags = read(base, rules.as_posix())
    files, events = chapter_data(game, archives / "half-life 2 content.gcf", nags)
    files[rules] = nags
    scripts = game / "scripts"
    retail = args.build_root / "ob_content" / "scripts"
    manifest = (scripts / "game_sounds_manifest.txt").read_bytes()
    name = "game_sounds_eli_missing.txt"
    files[Path("scripts") / name] = sound_entries(scripts, retail, manifest, events, name)
    files[Path("scripts/game_sounds_manifest.txt")] = register(manifest, b"precache_file", name.encode())

    name = "soundscapes_elab.txt"
    files[Path("scripts") / name] = read(base, "scripts/" + name)
    manifest = (scripts / "soundscapes_manifest.txt").read_bytes()
    files[Path("scripts/soundscapes_manifest.txt")] = register(manifest, b"file", name.encode())
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
