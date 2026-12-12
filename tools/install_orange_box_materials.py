#!/usr/bin/env python3
"""Verify or deploy the 2007 material layers from an installed Orange Box."""
import argparse
import hashlib
import json
import os
from collections import Counter
from pathlib import Path, PurePosixPath
import shutil
import tempfile

from sourcepp import vpkpp


# Later archives override earlier ones. Neither EP2 launcher mounts episodic.
BASE = ('source materials', 'source 2007 shared materials')
EP1 = ('episode 1 shared', 'episodic 2007 shared')
EP2 = EP1 + ('episode two materials',)
PROFILES = {'hl2': BASE, 'episodic': EP1, 'ep2': EP2, 'episode_compat': EP2}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def index(installation, depots):
    layers = {}
    for depot in dict.fromkeys(depots):
        path = installation / 'steamapps' / (depot + '.gcf')
        names = []
        archive = vpkpp.GCF.open(str(path), lambda name, entry: names.append(name))
        if archive is None:
            raise RuntimeError(f'Cannot open {path}')
        layer = {}
        for name in names:
            key = PurePosixPath(name.replace('\\', '/').lower())
            if key.suffix not in ('.vmt', '.vtf') or key.parts[1:2] != ('materials',):
                continue
            if key.is_absolute() or '..' in key.parts or ':' in str(key):
                raise ValueError(name)
            relative = PurePosixPath(*key.parts[1:])
            if relative in layer:
                raise ValueError(f'Duplicate path in {depot}: {name}')
            layer[relative] = (archive, name)
        if not layer:
            raise RuntimeError(f'Empty material layer: {path}')
        layers[depot] = layer
    return layers


def publish(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
        try:
            f.write(data)
        except BaseException:
            f.close()
            temp.unlink(missing_ok=True)
            raise
    try:
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def install(installation, build, backup):
    games = [g for g in PROFILES if (build / g).is_dir()]
    if 'hl2' not in games:
        raise ValueError('Expected a build containing hl2')
    layers = index(installation, (d for game in games for d in PROFILES[game]))
    if backup:
        backup.mkdir(parents=True, exist_ok=False)
    changes = []
    try:
        for game in games:
            files = {}
            for depot in PROFILES[game]:
                files.update(layers[depot])
            counts = Counter()
            for key, (archive, name) in files.items():
                dest = build / game / key
                if not dest.resolve().is_relative_to(build):
                    raise ValueError(f'Unexpected target outside build: {dest}')
                data = archive.read_entry(name)
                if not data:
                    raise RuntimeError(f'Cannot read {name}')
                original = dest.read_bytes() if dest.exists() else None
                if data == original:
                    counts['match'] += 1
                    continue
                counts['new' if original is None else 'changed'] += 1
                rel = dest.relative_to(build)
                changes.append((str(rel), digest(data), digest(original) if original is not None else None))
                if not backup:
                    continue
                if original is not None:
                    saved = backup / rel
                    saved.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(dest, saved)
                    if saved.read_bytes() != original:
                        raise RuntimeError(f'Backup verification failed: {dest}')
                publish(dest, data)
                if dest.read_bytes() != data:
                    raise RuntimeError(f'Verification failed: {dest}')
            print(game, len(files), dict(counts), flush=True)
    finally:
        if backup:
            (backup / 'changes.json').write_text(json.dumps(changes, indent=2), encoding='utf8')
    return len(changes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('build', type=Path)
    parser.add_argument('--install-with-backup', type=Path, metavar='NEW_DIRECTORY',
                        help='Apply changes and save replaced files. Default: verify only.')
    args = parser.parse_args()
    count = install(args.installation, args.build.resolve(), args.install_with_backup)
    if not args.install_with_backup and count:
        raise SystemExit(f'{count} differences, no changes written')


if __name__ == '__main__':
    main()
