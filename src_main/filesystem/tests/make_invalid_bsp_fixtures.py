"""Generate malformed stored ZIP archives in minimal BSPs for filesystem tests."""
import io
import struct
import sys
import zipfile
from pathlib import Path

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
def archive(compression=zipfile.ZIP_STORED, long_name=False):
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w', compression=compression) as z:
        z.writestr('a.txt', b'abcdefghij')
        if long_name: z.writestr('b' * 1024, b'extra')
    return bytearray(data.getvalue())
def bsp(name, data):
    header = bytearray(8 + 64 * 16 + 4)
    struct.pack_into('<4sI', header, 0, b'VBSP', 19)
    struct.pack_into('<ii', header, 8 + 40 * 16, len(header), len(data))
    (out / (name + '.bsp')).write_bytes(header + data)

bsp('compressed', archive(zipfile.ZIP_DEFLATED))
bsp('long_name', archive(long_name=True))
bsp('missing_eocd', b'X' * 48)
a = archive(); pos = a.find(b'PK\x01\x02'); a[pos] = 0; bsp('central_signature', a)
a = archive(); a[0] = 0; bsp('local_signature', a)
a = archive(); struct.pack_into('<H', a, 28, 65535); bsp('local_overrun', a)
a = archive(); pos = a.find(b'PK\x01\x02'); struct.pack_into('<II', a, pos + 20, 0x7ffffffe, 0x7ffffffe); bsp('data_overrun', a)
a = archive(); pos = a.rfind(b'PK\x05\x06'); struct.pack_into('<I', a, pos + 16, 0xffffffff); bsp('directory_overrun', a)
(out / 'short_header.bsp').write_bytes(b'VBSP\x13\0\0\0')
