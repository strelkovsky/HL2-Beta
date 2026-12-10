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
