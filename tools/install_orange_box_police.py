"""Install the matched 2007 police animation groups from the Orange Box import."""
import argparse
from pathlib import Path
import shutil
import struct


def labels(data):
    count, offset = struct.unpack_from('<ii', data, 188)
    if data[:4] != b'IDST' or count < 1 or offset < 0 or offset + 212 * count > len(data):
        raise ValueError('Invalid police sequence table')
    result = []
    for pos in range(offset, offset + 212 * count, 212):
        start = pos + struct.unpack_from('<i', data, pos + 4)[0]
        if not 0 <= start < len(data):
            raise ValueError('Invalid sequence label')
        result.append(data[start:data.index(b'\0', start)].lower())
    return result


def install(build, backup):
    src = build / 'ob_content/models'
    dst = build / 'hl2/models'
    if (src / 'police.mdl').read_bytes() != (dst / 'police.mdl').read_bytes():
        raise ValueError('Expected the Orange Box base Police.mdl')
    changes = []
    for group in ('police_animations', 'police_ss'):
        mdl = group + '.mdl'
        new = (src / mdl).read_bytes()
        old = (dst / mdl).read_bytes()
        if struct.unpack_from('<i', new, 4)[0] != 48:
            raise ValueError(f'Expected MDL 48 for {group}')
        previous, current = labels(old), labels(new)
        if current != previous and current != [b'local_reference'] + previous:
            raise ValueError(f'Unexpected sequence order in {group}')
        for name in (group + '.ani', mdl):
            if not (src / name).stat().st_size:
                raise ValueError(f'Empty file {name}')
            if (src / name).read_bytes() != (dst / name).read_bytes():
                changes.append(name)
        print(group, len(current), 'sequences')
    if not changes:
        print('Both animation groups match the import.')
        return
    if not backup:
        raise SystemExit('Differences: ' + ', '.join(changes))
    backup.mkdir(parents=True, exist_ok=False)
    for name in changes:
        shutil.copy2(dst / name, backup / name)
    try:
        for name in changes:
            shutil.copyfile(src / name, dst / name)
            if (dst / name).read_bytes() != (src / name).read_bytes():
                raise OSError(f'Copy verification failed for {name}')
    except BaseException:
        for name in changes:
            shutil.copy2(backup / name, dst / name)
        raise
    print(f'Updated {len(changes)} files. Originals in {backup}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('--backup', type=Path, help='Install with a new backup directory, otherwise verify only')
    args = parser.parse_args()
    install(args.build, args.backup)
