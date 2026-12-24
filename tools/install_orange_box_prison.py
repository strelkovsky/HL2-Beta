"""Apply Nova Prospekt resources and retail weapon slots to a staged HL2 build."""
import argparse
import re
import struct
from pathlib import Path

from sourcepp import vpkpp
from import_orange_box_boxcar import install, open_gcf, read


def register(text, key, filename):
    path = b"scripts/" + filename
    if re.search(rb'(?im)^\s*"' + key + rb'"\s*"' + re.escape(path) + rb'"', text):
        return text
    before, end, after = text.rpartition(b"}")
    if not end:
        raise ValueError("Unclosed sound manifest")
    return before.rstrip() + b'\r\n\t"' + key + b'" "' + path + b'"\r\n}' + after


def prison_scenes(game, archive, nags):
    paths = {}

    def index(name, _entry):
        if name.lower().startswith("hl2/scenes/") and name.lower().endswith(".vcd"):
            paths[name[4:].lower()] = name

    content = vpkpp.GCF.open(str(archive), index)
    if content is None:
        raise RuntimeError(f"Cannot open archive: {archive}")
    files, events = {}, set()
    sources = [nags]
    for i in range(1, 9):
        bsp = (game / "maps" / f"d2_prison_{i:02d}.bsp").read_bytes()
        offset, length = struct.unpack_from("<ii", bsp, 8)
        entities = bsp[offset:offset + length].replace(b"\\", b"/")
        sources.append(entities)
        events.update(x.lower() for x in re.findall(rb'"([\w-]+\.[\w.-]+|song_[\w-]+)"', entities))
    for entities in sources:
        for value in re.findall(rb'"(scenes/[\w./-]+\.vcd)"', entities, re.I):
            path = Path(value.decode().lower())
            if ".." in path.parts:
                raise ValueError(path)
            if path in files:
                continue
            data = content.read_entry(paths[path.as_posix()])
            if not data:
                raise ValueError(f"Missing scene: {path}")
            files[path] = data
            events.update(name.lower() for name in re.findall(
                rb'event\s+speak\s+[^{}]*\{[^{}]*?\bparam\s+"([^"]+)"', data, re.I))
    if not files:
        raise ValueError("No prison scenes found")
    return files, events


def blocks(data):
    # Source sound entries contain scalar fields and optional rndwave blocks.
    for m in re.finditer(rb'(?m)^"([^"\r\n]+)"[ \t]*(?://[^\r\n]*)?\s*\{(?:[^{}]|\{[^{}]*\})*\}', data):
        yield m[1].lower(), m[0]


def prison_sounds(scripts, retail, events):
    existing = set()
    for file in re.findall(rb'(?im)^[ \t]*"(?:precache_file|declare_file)"\s*"scripts/([^"]+)"', (scripts / 'game_sounds_manifest.txt').read_bytes()):
        if file.lower() == b'game_sounds_prison_missing.txt':
            continue
        path = scripts / file.decode()
        if not path.exists():
            path = retail / file.decode()
        if path.exists():
            existing.update(name for name, _ in blocks(path.read_bytes()))

    events.update((b'ambient.rock_slide3', b'doors.fullclose9', b'song_c17_01_lab',
                   b'alyxemp.charge', b'alyxemp.discharge', b'alyxemp.stop',
                   b'npc_alyx.jumpdown_start', b'npc_alyx.jumpdown_land'))
    events.update(b'npc_combines.' + action + side
                  for action in (b'footstep', b'runfootstep') for side in (b'left', b'right'))
    entries = {}
    for path in sorted(retail.glob('*.txt')):
        for name, block in blocks(path.read_bytes()):
            # Pod and door sounds are also emitted by model animation events.
            effect = name.startswith((b'novaprospekt.pod_', b'novaprospekt.combinedoor_'))
            if (effect or name in events) and name not in existing:
                entries.setdefault(name, block)
    if not (retail / 'level_sounds_novaprospekt.txt').is_file():
        raise FileNotFoundError(retail / 'level_sounds_novaprospekt.txt')
    return b'\r\n\r\n'.join(entries.values()) + b'\r\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path, help="Orange Box installation directory")
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    archives = args.installation / "steamapps"
    archive = open_gcf(archives / "base source engine 2.gcf")
    content = archives / "half-life 2 content.gcf"
    scripts = args.build_root / "hl2" / "scripts"
    updates = {}
    # Keep the ammo definitions, animations and HUD fields used by this engine.
    for name in ("ar2", "bugbait", "rpg", "shotgun", "frag", "physcannon"):
        path = scripts / f"weapon_{name}.txt"
        retail = read(archive, "scripts/" + path.name)
        data = path.read_bytes()
        fields = [b"bucket", b"bucket_position"]
        if name in ("ar2", "bugbait"):
            fields.extend((b"viewmodel", b"playermodel"))
        for field in fields:
            pattern = re.compile(rb'(^[ \t]*"' + field + rb'"\s*")([^"]*)"', re.M | re.I)
            match = pattern.search(retail)
            if not match or len(pattern.findall(data)) != 1:
                raise ValueError(f"Missing or ambiguous {field} in {path}")
            data = pattern.sub(lambda m: m[1] + match[2] + b'"', data)
        updates[path] = data

    # Keep the existing ammo index for old saves and use the retail NPC sounds.
    alyx = read(archive, "scripts/weapon_alyxgun.txt")
    alyx, count = re.subn(rb'("primary_ammo"\s*)"AlyxGun"', rb'\1"MediumRound"', alyx, flags=re.I)
    if count != 1:
        raise ValueError("Unexpected Alyx gun ammo definition")
    updates[scripts / "weapon_alyxgun.txt"] = alyx
    # The last teleport loads d3_c17_01, which uses the Street War soundscapes.
    manifest = scripts / "soundscapes_manifest.txt"
    data = manifest.read_bytes()
    for chapter in ("prison", "streetwar"):
        filename = f"soundscapes_{chapter}.txt"
        updates[scripts / filename] = read(archive, "scripts/" + filename)
        data = register(data, b"file", filename.encode())
    updates[manifest] = data
    game = scripts.parent
    nags = scripts / "talker" / "nags_prison.txt"
    updates[nags] = read(archive, "scripts/talker/nags_prison.txt")
    scenes, events = prison_scenes(game, content, updates[nags])
    supplemental = scripts / "game_sounds_prison_missing.txt"
    updates[supplemental] = prison_sounds(scripts, args.build_root / "ob_content" / "scripts", events)
    manifest = scripts / "game_sounds_manifest.txt"
    updates[manifest] = register(manifest.read_bytes(), b"precache_file", supplemental.name.encode())
    files = {path.relative_to(game): data for path, data in updates.items()}
    files.update(scenes)
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
