from pathlib import Path
from struct import unpack_from, pack_into
import sys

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
if version != 1 or len(leaves)%32 or len(indices)*8 != len(leaves) or len(lighting)%28:
    raise ValueError('Expected 32-byte leaves and indexed ambient cubes')
out = bytearray()
for i in range(len(indices)//4):
    count,first = unpack_from('<HH',indices,i*4)
    if (first+count)*28 > len(lighting) and count:
        raise ValueError('Ambient cube index out of bounds')
    cube = bytes(24)
    if count:
        # Keep the sample nearest to the center of the leaf.
        def dist(k):
            return sum((c-128)**2 for c in lighting[28*k+24:28*k+27])
        offset = 28*min(range(first,first+count),key=dist)
        cube = lighting[offset:offset+24]
    out.extend(leaves[i*32:i*32+30]+cube+bytes(2))
for i in (51,52,55,56):
    pack_into('<4I',data,8+16*i,0,0,0,0)
data.extend(bytes((-len(data))%4))
pack_into('<4I',data,8+16*10,len(data),len(out),0,0)
pack_into('<I',data,4,19)
Path(sys.argv[2]).write_bytes(data+out)
