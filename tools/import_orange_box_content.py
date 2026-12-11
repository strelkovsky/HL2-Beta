#!/usr/bin/env python3
"""Import resource fallbacks from an existing Orange Box install.

Requires the Python package sourcepp. Archives are read-only; existing output
files are never replaced. Episode Two has priority over Episode One and HL2.
"""
import argparse
import re
from pathlib import Path, PurePosixPath
from sourcepp import vpkpp

ARCHIVES = (
    'episode two materials.gcf', 'episode two content.gcf',
    'half-life 2 episode two english.gcf',
    'episodic 2007 shared.gcf', 'episode 1 shared.gcf',
    'source 2007 shared materials.gcf', 'source 2007 shared models.gcf',
    'source materials.gcf', 'source models.gcf', 'half-life 2 content.gcf',
    'source 2007 binaries.gcf', 'source 2007 shared sounds.gcf', 'source sounds.gcf',
)
EXTENSIONS = {
    'models': {'.mdl', '.vtx', '.vvd', '.phy', '.ani'},
    'materials': {'.vmt', '.vtf'}, 'sound': {'.wav', '.mp3'}, 'scripts': {'.txt'},
    'particles': {'.pcf', '.txt'},
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path, help='Orange Box installation directory')
    parser.add_argument('output', type=Path, help='fallback content directory')
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=True)
    total = 0
    for archive_name in ARCHIVES:
        archive_path = args.installation / 'steamapps' / archive_name
        if not archive_path.is_file():
            raise SystemExit(f'Missing archive: {archive_path}')
        entries = []
        archive = vpkpp.GCF.open(str(archive_path), lambda name, entry: entries.append(name))
        if archive is None:
            raise SystemExit(f'Cannot open archive: {archive_path}')
        written = 0
        for name in entries:
            path = PurePosixPath(name.replace('\\', '/').lower())
            if path.is_absolute() or '..' in path.parts:
                raise ValueError(f'Unsafe archive path: {name}')
            if len(path.parts) < 3:
                continue
            if path.parts[0] not in ('hl2', 'episodic', 'ep2') or path.parts[1] not in EXTENSIONS or path.suffix not in EXTENSIONS[path.parts[1]]:
                continue
            if path.parts[1] == 'particles' and path.suffix == '.txt' and path.name != 'particles_manifest.txt':
                continue
            if path.parts[1] == 'scripts' and not path.name.startswith(('game_sounds', 'npc_sounds', 'level_sounds', 'level_voices')):
                continue
            # Keep each game's original manifest as well as the priority copy,
            # so a future particle runtime can load the correct game hierarchy.
            if path.parts[1] == 'particles' and path.name == 'particles_manifest.txt':
                game_manifest = root / 'particles' / f'orange_box_{path.parts[0]}_manifest.txt'
                if not game_manifest.exists():
                    data = archive.read_entry(name)
                    if data is None:
                        raise RuntimeError(f'Cannot read {name} from {archive_name}')
                    game_manifest.parent.mkdir(parents=True, exist_ok=True)
                    with game_manifest.open('xb') as f:
                        f.write(data)
                    written += 1
            destination = root.joinpath(*path.parts[1:])
            if destination.exists():
                continue
            data = archive.read_entry(name)
            if data is None:
                raise RuntimeError(f'Cannot read {name} from {archive_name}')
            destination.parent.mkdir(parents=True, exist_ok=True)
            with destination.open('xb') as f:
                f.write(data)
            written += 1
        total += written
        print(f'{archive_name}: {written} files', flush=True)
    # The original stalker pod searches only models/props_combine, while its
    # stalker_sheet material is distributed in models/stalker.
    source = root / 'materials/models/stalker/stalker_sheet.vmt'
    alias = root / 'materials/models/props_combine/stalker_sheet.vmt'
    if source.is_file() and not alias.exists():
        alias.parent.mkdir(parents=True, exist_ok=True)
        with alias.open('xb') as f:
            f.write(source.read_bytes())
    # The beta ceiling-turret script refers to a renamed Orange Box wave.
    sound = root / 'sound/npc/turret_wall/turret_loop1.wav'
    sound_alias = root / 'sound/npc/turret_floor/move_loop1.wav'
    if sound.is_file() and not sound_alias.exists():
        sound_alias.parent.mkdir(parents=True, exist_ok=True)
        with sound_alias.open('xb') as f:
            f.write(sound.read_bytes())
    # Register only definitions actually needed by the tested maps. This keeps
    # the existing beta manifest authoritative for duplicate sound names.
    sound_sets = (
        ('ep1', (
            ('level_sounds_streetwar.txt', 'streetwar.fire_tiny_loop'),
            ('level_sounds_streetwar.txt', 'streetwar.fire_small_loop'),
            ('npc_sounds_headcrab.txt', 'NPC_Headcrab.Footstep'),
        )),
        ('hl2_trainstation', (
            ('level_sounds_trainyard.txt', 'combine.sheild_loop'),
            ('level_sounds_trainyard.txt', 'd1_trainstation.sinkdrips'),
            ('level_sounds_trainyard.txt', 'd1_trainstation.cryingloop'),
        )),
    )
    for tag, sources in sound_sets:
        definitions = root / f'scripts/orange_box_{tag}_missing_sounds.txt'
        extra = root / f'scripts/orange_box_{tag}_sounds_manifest.txt'
        if not definitions.exists():
            blocks = []
            for filename, name in sources:
                source_file = root / 'scripts' / filename
                text = source_file.read_text(encoding='latin-1')
                match = re.search(r'(?im)^\s*"' + re.escape(name) + r'"\s*\{', text)
                if not match:
                    raise RuntimeError(f'Missing sound definition {name} in {source_file}')
                start = match.start()
                depth = 1
                end = match.end()
                while depth and end < len(text):
                    if text[end] == '{': depth += 1
                    elif text[end] == '}': depth -= 1
                    end += 1
                if depth:
                    raise RuntimeError(f'Unterminated sound definition {name}')
                blocks.append(text[start:end].strip())
            with definitions.open('x', encoding='latin-1', newline='\n') as f:
                f.write('\n\n'.join(blocks) + '\n')
        if not extra.exists():
            with extra.open('x', encoding='ascii', newline='\n') as f:
                f.write('game_sounds_manifest\n{\n  "precache_file" "scripts/' + definitions.name + '"\n}\n')
    print(f'Imported {total} files into {root}', flush=True)


if __name__ == '__main__':
    main()
