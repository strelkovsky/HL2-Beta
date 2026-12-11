"""Install the retail boxcar choreography and its Russian voice lines.

Requires sourcepp and a locally owned Orange Box installation. Existing files
that differ are copied to the requested backup directory before replacement.
"""
import argparse
from pathlib import Path, PurePosixPath
from sourcepp import vpkpp

SCENES = ('boxcar_becareful', 'boxcar_go_nag01', 'boxcar_go_nag02',
          'boxcar_go_nag03', 'boxcar_go_nag04', 'boxcar_lethimhelp',
          'boxcar_scene', 'boxcar_scene_jolt', 'boxcar_vortstop')
VOICES = ('boxcar_becareful', 'boxcar_becareful_b', 'boxcar_becareful_c',
          'boxcar_go_nag01', 'boxcar_go_nag02', 'boxcar_go_nag03',
          'boxcar_go_nag04', 'boxcar_jolt', 'boxcar_lethimhelp',
          'boxcar_lookout', 'boxcar_lookout_b', 'boxcar_lookout_d',
          'boxcar_sirens', 'boxcar_sirens_b', 'boxcar_sirens_c',
          'boxcar_vortstop', 'vort_reckoning')


def install(archive_path, names, output, backup):
    archive = vpkpp.GCF.open(str(archive_path))
    if archive is None:
        raise RuntimeError(f'Cannot open archive: {archive_path}')
    for name in names:
        path = PurePosixPath(name)
        if path.parts[0] != 'hl2' or '..' in path.parts:
            raise ValueError(f'Invalid archive path: {name}')
        data = archive.read_entry(name)
        if data is None:
            raise RuntimeError(f'Missing {name} in {archive_path}')
        relative = Path(*path.parts[1:])
        dest = output / relative
        if dest.exists() and dest.read_bytes() == data:
            continue
        if dest.exists():
            previous = backup / relative
            previous.parent.mkdir(parents=True, exist_ok=True)
            if not previous.exists():
                previous.write_bytes(dest.read_bytes())
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        print(f'Installed {relative}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('backup', type=Path)
    args = parser.parse_args()
    steamapps = args.installation / 'steamapps'
    install(steamapps / 'half-life 2 content.gcf',
            [f'hl2/scenes/canals/{name}.vcd' for name in SCENES],
            args.output, args.backup)
    install(steamapps / 'half-life 2_russian.gcf',
            [f'hl2/sound/vo/canals/{name}.wav' for name in VOICES],
            args.output, args.backup)


if __name__ == '__main__':
    main()
