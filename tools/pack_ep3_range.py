from pathlib import Path
from struct import unpack_from, pack_into
import sys
from ep3_leaves import legacy_leaves

# Produce the same leaf layout as the HL2 retail maps. The generated
# range uses neither displacements nor static props. Keep absolute offsets
# in the game lump intact by appending the new leaf array at the end.
path = Path(sys.argv[1])
data = bytearray(path.read_bytes())
def lump(i):
    offset, size, version, compressed = unpack_from('<4I',data,8+16*i)
    if compressed or offset+size > len(data):
        raise ValueError(f'Unsupported lump {i}')
    return data[offset:offset+size], version
if path.stem != 'ep3_range' or unpack_from('<4sI',data) != (b'VBSP',20):
    raise ValueError('Expected SDK-built ep3_range.bsp')
leaves, version = lump(10)
indices, _ = lump(52)
lighting, _ = lump(56)
out = legacy_leaves(leaves, version, indices, lighting)
for i in (51,52,55,56):
    pack_into('<4I',data,8+16*i,0,0,0,0)
data.extend(bytes((-len(data))%4))
pack_into('<4I',data,8+16*10,len(data),len(out),0,0)
pack_into('<I',data,4,19)
Path(sys.argv[2]).write_bytes(data+out)
