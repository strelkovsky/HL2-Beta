"""Create a minimal BSP 19 with deterministic, uncompressed embedded ZIP entries."""
import io
import struct
import sys
import zipfile
from pathlib import Path

archive = io.BytesIO()
with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_STORED) as z:
    for name, data in (("a.txt", b"abcdefghij"), ("b.txt", b"01234567"),
                       ("lines.txt", b"one\ntail"), ("empty.txt", b"")):
        z.writestr(name, data)
header = bytearray(8 + 64 * 16 + 4)
struct.pack_into("<4sI", header, 0, b"VBSP", 19)
struct.pack_into("<ii", header, 8 + 40 * 16, len(header), len(archive.getvalue()))
Path(sys.argv[1]).write_bytes(header + archive.getvalue())

Path(sys.argv[1]).with_name("loose.txt").write_bytes(b"loose")

packages = Path(sys.argv[1]).with_name("packages")
packages.mkdir(exist_ok=True)
for i in range(2):
    with zipfile.ZipFile(packages / f"zip{i}.zip", "w", compression=zipfile.ZIP_STORED) as z:
        z.writestr("priority.txt", f"archive{i}".encode())
        z.writestr("loose_priority.txt", b"archive override")
        z.writestr(f"only{i}.txt", f"entry{i}".encode())
(packages / "loose_priority.txt").write_bytes(b"directory")

for dirname, filenames in (("find_a", ("first.txt", "second.txt")),
                           ("find_b", ("one.txt", "two.txt", "three.txt"))):
    folder = Path(sys.argv[1]).with_name(dirname)
    folder.mkdir(exist_ok=True)
    for filename in filenames:
        (folder / filename).write_bytes(b"fixture")

for dirname, shared, unique in (("dup_primary", "shared.dem", "primary.dem"),
                                 ("dup_secondary", "SHARED.dem", "secondary.dem")):
    folder = Path(sys.argv[1]).with_name(dirname)
    folder.mkdir(exist_ok=True)
    (folder / shared).write_bytes(dirname.encode())
    (folder / unique).write_bytes(dirname.encode())
    (folder / "nested").mkdir(exist_ok=True)
    (folder / "same.cfg").write_bytes(dirname.encode())
    (folder / "nested" / "nested.cfg").write_bytes(dirname.encode())
