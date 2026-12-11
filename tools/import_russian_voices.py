"""Import Russian HL2 voice lines from a locally owned Orange Box GCF."""
import argparse
from pathlib import Path, PurePosixPath
from sourcepp import vpkpp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    archive_path = args.installation / 'steamapps' / 'half-life 2_russian.gcf'
    names = []
    archive = vpkpp.GCF.open(str(archive_path), lambda name, entry: names.append(name))
    if archive is None:
        raise SystemExit(f'Cannot open archive: {archive_path}')
    root = args.output.resolve()
    imported = 0
    for name in names:
        path = PurePosixPath(name.replace('\\', '/').lower())
        if path.is_absolute() or '..' in path.parts:
            raise ValueError(f'Unsafe archive path: {name}')
        if len(path.parts) < 4 or path.parts[:3] != ('hl2', 'sound', 'vo') or path.suffix not in ('.wav', '.mp3'):
            continue
        destination = root.joinpath(*path.parts[1:])
        if destination.exists():
            continue
        data = archive.read_entry(name)
        if data is None:
            raise RuntimeError(f'Cannot read {name} from {archive_path}')
        destination.parent.mkdir(parents=True, exist_ok=True)
        with destination.open('xb') as f:
            f.write(data)
        imported += 1
    print(f'Imported {imported} Russian voice files into {root}')


if __name__ == '__main__':
    main()
