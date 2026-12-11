#!/usr/bin/env python3
"""Import model and material fallbacks from an existing Orange Box install.

Requires the Python package sourcepp. Archives are read-only; existing output
files are never replaced. Episode Two has priority over Episode One and HL2.
"""
import argparse
from pathlib import Path, PurePosixPath
from sourcepp import vpkpp

ARCHIVES = (
    'episode two materials.gcf', 'episode two content.gcf',
    'episodic 2007 shared.gcf', 'episode 1 shared.gcf',
    'source 2007 shared materials.gcf', 'source 2007 shared models.gcf',
    'source materials.gcf', 'source models.gcf', 'half-life 2 content.gcf',
)
EXTENSIONS = {'.mdl', '.vtx', '.vvd', '.phy', '.ani', '.vmt', '.vtf'}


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
            if path.parts[0] not in ('hl2', 'episodic', 'ep2') or path.parts[1] not in ('models', 'materials') or path.suffix not in EXTENSIONS:
                continue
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
    print(f'Imported {total} files into {root}', flush=True)


if __name__ == '__main__':
    main()
