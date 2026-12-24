#!/usr/bin/env python3
"""Takes Test Your Might and Test Your Sight from your own Deadly Alliance disc (USA, PlayStation 2), for the lines of those names
in the main menu.
   deadly_alliance.py <disc image, .iso>
Writes data/tymight.ssf and data/tysight.ssf (the rooms, what stands in them, the crowd's and the fighters' animations) and
data/sound/tymight.bank and tysight.bank. Deadly Alliance keeps its files as Deception does, a version earlier; this brings them up to date.
Nothing else in the game needs that disc."""
import hashlib, os, struct, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/'
ELF = '4c8dbcf6523d4f8ab6f0c169c174143b91866e7d'
OLD, NEW = 0x0800FFFF, 0x1803FFFF                   # RenderWare's version stamps
def stop(text): sys.exit('Deadly Alliance: ' + text)

class Iso:
    def __init__(self, file):
        self.f = open(file, 'rb'); self.f.seek(16 * 2048); d = self.f.read(2048)
        if d[1:6] != b'CD001': stop('the image is not a plain .iso')
        self.root = struct.unpack_from('<I4xI', d, 156 + 2)
    def find(self, name):
        at = self.root
        for part in name.split('/'):
            d = self.read(at[0] * 2048, at[1]); i = 0; at = None
            while i < len(d):
                if d[i] == 0: i = (i // 2048 + 1) * 2048; continue
                if d[i + 33:i + 33 + d[i + 32]].split(b';')[0].decode('latin1') == part: at = struct.unpack_from('<I4xI', d, i + 2); break
                i += d[i]
            if at is None: stop(f'{name} is not on the disc: is it the USA PS2 disc?')
        return at[0] * 2048, at[1]
    def read(self, start, size): self.f.seek(start); return self.f.read(size)

# ---- files of sections: 24 bytes and 12 for each member there, 28 and 16 with names here ----
def members(b):
    if b[:4] != b' CES': stop('a file is not as expected')
    h = struct.unpack_from('<6I', b)
    return h[3], [(t, b[a:a + n]) for t, a, n in (struct.unpack_from('<3I', b, 24 + 12 * i) for i in range(h[4]))]
def section(number, items, align):
    names, places, at = b'', b'', 28 + 16 * len(items) + sum(len(n) + 1 for _, n, _ in items); body = b''
    for kind, name, x in items:
        pad = -at % (align if kind <= 3 else 16); body += bytes(pad); at += pad
        places += struct.pack('<4I', kind, at if x else 0, len(x), len(names)); names += name.encode() + b'\0'; body += x; at += len(x)
    return struct.pack('<4s6I', b' CES', 4, 0, number, len(items), len(names), at) + places + names + body

HOLDS = {3, 6, 7, 8, 0xE, 0xF, 0x10, 0x14, 0x1A}    # chunks made of chunks
LEFT_OUT = {0x11F, 0x120, 0x110}                    # extras that Deception has no reader for
def chunks(b, inside=0):
    out, o, first = b'', 0, True
    while o + 12 <= len(b):
        kind, size, _ = struct.unpack_from('<3I', b, o); x = b[o + 12:o + 12 + size]; o += 12 + size
        if kind in LEFT_OUT: continue
        if kind in HOLDS: x = chunks(x, kind)
        elif kind == 1 and first and inside == 0x10: x += bytes(8)              # counts of lights and cameras
        elif kind == 1 and first and inside == 0xF: x = x[:16] + x[28:]         # a shape's own ambient, specular and diffuse
        elif kind == 0x116: x = x.replace(struct.pack('<I', OLD), struct.pack('<I', NEW), 1)
        first = False
        out += struct.pack('<3I', kind, len(x), NEW) + x
    return out
def picture(x): return x[:240].replace(struct.pack('<I', OLD), struct.pack('<I', NEW)) + x[240:]
def animation(x):
    n, = struct.unpack_from('<I', x, 28)
    if x[:4] != b'MKA1': stop('an animation is not as expected')
    tracks = b''.join(struct.pack('<3I', f, bone, at + 16) for f, bone, at in (struct.unpack_from('<3I', x, 44 + 12 * i) for i in range(n)))
    return b'MKA\3' + x[4:32] + bytes(16) + x[32:44] + tracks + x[44 + 12 * n:]

# ---- sounds, as in tools/sounds.py ----
def sounds(b, wanted):
    count, = struct.unpack_from('<I', b, 4); T = {}
    for i in range(count): t = struct.unpack_from('<3I', b, 24 + 12 * i); T.setdefault(t[0], t)
    W, S, C, ids, data, number = [], [], [], [], b'', {}
    for bank, cue in wanted:
        _, at, size = T[bank]; d = b[at:at + size]
        ver, _, nw, ns, ni, _, waves, _, lists, commands, table = struct.unpack_from('<2I4H5I', d)
        assert ver == 6
        many = [struct.unpack_from('<I', d, lists + 8 * i)[0] for i in range(ns)]     # commands of each sound, one sound after the other
        which = struct.unpack_from('<%dH' % ni, d, table)[cue] if cue < ni else 0
        if which == 0: ids.append(0); continue
        n = many[which - 1]; first = sum(many[:which - 1]); S.append(struct.pack('<2I', len(C), n)); ids.append(len(S))
        for k in range(first, first + n):
            name, kind, flags, repeat, delay, length, target, _, volume, pan, pitch, _ = struct.unpack_from('<ibBh4i2h2i', d, commands + 36 * k)
            if kind == 1:
                key = name & 0xFFFFFFFF
                if key not in number:
                    _, o, whole = T[key]; _, _, ch, rate, size = struct.unpack_from('<5I', b, o); body = b[o + 20:o + 20 + ch * size]
                    assert whole == 20 + ch * size
                    if ch == 2: body = b''.join(body[i:i + 16] for side in (0, 16) for i in range(side, len(body), 32))     # 16 bytes of one side, 16 of the other
                    number[key] = len(W); W.append(struct.pack('<4I', rate, ch, len(data), size)); data += body
                name = number[key]
            C.append(struct.pack('<8i2hi', name, kind, flags, repeat, target, 0, delay, length, volume, pan, pitch))
    return struct.pack('<4s4I', b'BANK', len(W), len(S), len(C), len(ids)) + b''.join(W + S + C) + struct.pack('<%dH' % len(ids), *ids) + bytes(2 * len(ids) & 2) + data

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    iso = Iso(sys.argv[1])
    if hashlib.sha1(iso.read(*iso.find('SLUS_204.23'))).hexdigest() != ELF: stop('that is not the USA PS2 disc (SLUS-20423)')
    pak, _ = iso.find('MKDA.PAK'); count, at, text = struct.unpack_from('<3I', iso.read(pak, 20), 8)
    index = iso.read(pak + at, 12 * count + text); names = {}
    for i in range(count):
        n, start, size = struct.unpack_from('<3I', index, 12 * i); n += 12 * count
        names[index[n:index.index(b'\0', n)].decode().split('\\')[-1].lower()] = pak + start, size
    file = lambda name: members(iso.read(*names[name]))[1]

    def art(number, items, keep):                   # the pictures not kept are Deadly Alliance's own letters, bars and frames: Deception's are shown instead
        out = []
        for i, (kind, x) in enumerate(items):
            name = {1: 'ANIMATED', 2: 'PICTURE', 3: 'TEXTURE', 4: 'MODEL'}[kind] + '_%d' % i
            if kind == 2 and i not in keep: x = b''
            out.append((kind, name, picture(x) if kind in (2, 3) and x else x[:8] + chunks(x[8:]) if kind == 4 else x))
        return section(number, out, 256)
    def write(name, *inside):
        at, places, body = 2048, b'', b''
        for kind, x in inside: places += struct.pack('<4I', kind, at, len(x), 0); x += bytes(-len(x) % 2048); body += x; at += len(x)
        head = struct.pack('<4s6I', b' CES', 4, 0, 0, len(inside), 0, at) + places
        open(R + 'data/' + name, 'wb').write(head + bytes(2048 - len(head)) + body)
    def keep(clips, kind, x):
        if kind == 5 and x: clips.setdefault(x[4:24].split(b'\0')[0].decode().split('.')[0].upper(), animation(x))
    def movements(number, clips): return section(number, [(5, n, clips[n]) for n in sorted(clips)], 16)

    room = file('tymight.ssf'); clips = {}
    for kind, x in members(room[5][1])[1]: keep(clips, kind, x)
    for name in sorted(names):                      # each fighter has some of the 33; together they have them all
        if not name.endswith('.ssf') or name == 'tymight.ssf' or iso.read(names[name][0], 4) != b' CES': continue
        parts = file(name)
        if len(parts) < 15 or parts[14][1][:4] != b' CES': continue
        found = members(parts[14][1])[1]
        if len(found) == 15 and b'TYM_' in found[0][1][:32]:
            for kind, x in found: keep(clips, kind, x)
    if len(clips) != 36: stop(f'{len(clips)} animations found, not 36')
    number, items = members(room[0][1])
    write('tymight.ssf', (1, art(number, items, (19, 20))), (3, movements(879, clips)))

    sight = file('tysight.ssf'); clips = {}
    for kind, x in members(sight[7][1])[1]: keep(clips, kind, x)
    if len(clips) != 26: stop(f'{len(clips)} animations found for Test Your Sight, not 26')
    number, items = members(sight[0][1])
    write('tysight.ssf', (1, art(number, items, ())), (3, movements(880, clips)))

    # each has a bank of its own, taken whole; then what the announcer says of it, and the koins, from the banks of the announcer and of fights
    os.makedirs(R + 'data/sound', exist_ok=True); assets = iso.read(*iso.find('SNDSPS2/MSLASSET.MS2'))
    for name, wanted in (('tymight', [(98, i) for i in range(52)] + [(1, 40), (1, 41), (66, 201)]), ('tysight', [(99, i) for i in range(14)] + [(1, 45), (1, 46), (1, 47), (1, 48), (66, 201)])):
        open(R + f'data/sound/{name}.bank', 'wb').write(sounds(assets, wanted))
    print('Deadly Alliance: Test Your Might and Test Your Sight are in')

if __name__ == '__main__': main()
