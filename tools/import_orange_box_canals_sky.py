"""Apply the Orange Box half-height sky transforms to the LDR canal sky."""
import argparse
import re
import struct
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read


def add_sky_transforms(output, archive):
    # With HDR off we use the LDR UnlitGeneric materials. Three sides
    # were cropped to the upper half in the 2007 texture pack. The back
    # face is still square and already matches their original texel rows.
    files = {}
    for face in ('ft', 'lf', 'rt', 'bk'):
        stem = 'materials/skybox/sky_day01_05'
        path = stem + face + '.vmt'
        tex = read(archive, stem + face + '.vtf')
        if (output / (stem + face + '.vtf')).read_bytes() != tex:
            raise ValueError(f'Unexpected sky texture for {path}')
        width, height = struct.unpack_from('<HH', tex, 16)
        if width == height:
            continue
        if width != 2 * height:
            raise ValueError(f'Unexpected aspect ratio for {path}')
        data = (output / path).read_bytes()
        if re.search(rb'(?im)^\s*"?\$basetexturetransform\b', data):
            continue
        source = read(archive, stem + '_hdr' + face + '.vmt')
        transform = re.search(rb'(?im)^[ \t]*"\$basetexturetransform"\s*"[^"]+"', source)
        if not transform or b'scale 1 2' not in transform.group():
            raise ValueError(f'Missing Orange Box sky transform for {path}')
        end = data.rindex(b'}')
        files[path] = data[:end] + transform.group() + b'\r\n' + data[end:]
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('backup', type=Path)
    args = parser.parse_args()
    archive = open_gcf(args.installation / 'steamapps/source 2007 shared materials.gcf')
    install(add_sky_transforms(args.output, archive), args.output, args.backup)


if __name__ == '__main__':
    main()
