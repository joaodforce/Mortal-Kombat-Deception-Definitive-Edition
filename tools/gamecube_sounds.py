"""gamecube_sounds.py <folder with the disc's sndsgc files> <out folder>
Writes <name>.bank for each of the GameCube's sound banks: everything the bank plays, still in the console's own ADPCM.
The layout is that of tools/sounds.py, with the numbers each wave is unpacked by before the waves themselves."""
import glob, os, struct, sys
os.makedirs(sys.argv[2], exist_ok=True)
for msg in sorted(glob.glob(os.path.join(sys.argv[1], '*.msg'))):
    b = open(msg, 'rb').read(); d = open(msg[:-4] + '.mbg', 'rb').read(); kept, = struct.unpack_from('>I', b, 8)
    version, _, nw, ns, ni, _ = struct.unpack_from('>2I4H', d); _, _, sounds, commands, ids = struct.unpack_from('>5I', d, 16)
    assert version == 11
    data, by, W, S, C, number = b'', [], [], [], [], {}
    for i in range(nw):         # number, place, size, header, its size, kept in memory?, stereo?, then the other side's
        e = struct.unpack_from('>12I', b, 0x4C + 48 * i); number[e[0]] = i; sides = []; k = []
        for at, size, head in [e[1:4]] + [e[8:11]] * bool(e[6]):
            h = struct.unpack_from('>8I16h2H', b, head); at += kept if e[5] else 0
            assert h[:2] == (1, 0) and h[3] == 0 and b[at] == h[25]         # none of them goes round
            if e[6] and not e[5]:       # streamed from the disc: 8 KB of one side, 8 KB of the other
                assert e[8] - e[1] == 0x2000
                sides.append(b''.join(b[at + o * 2:at + o * 2 + min(0x2000, size - o)] for o in range(0, size, 0x2000)))
            else: sides.append(b[at:at + size])
            k += h[8:24]
        size = (max(map(len, sides)) + 7) // 8 * 8
        W.append(struct.pack('<4I', h[2], len(sides), len(data), size)); by.append(struct.pack('<32h', *(k * 2)[:32]))
        data += b''.join(s + bytes(size - len(s)) for s in sides)
    at = 0
    for i in range(ns):
        n = struct.unpack_from('>4I', d, sounds + 16 * i)[2]; S.append(struct.pack('<2I', at, n))
        for j in range(at, at + n):
            c = struct.unpack_from('>2i2Bh3i5fi', d, commands + 48 * j)
            C.append(struct.pack('<8i2hi', number[c[0]] if c[2] == 1 else c[0], *c[2:7], *(max(-1, round(x * 1000)) for x in c[8:10]),
                                 min(16383, round(c[10] * 16383)), max(-32768, min(32767, round(c[11] * 8192))), round(c[12] * 4096)))
        at += n
    table = struct.unpack_from('>%dh' % ni, d, ids) + (0,) * (ni & 1)
    with open(os.path.join(sys.argv[2], os.path.basename(msg)[:-4] + '.bank'), 'wb') as f:
        f.write(struct.pack('<4s4I', b'BNKG', nw, ns, len(C), ni) + b''.join(W + S + C) + struct.pack('<%dh' % len(table), *table) + b''.join(by) + data)
