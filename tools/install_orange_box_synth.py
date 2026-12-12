"""Install the Orange Box Crab Synth and its matching materials in the base game."""
import argparse
from pathlib import Path, PurePosixPath
import shutil

from sourcepp import vpkpp


def load_synth(archives):
    files = {}
    # The 2007 depot overrides older shared materials in the same installation.
    for filename in ("source materials.gcf", "source 2007 shared materials.gcf",
                     "source 2007 shared models.gcf"):
        names = []
        archive = vpkpp.GCF.open(str(archives / filename), lambda n, entry: names.append(n))
        if not archive:
            raise RuntimeError(f"Cannot open {filename}")
        for name in names:
            path = PurePosixPath(name.replace("\\", "/").lower())
            model = (path.parent == PurePosixPath("hl2/models")
                     and path.name.startswith("synth.") and path.suffix in (".mdl", ".ani", ".vtx", ".vvd"))
            material = (path.parent == PurePosixPath("hl2/materials/models/synth")
                        and path.suffix in (".vmt", ".vtf"))
            if model or material:
                data = archive.read_entry(name)
                if not data:
                    raise RuntimeError(f"Cannot read {name} in {filename}")
                files[path.relative_to("hl2")] = data

    mdl = files[PurePosixPath("models/synth.mdl")]
    if mdl[:8] != b"IDST\x30\0\0\0" or not files.get(PurePosixPath("models/synth.ani")):
        raise ValueError("Expected the Orange Box v48 Synth and external animations")
    for suffix, offset in (("vvd", 8), ("dx80.vtx", 16), ("dx90.vtx", 16), ("sw.vtx", 16)):
        data = files[PurePosixPath("models/synth." + suffix)]
        if data[offset:offset + 4] != mdl[8:12]:
            raise ValueError(f"Synth checksum mismatch in {suffix}")
    if not any(path.suffix == ".vmt" for path in files):
        raise ValueError("Synth materials not found")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("backup", type=Path)
    args = parser.parse_args()
    files = load_synth(args.installation / "steamapps")
    changes = []
    for path, data in files.items():
        dest = args.game / path
        if dest.exists():
            if dest.read_bytes() == data:
                continue
            backup = args.backup / path
            backup.parent.mkdir(parents=True, exist_ok=True)
            if backup.exists():
                raise FileExistsError(f"Use a new backup directory for {path}")
            shutil.copy2(dest, backup)
        changes.append((dest, data))
    for dest, data in changes:
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    for path, data in files.items():
        if (args.game / path).read_bytes() != data:
            raise RuntimeError(f"Verification failed for {path}")
    print(f"Installed {len(changes)} files, verified {len(files)} against Orange Box")


if __name__ == "__main__":
    main()
