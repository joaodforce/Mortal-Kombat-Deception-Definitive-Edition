#!/usr/bin/env python3
"""Takes Test Your Might, Test Your Sight and fifteen stages from your own Deadly Alliance disc (USA, PlayStation 2), for the main menu's
minigames and the arena choice; and two outfits each for Raiden, Scorpion, Sub-Zero, Li Mei, Kenshi and Bo' Rai Cho.
   deadly_alliance.py <disc image, .iso>
Writes data/tymight.ssf and data/tysight.ssf (the rooms, what stands in them, the crowd's and the fighters' animations) and
data/sound/tymight.bank and tysight.bank; and for each stage data/da_*.ssf and data/sound/da_*.bank. Deadly Alliance keeps its files as Deception does, a version earlier; this brings them up to date.
Nothing else in the game needs that disc."""
import hashlib, math, os, struct, sys
import deadly_outfits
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
LEFT_OUT = {0x11F, 0x110}                    # extras that Deception has no reader for
def chunks(b, inside=0):
    out, o, first = b'', 0, True
    while o + 12 <= len(b):
        kind, size, _ = struct.unpack_from('<3I', b, o); x = b[o + 12:o + 12 + size]; o += 12 + size
        if kind in LEFT_OUT: continue
        if kind in HOLDS: x = chunks(x, kind)
        elif kind == 1 and first and inside == 0x10: x += bytes(8)              # counts of lights and cameras
        elif kind == 1 and first and inside == 0xF: x = x[:16] + x[28:]         # a shape's own ambient, specular and diffuse
        elif kind == 0x120 and len(x) > 24 and x[4:8] == b'\4\0\0\0': x = x[:20] + chunks(x[20:-4]) + x[-4:]       # a second layer, such as the shadows on a floor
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

# ---- stages: each becomes a file like those of Deception's arenas, with a script that has only tables in it. What moves there is in src/stages.c ----
class Program:                                      # the numbers in Deadly Alliance's program
    def __init__(self, b): self.b = b
    def u(self, at, n=1): return struct.unpack_from('<%dI' % n, self.b, at - 0xFFF00)
    def f(self, at, n=1): return struct.unpack_from('<%df' % n, self.b, at - 0xFFF00)
TABLE = 0x3E2BD0                                    # its list of stages, 25 words each
TURNS = {0x13CE70: 0, 0x13CDB0: 3.1415927}          # lamps that follow the camera: what their angle is counted from
FIXED = {0x254990: 5.497787, 0x2548E0: 5.497787}    # and one that hangs on Lung Hai's sky
# row: in that list; sounds: (bank, number) in MSLASSET.MS2, as src/stages.c numbers them; air: pictures of what is in the air, from the stage or from those all share; morphs: what gives some parts of the scenery another shape; statues: what can be broken, its number and place; books: its own flip books; None: not shown there
STAGES = [
    dict(file='da_cruins.ssf', row=2, sounds=[(92, 0), (92, 1), (92, 2), (10, 0)], models=['BACKGROUND', 'GHOST_1', 'GHOST_2', 'GHOST_3'], air={'HAIL': 0x76}, morphs=[(2, 0x35FE30), (5, 0x35FE50)]),
    dict(file='da_canvastraining.ssf', row=1, sounds=[(88, 0), (88, 1), (88, 2)], models=['BACKGROUND', 'SKY'], morphs=[(24, 0x3C1830), (64, 0x3C1470)], flames=1,
         fog=(145, 135, 115, 255, 1, -30, 1)),
    dict(file='da_shangentrance.ssf', row=12, sounds=[(86, 0), (86, 1), (86, 2), (16, 0), (16, 1)], models=['BACKGROUND', 'SKY'], flames=1, flashes=7, pictures=['SOUL', 'SOUL_TAIL'], fog=(0, 25.5, 25.5, 255, 1, 1, 1)),
    dict(file='da_shang_palace.ssf', row=13, sounds=[(91, 0), (91, 1), (91, 2), (17, 1), (17, 2)], models=['BACKGROUND', None], flames=1, pictures=['SOUL', 'SOUL_TAIL'], morphs=[(9, 0x35FDE0)],
         back=(105, 112, 153, 255), fog=(104.55, 112.2, 153, 255, 1, 0.2, 1)),
    dict(file='da_losttomb.ssf', row=9, sounds=[(87, 0), (87, 1), (87, 2), (15, 0), (15, 1)], models=['BACKGROUND', None], flames=1, pictures=['SHARDS'], air={'DUST': 0x73, 'SMOKE': 0x82},
         statues=[(61, -6, -6), (71, 6, -6), (81, -6, 6), (91, 6, 6)]),
    dict(file='da_ship.ssf', row=23, sounds=[(91, 0), (91, 1), (91, 2), (18, 4), (18, 0), (18, 1), (18, 2), (18, 3)], models=['SKY', 'WATER', 'BACKGROUND'], pictures=['SPRAY'], air={'DROP': 0x77, 'SPLASH': 0x79},
         morphs=[(4, 0x3C1A80)], sky_far=2000.0, fog=(81.6, 40.8, 25.5, 255, 1, -8, 1)),
    dict(file='da_acidbath.ssf', row=0, sounds=[(85, 0), (85, 1), (85, 2), (3, 0), (3, 1), (3, 2), (3, 5), (3, 6), (3, 7)], models=['BACKGROUND'], pictures=['ACID', 'SPLAT'], air={'FIZZ': 0x7B}, flames=1, fog=(117.3, 48.45, 22.95, 255, 1, 65, 1)),
    dict(file='da_icepalace.ssf', row=6, sounds=[(93, 0), (93, 1), (93, 2), (6, 0), (6, 1)], models=['BACKGROUND', 'SKY'], pictures=[None, None, 'ICE'], air={'SNOW': 0x7F, 'MELT': 0x80, 'SMOKE': 0x82}, sky_far=800.0,
         fog=(153, 153, 229.5, 255, 0.1, 0, 1), statues=[(61, 3.42, -6.4), (62, 7.07, 0.34), (63, 2.02, -1.4), (64, 3.27, 7.02), (65, -5.24, 6.11), (66, -6.45, -1.54)]),
    dict(file='da_lavashrine.ssf', row=14, sounds=[(95, 0), (95, 1), (95, 2), *((13, i) for i in (0, 5, 6, 7, 10, 11, 15, 16, 17))], models=['BACKGROUND', None], pictures=['ROCK', 'BURST', 'BLOB'], air={'SMOKE': 0x82}, books=['CRACKS'],
         morphs=[(6, 0x369EF0), (4, 0x369DD0), (4, 0x369E00), (12, 0x369E30), (8, 0x369EA0), (17, 0x369F30), (17, 0x369FC0)], back=(190, 100, 12, 255), fog=(63.75, 30.6, 20.4, 255, 1, -100, 1)),
    dict(file='da_dragonfly.ssf', row=3, sounds=[(86, 0), (86, 1), (86, 2), (4, 1), (4, 0)], books=['FIRE', 'FUMES'], pictures=[None, 'CLOUD'], sky_far=2100.0, back=(179, 145, 105, 255), fog=(178.5, 145.35, 104.55, 255, 1, 150, 1),
         models=['BACKGROUND', *('MOUNTAIN_%d' % i for i in range(3, 10)), 'TORCH_0', 'TORCH_1', None, 'BIRD', 'SMOKE_0', 'SMOKE_1', 'WINGS', 'SKY'], morphs=[(4, 0x35F290)]),
    dict(file='da_drum_arena.ssf', row=4, sounds=[(86, 0), (86, 1), (86, 2), (5, 0)], pictures=[None, None, *('FLARE_%d' % i for i in range(7)), 'SAND'], air={'PUFF': 0x73}, fog=(255, 229.5, 178.5, 255, 0.1, -46, 1),
         models=['BACKGROUND', 'PEASANT_0', 'PEASANT_1', 'DRUMMER', 'TARP_0', 'TARP_1', 'HILL_0', 'HILL_1', 'BANNER_0', 'BANNER_1', None], morphs=[(25, 0x35F870), (24, 0x35F940), (10, 0x35FA10), (11, 0x35FA70)]),
    dict(file='da_sb_center.ssf', row=11, sounds=[(90, 0), (90, 1), (90, 2), (14, 0)], models=['OUTSIDE', 'BACKGROUND', 'SKY', 'ROWER'], pictures=[None, 'FOAM', 'WATERFALL'], air={'DROP': 0x77, 'SPLASH': 0x79}, flames=1, sky_far=2000.0,
         morphs=[(25, 0x3C12D0), (24, 0x3C13A0), (64, 0x3C1470), (5, 0x3C1680)]),
    dict(file='da_temple.ssf', row=15, sounds=[(90, 0), (90, 1), (90, 2), (5, 0)], pictures=['FLARE_%d' % i for i in range(7)], sky_far=700.0, fog=(107.1, 109.65, 109.65, 255, 1, 25, 1),
         models=['BACKGROUND', 'TORNADO', 'TORNADO_FOOT', 'SKY', 'SAND_0', 'SAND_1', 'SAND_2', 'SAND_3', 'FACE', 'DEVIL_LOW', 'DEVIL_TOP'],
         morphs=[(12, 0x35F740), (7, 0x35E100), (3, 0x35E090), (1, 0x35E0B0), (3, 0x35E0C0), (1, 0x35E0E0), (1, 0x35E0F0)]),
    dict(file='da_molochlair.ssf', row=24, sounds=[(96, 0), (96, 2), (96, 1), (15, 0)], models=['BACKGROUND'], pictures=['SHARDS', 'BONES'], air={'DUST': 0x73}, flames=1, back=(104, 94, 79, 255), fog=(43.35, 35.7, 28.05, 255, 1, -35, 1),
         statues=[(61, 4, -4, 1, 3.76), (62, -4, -4, 1, 3.76), (63, -4, 4, 1, 3.76), (64, 4, 4, 1, 3.76)]),
    dict(file='da_portal.ssf', row=10, sounds=[(85, 0), (85, 1), (85, 2), (19, 1), (19, 8), (19, 9)], models=['BACKGROUND', 'BOLT', 'WOOD'], books=['LIGHTNING'], pictures=['VAPOR', 'SCRAPS', 'EMBER'])]
for stage in STAGES: stage['from'] = stage['file'][3:]

class Script:                                       # Deception's compiled scripts: tables whose columns have kinds
    RAW, TEXT, TABLE = 1, 4, 0x85
    def __init__(self): self.defs, self.names, self.text, self.schemas, self.data, self.shapes = [], b'', b'\0' * 4, b'\0' * 4, [], {}
    def string(self, s): at = len(self.text); self.text += s.encode() + b'\0'; return at + 1
    def table(self, name, kinds, rows):             # -> its number, from 1 up
        kinds = bytes(kinds)
        if kinds not in self.shapes: self.shapes[kinds] = len(self.schemas); self.schemas += bytes(3) + bytes([len(kinds)]) + kinds; self.schemas += bytes(-len(self.schemas) % 4)
        self.data.append(len(self.defs) + 1)        # the word before a table is its number
        self.defs.append((len(self.names) + 1, self.shapes[kinds], len(self.data), len(rows))); self.names += name.encode() + b'\0'
        for row in rows:
            assert len(row) == len(kinds)
            self.data += [struct.unpack('<I', struct.pack('<f', x))[0] if isinstance(x, float) else x & 0xFFFFFFFF for x in row]
        return len(self.defs)
    def bytes(self):
        fill = lambda b: b + bytes(-len(b) % 4)
        names, text, schemas = fill(self.names), fill(self.text), fill(self.schemas)
        return (struct.pack('<8I', 0, 0, len(names), len(text), len(schemas), len(self.defs), len(self.defs), 4 * len(self.data))
                + b''.join(struct.pack('<4I', *t) for t in self.defs) + names + text + schemas + struct.pack('<%dI' % len(self.data), *self.data))

def arena(stage, parts, program, flames, art):      # -> the two sections of a stage's file
    row = TABLE + 100 * stage['row']; number, items = members(parts[0][1])
    title = stage['file'][:-4].upper(); models, flat, books = iter(stage['models']), iter(stage.get('pictures', ())), iter(stage.get('books', ())); out = []; edge = None; textures = pictures = 0
    for kind, x in items:
        if kind == 9: n, = struct.unpack_from('<I', x); edge = [struct.unpack_from('<3f', x, 4 + 12 * i)[::2] for i in range(n)]
        elif kind == 4:
            name = next(models)
            if name: out.append((4, name, x[:8] + chunks(x[8:])))
        elif kind == 1: out.append((1, next(books), x))
        elif kind == 2:
            name = next(flat)
            if name: out.append((2, name, picture(x)))
        elif kind == 3: out.append((3, 'TEXTURE_%d' % textures, picture(x))); textures += 1
    for name, i in stage.get('air', {}).items(): assert flames[i][0] == 2; out.append((2, name, picture(flames[i][1])))
    if stage.get('flames'):                         # the first of the flip books that all of Deadly Alliance's stages share
        count, first, _ = struct.unpack('<3I', flames[0][1]); assert flames[0][0] == 1
        shared = [x for kind, x in flames if kind == 3][first:first + count]; assert len(shared) == count
        out.append((1, 'FLAMES', struct.pack('<3I', count, textures, 0)))
        out += [(3, 'FLAME_%d' % i, picture(x)) for i, x in enumerate(shared)]
    if edge is None: r, = program.f(row + 64); edge = [(r * math.cos(i * math.pi / 16), r * math.sin(i * math.pi / 16)) for i in range(32)]
    wide = max(abs(v) for p in edge for v in p) + 2; high = 8.0
    quad = lambda *corners: struct.pack('<I12f', 4, *(v for c in corners for v in c))
    # three corners stand for a pillar: the middle's top and foot, and its foot's edge. Numbers from 61 on can be broken
    statues = [struct.pack('<3I9f', 1, number, 3, x, high, z, x, 0, z, x + wide, 0, z) for number, x, z, wide, high in ((*s, 0.63, 2.42)[:5] if len(s) == 3 else s for s in stage.get('statues', ()))]
    walls = b''.join(quad((c, 0, d), (c, high, d), (a, high, b), (a, 0, b)) for (a, b), (c, d) in zip(edge, edge[1:] + edge[:1]))
    out.append((6, title + '_COLLISION', struct.pack('<3I', 2 + len(statues), 1, 1) + quad((-wide, 0, wide), (wide, 0, wide), (wide, 0, -wide), (-wide, 0, -wide)) + struct.pack('<2I', len(edge), 0x1F) + walls + b''.join(statues)))

    for x in (x for part in parts[1:] if part[1][:4] == b' CES' for kind, x in members(part[1])[1] if kind == 5 and x): out.append((5, 'MOVES_' + x[4:24].split(b'\0')[0].decode().split('.')[0].upper(), animation(x)))      # how its people and things move
    out.sort(key=lambda member: member[0] == 3)     # the pictures in one row, as an animation counts them
    s = Script(); RAW, TEXT, REF = s.RAW, s.TEXT, s.TABLE
    def lamps(name, at):
        found = []
        while at and program.u(at)[0]:
            p, = program.u(at); at += 4; kind, turns, flags = program.u(p, 3); color = program.f(p + 12, 4); angles = list(program.f(p + 28, 3))
            if kind == 2: color = (*color[:3], program.f(p + 40)[0])      # a lamp's reach and where it is, one number more than fits
            if turns in TURNS: angles[1] += TURNS[turns]
            angles[1] = FIXED.get(turns, angles[1])
            found.append(s.table('%s_%d' % (name, len(found)), [RAW] * 10, [(kind, int(turns in TURNS), flags, *color, *angles)]))
        return s.table(name, [REF], [(n,) for n in (found[:3] + [0] * 4)[:4]]) if found else 0
    for i, (n, at) in enumerate(stage.get('morphs', ())): s.table('morph_%d' % i, [RAW] * 2, [program.u(at + 8 * k, 2) for k in range(n + 1)])        # one more: where the last one ends
    for i in range(stage.get('flashes', 0)):
        at, = program.u(0x36A3F0 + 4 * i); rows = [program.u(at, 2)]
        while rows[-1][0] != 0xFFFFFFFF: at += 8; rows.append(program.u(at, 2))
        s.table('flash_%d' % i, [RAW] * 2, rows)
    scenery, players = lamps('scenery_lamps', program.u(row + 36)[0]), lamps('player_lamps', program.u(row + 40)[0])
    near, far = program.f(row + 12, 2); shadow = program.f(row + 48, 4)
    # the sides are that game's (its GameCube program has them in p_game_loop); how far apart, 1.2 there, is as in Deception's arenas
    level = (0.0, 0, 0, -1.5, 0.0, 0.0, 0.0, 1.5707964, 0.0, 1.5, 0.0, 0.0, 0.0, 4.712389, 0.0, 0.0, 0.0, 0.0, scenery, scenery, players, *shadow, 0, 0.0)
    levels = s.table('levels', [RAW] * 18 + [REF] * 3 + [RAW] * 6, [level, (0,) * 27])
    fog = tuple(float(v) for v in stage.get('fog', (0, 0, 0, 255, 1, 100, 0)))
    tune = 0x7DA0000                                # src/stages.c plays these
    s.table('arena', [TEXT] + [RAW] * 28 + [TEXT] + [RAW] * 5 + [TEXT] + [RAW] * 2 + [TEXT, REF] + [RAW] * 2 + [REF],
        [(s.string(title), near, far, *fog[:6], int(fog[6]), *(float(v) for v in stage.get('back') or program.u(row + 84, 4)), -1, -1, -1, 79, tune, tune, -1, tune + 1, tune + 2,
          0, 0, 0, 0, 0, program.u(row + 44)[0] & 1, s.string(title + '_COLLISION'), 0.5, 0.5, 0.5, 0.5, 0, s.string('SKY') if 'SKY' in stage['models'] else 0, stage.get('sky_far', far), 0, 0, 0, 0, 0, levels)])
    return (1, section(number, out, 256)), (2, s.bytes())

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    iso = Iso(sys.argv[1])
    program = iso.read(*iso.find('SLUS_204.23'))
    if hashlib.sha1(program).hexdigest() != ELF: stop('that is not the USA PS2 disc (SLUS-20423)')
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
    flames = members(file('gameart.ssf')[0][1])[1]
    for stage in STAGES: write(stage['file'], *arena(stage, file(stage['from']), Program(program), flames, art))
    write('outfits.ssf', *deadly_outfits.convert(sys.modules[__name__], file, Program(program)))
    os.makedirs(R + 'data/sound', exist_ok=True); assets = iso.read(*iso.find('SNDSPS2/MSLASSET.MS2'))
    for name, wanted in (('tymight', [(98, i) for i in range(52)] + [(1, 40), (1, 41), (66, 201)]), ('tysight', [(99, i) for i in range(14)] + [(1, 45), (1, 46), (1, 47), (1, 48), (66, 201)]),
                         ('lightning', [(77, i) for i in range(1, 5)]), *((stage['file'][:-4], stage['sounds']) for stage in STAGES)):
        open(R + f'data/sound/{name}.bank', 'wb').write(sounds(assets, wanted))
    print('Deadly Alliance: Test Your Might, Test Your Sight, fifteen stages and twelve outfits are in')

if __name__ == '__main__': main()
