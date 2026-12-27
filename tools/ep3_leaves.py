from struct import unpack_from

def legacy_leaves(leaves, version, indices, lighting):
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
    return out
