#!/usr/bin/env python3
"""Takes Motor Kombat, the kart racing, from your own Armageddon disc (USA, PlayStation 2).
   armageddon.py <disc image, .iso>
Writes data/motor_*.ssf, a file for each track in the shape of Deception's arenas, and data/motor.ssf with the karts, their drivers and
the numbers they drive by. Armageddon keeps its models and pictures as Deception does; its scripts are a version newer.
Nothing else in the game needs that disc."""
import hashlib, math, os, struct, sys
from deadly_alliance import Iso, R, Script, section
INDEX = '558b9af6168f591f740ddea07c07fcab691bf365'      # of the list of files on it
TRACKS = ['volcano', 'desert', 'jungle', 'linkuei', 'motortown']
TELLS = (*range(0x0E, 0x26), 0x28)      # fire at somebody or lunge at him, slow down, steer hard to the left or right, swerve, aim beside the way, take that way, take another way, film the end of the race so
def stop(text): sys.exit('Armageddon: ' + text)

def members(b):                                     # -> their kind, name and content
    if b[:4] != b' CES': stop('a file is not as expected')
    count, text = struct.unpack_from('<2I', b, 16); names = 28 + 16 * count
    return struct.unpack_from('<I', b, 12)[0], [(kind & 0x3FFFFFFF, b[names + n:b.index(b'\0', names + n)].decode() if n < text else '', b[at:at + size])
                                                for kind, at, size, n in (struct.unpack_from('<4I', b, 28 + 16 * i) for i in range(count))]
OWN = {'desert': (51, {0: 11, 3: 12, 4: 14, 5: 15}), 'jungle': (44, {0: 10, 1: 11, 2: 12, 11: 14}), 'motortown': (30, {0: 11, 2: 12}), 'linkuei': (50, {6: 12, 7: 13, 8: 14, 9: 15, 10: 51})}      # which table has a track's own numbers, and which the places: POSTS_ in src/motor.h
class Tables:                                       # a script's tables by name
    def __init__(self, b):
        places, code, names, text, kinds, _, tables, cells = struct.unpack_from('<8I', b); at = 32
        def records(n, at):
            at += 4 * n; out = []
            for _ in range(n): r = struct.unpack_from('<5I', b, at); at += 20; out.append((r, struct.unpack_from('<%dI' % r[4], b, at))); at += 4 * r[4]
            return out, at
        self.does, at = records(places, at); self.all, at = records(tables, at)
        self.names, self.text, self.kinds = b[at:at + names], b[at + names:at + names + text], b[at + names + text:at + names + text + kinds]
        self.cells = b[at + names + text + kinds:at + names + text + kinds + cells]
        self.code = b[at + names + text + kinds + cells:]
        self.number = {self.names[r[0] - 1:self.names.index(b'\0', r[0] - 1)].decode(): i for i, (r, _) in enumerate(self.all)}
    def told(self):                                 # what is said at each gate: which of the three ways, the gate from 0, the function's number, and up to five numbers
        out = []
        def says(which, *of):
            (_, first, size, _, _), _ = self.does[which]; at, end = 4 * first, 4 * first + size
            while at < end:
                does, count = struct.unpack_from('<2I', self.code, at); count &= 0xFFFF
                if not does: break
                if does == 0x13: says(struct.unpack_from('<I', self.code, at + 8)[0] - 1, *of)      # what several gates have in common
                if does >> 24 == 8 and does & 0xFF in TELLS: out.append([*of, does & 0xFF] + (list(struct.unpack_from('<%dI' % count, self.code, at + 8)) + [0] * 5)[:5])
                at += 8 + 4 * count
        for i, ((name, *_), _) in enumerate(self.does):
            name = self.names[name - 1:self.names.index(b'\0', name - 1)].decode()
            if name.startswith('node_'): says(i, int(name[5:-3]) - 1, int(name[-3:]) - 1)
        return out
    def texts(self, which):                         # a table of nothing but texts, one after the other; empty where there is none
        (_, _, first, rows, _), leads = self.all[which]; out = []
        for v in struct.unpack_from('<%dI' % (rows * self.kinds[self.all[which][0][1] + 3]), self.cells, 4 * first): at = leads[v - 1] if v else -1; out.append(self.text[at:self.text.index(b'\0', at)] if v else b'')
        return out
    def rows(self, which, plain=False):             # numbers as they are; a table that is led to by its place in the list, from 0. plain: only what is a number
        (_, at, first, rows, _), leads = self.all[self.number[which] if isinstance(which, str) else which]
        kinds = self.kinds[at + 4:at + 4 + self.kinds[at + 3]]; n = len(kinds)
        lead = lambda kind, x: x if kind not in (4, 0x85) else 0 if plain or kind == 4 else (leads[x & 0xFFFF] & 0x7FFFFFFF) - 1 if x >> 31 else None
        return [[lead(k, x) for k, x in zip(kinds, struct.unpack_from('<%dI' % n, self.cells, 4 * (first + n * i)))] for i in range(rows)]
def floats(row): return struct.unpack('<%df' % len(row), struct.pack('<%dI' % len(row), *row))
def words(*rows, most=None):                        # as the game's C reads them; with room for so many
    flat = [x for row in rows for x in row]
    if most: assert len(flat) <= most; flat += [0] * (most - len(flat))
    return struct.pack('<%dI' % len(flat), *flat)
def until(rows, column=0): return rows[:next((i for i, r in enumerate(rows) if r[column] in (0xFFFFFFFF, None)), len(rows))]

def gates(x):                                       # each is a triangle whose first side lies across the way; the game wants that side's middle, which way it faces, and the corner ahead
    out = x[:16]
    def corner(a, b):
        f = a[0] * b[2] - a[2] * b[0]; return (a[3] * b[2] - a[2] * b[3]) / f, 0, (a[0] * b[3] - a[3] * b[0]) / f
    for i in range(struct.unpack_from('<I', x)[0]):
        g = x[16 + 96 * i:112 + 96 * i]; across, left, right = (struct.unpack_from('<4f', g, at) for at in (48, 64, 80)); a, b = corner(across, left), corner(across, right)
        out += g[:20] + struct.pack('<11f', *((p + q) / 2 for p, q in zip(a, b)), *across, *corner(left, right), across[3]) + g[64:]
    return out

def flight(x):                                      # the camera over the track before the race: for every tick of 60 a second where it is, what it looks at and how wide
    word = lambda at, n=1: struct.unpack_from('<%dI' % n, x, at); ROOT, MOVES, SHOWS = 0x80C906D9, 0x5532D4BB, 0xA4E9D756
    def curve(at):
        keys = [word(at + 4 + 12 * i, 2) for i in range(word(at)[0])]; at += 4 + 12 * len(keys); out = []
        for when, kind in keys: n = 5 if kind == 0x089AACB9 else 1; out.append((when, struct.unpack_from('<%df' % n, x, at))); at += 4 * n
        return out
    def on(c, t):
        for (a, k), (b, then) in zip(c, c[1:]):
            if t < b and len(k) == 1: return k[0] + (then[0] - k[0]) * (t - a) / (b - a)
            if t < b: s = max(t - a, 0) / (b - a); return (2 * s**3 - 3 * s * s + 1) * k[1] + (s**3 - 2 * s * s + s) * k[3] + (3 * s * s - 2 * s**3) * k[2] + (s**3 - s * s) * k[4]
        return c[-1][1][0]
    def curves(base):                               # x, y, z, x, y, z of what it looks at, how it leans, the lens; their places count from its beginning
        if word(base, 2) != (4, 0x709F8041): stop('a flight is not as expected')
        groups = [base + word(base + 8 + 8 * i)[0] for i in range(4)]
        return [curve(base + word(group + 12 + 12 * k)[0]) for group in groups for k in range(word(group)[0])]
    about, many, items, _, _, _, last = word(64, 7); total = word(about + 8)[0]
    items = {name: (kind, at, whose) for name, kind, at, whose in (word(items + 16 * i, 4) for i in range(many))}       # a camera moves, or one is shown
    graph = word(last + 8)[0]; starts = {ROOT: 0}   # when each begins: so long after another began, or after it ended
    for i in range(word(graph + 8)[0]): kind, after, wait, _, name = word(graph + 12 + 20 * i, 5); starts[name] = starts[after] + wait + (word(items[after][1])[0] if kind == 2 else 0)
    moves = {whose: (starts[name], curves(at)) for name, (kind, at, whose) in items.items() if kind == MOVES}
    shown = sorted((starts[name], word(at + 4)[0]) for name, (kind, at, _) in items.items() if kind == SHOWS); out = []
    for t in range(0, total, 500): begin, shot = moves[[camera for start, camera in shown if start <= t][-1]]; out.append([on(c, t - begin) for c in shot])
    return struct.pack('<I', len(out)) + b''.join(struct.pack('<8f', *row[:6], 0 - math.radians(row[6]), row[7]) for row in out)

def art(items, names=None):                         # models and pictures: four bytes that only this game has are left out
    out = []
    for kind, name, x in items:
        if kind in (2, 3): x = x[4:]
        if kind in (2, 3, 4, 5, 6, 7): out.append((6 if kind == 7 else kind, name or 'TEXTURE_%d' % len(out), x))
    return out

CALLS = {0x01: 1626, 0x08: 1613, 0x09: 1614, 0x0F: 1620, 0x16: 1629, 0x17: 1630, 0x18: 1631, 0x1C: 1635, 0x1D: 1636, 0x1F: 1638, 0x22: 1636, 0x23: 1641, 0x28: 1646, 0x40: 1667, 0x41: 1668, 0x43: 1669, 0x44: 1670, 0x45: 1671,
         0x46: 1672, 0x47: 1673, 0x48: 1674, 0x49: 1671, 0x4C: 1676, 0x4D: 1677, 0x4E: 1678, 0x50: 1680, 0x51: 1681, 0x57: 1686, 0x5A: 1689, 0x5C: 1691, 0x5D: 1692, 0x4B: 1675, 0x5F: 1622, 0x66: 1699, 0x0C: 1617, 0x1A: 1633, 0x1B: 1634, 0x26: 1644, 0x3F: 1666, 0x4F: 1679}      # what an effect's script may ask for, and its number in Deception's list; 0x49 is Armageddon's own, but only used where nothing moves
def tumble(x):                                      # how far a car goes with each frame of a clip: how many, and a step for each
    n, at = struct.unpack_from('<I', x, 24)[0] - 1, struct.unpack_from('<I', x, 68)[0]
    rows = [struct.unpack_from('<4h', x, at + 8 * i) for i in range(n + 1)]
    if struct.unpack_from('<iI', x, 60) != (1, 0) or [r[0] for r in rows] != list(range(n + 1)): stop('a clip is not as expected')
    return struct.pack('<I', n) + b''.join(struct.pack('<3f', *((b - a) / 1024 for a, b in zip(p[1:], q[1:]))) for p, q in zip(rows, rows[1:]))

def effects(x):                                     # a file of effects, sparks and smoke, as one of Deception's: the tables stay, the programs are written again
    t = Tables(x); name = lambda at: t.names[at - 1:t.names.index(b'\0', at - 1)].decode(); cells = bytearray(t.cells); code = b''; does, defs = [], []
    for (n, at, first, rows, _), leads in t.all:
        kinds = t.kinds[at + 4:at + 4 + t.kinds[at + 3]]
        for i in range(rows * len(kinds)):
            o = 4 * (first + i); v, = struct.unpack_from('<I', cells, o); kind = kinds[i % len(kinds)]
            if kind == 4 and v: v = leads[v - 1] + 1
            elif kind == 0x85 and v >> 31: v = leads[v & 0xFFFF] & 0x7FFFFFFF
            struct.pack_into('<I', cells, o, v)
        defs.append((n, at, first, rows))
    def call(number, *args): return struct.pack('<%dI' % (2 + len(args)), number, len(args), *args)
    for (n, first, size, _, _), leads in t.does:
        at, end = 4 * first, 4 * first + size; does.append((n, len(code) // 4, 0)); made = None
        while at < end:
            f, count = struct.unpack_from('<2I', t.code, at); count &= 0xFFFF; args = struct.unpack_from('<%dI' % count, t.code, at + 8); at += 8 + 4 * count
            if not f: break
            if f in (0x12, 1, 4, 5): continue       # table and name of what comes next, which are known here, and its number kept and fetched again
            does_what = f & 0xFF
            if does_what in (8, 9):
                made = (leads[args[0] & 0x7FFFFFFF] & 0x7FFFFFFF); (_, _, row, _, _), its = t.all[made - 1]; title = its[struct.unpack_from('<I', t.cells, 4 * row)[0] - 1] + 1
                code += call(0x01000012, 0, made) + call(0x01000001, 0, 2) + call(CALLS[does_what], 0, title, *args[2:])
            elif does_what == 1: code += call(CALLS[1], title)
            elif does_what == 0x66: code += call(0x01000001, 0, 2) + call(CALLS[0x66], *args)
            elif does_what in (0x0C, 0x4F):          # these take a table, as their last word
                code += call(0x01000012, 0, leads[args[-1] & 0x7FFFFFFF] & 0x7FFFFFFF) + call(0x01000001, 0, 1 + len(args)) + call(CALLS[does_what], *args[:-1], 0)
            elif does_what == 0x22: code += call(CALLS[0x22], *args, 0, 0, 0)       # from one spot
            elif does_what in CALLS: code += call(CALLS[does_what], *args)
            else: stop('an effect asks for %x, which is not expected' % f)
        code += bytes(4)
    fill = lambda b: b + bytes(-len(b) % 4)
    kinds = t.kinds + bytes(-(len(t.names) + len(t.text) + len(t.kinds)) % 4)
    looks = {t.text[l[0]:t.text.index(b'\0', l[0])].decode() for (n, *_), l in t.all if name(n).endswith('_texture')}
    return (struct.pack('<8I', len(does), len(code), len(t.names), len(t.text), len(kinds), len(defs), len(defs), len(cells)) + b''.join(struct.pack('<3I', *f) for f in does)
            + b''.join(struct.pack('<4I', *d) for d in defs) + t.names + t.text + kinds + bytes(cells) + code), looks

# ---- sounds: the disc numbers them by the bank and by a list in the program, which says how loud each is and what setting of the options it goes by ----
SOUND_LIST, SOUND_GROUPS, SOUND_BANKS = 0x5C0D20, 0x5E2940, 0x59BC30
SHARED_SOUNDS = [(0xF9, 0x2417, 0x2450), (0xFA, 0x2451, 0x2475), (0xFC, 0x240D, 0x2416), (0xFD, 0x238B, 0x240C), (8, 0x17, 0x17), (8, 0xAB, 0xAB), (0, 0x2510, 0x2510)]     # the race's, the engines, the drivers' voices, the announcer, the koins
TRACK_SOUNDS = {'volcano': (0xFF, 0x2482, 0x248D), 'desert': (0x100, 0x249B, 0x24A0), 'jungle': (0x101, 0x248E, 0x249A), 'linkuei': (0xFE, 0x2476, 0x2481), 'motortown': (0x102, 0x24A1, 0x24A4)}
WAIT_SCREENS = 205, 215, 210, 200, 225       # in the menu's order of the tracks
MENU_SOUNDS, MENU_ASKS, MENU_NAMES, SCREEN_SOUNDS = (0x2533, 0x253D), (1, 7, 9, 0x48, 0x49, 0x4C, 0x4D), (0x23, 0x25, 0x36, 0x27, 0x35, 0x3D, 0x44, 0x50, 0x55, 0x61), 0x5CB090      # the select screen's, those it asks for by a number of its own, the drivers as they are announced there, and which number of a screen's sound is which
class Sounds:
    def __init__(self, iso):
        self.iso = iso; self.elf = iso.read(*iso.find('SLUS_214.10')); e = self.elf; at, = struct.unpack_from('<I', e, 28); n, = struct.unpack_from('<H', e, 44)
        self.parts = [struct.unpack_from('<8I', e, at + 32 * i) for i in range(n)]
        self.at, _ = iso.find('SNDSPS2/MSLASSET.MS2'); self.music, _ = iso.find('SNDSPS2/MSLASSET.MS4'); n, end = struct.unpack_from('<2I', iso.read(self.at, 12), 4)
        head = iso.read(self.at, end + 12); lists = [struct.unpack_from('<3I', head, 24 + 12 * i) for i in range(n)]; self.waves = {t[0]: t for t in lists if t[0] >> 28 == 2}
        files = [x.decode('latin1')[:-4] for x in head[head.rfind(b'announcr.mst'):].split(b'\0') if x.endswith(b'.mst')]; self.banks = dict(zip(files, [t for t in lists if t[0] >> 28 == 0]))
    def place(self, a): return next(a - p[2] + p[1] for p in self.parts if p[0] == 1 and p[2] <= a < p[2] + p[4])
    def bank(self, number):
        e = self.elf; at = self.place(struct.unpack_from('<I', e, self.place(SOUND_BANKS) + 40 * number + 12)[0]); t = self.banks[e[at:e.index(b'\0', at)].decode()]; d = self.iso.read(self.at + t[1], t[2])
        version, _, waves, sounds, ids, _ = struct.unpack_from('<2I4H', d); p = struct.unpack_from('<5I', d, 16); assert version == 11
        many = [struct.unpack_from('<4I', d, p[2] + 16 * i)[2] for i in range(sounds)]; all = [struct.unpack_from('<iibBh5ihhi', d, p[3] + 40 * i) for i in range(sum(many))]
        return {w[2]: w for w in (struct.unpack_from('<9I', d, p[0] + 36 * i) for i in range(waves))}, [all[sum(many[:i]):sum(many[:i + 1])] for i in range(sounds)], struct.unpack_from('<%dH' % ids, d, p[4])
    def write(self, name, wanted, which):           # one bank with these sounds, numbered as they come -> what each is: the disc's number, this bank, its number there, how loud, by which setting
        data, W, S, C, rows, number, banks = [], [], [], [], [], {}, {}; size = 0
        for sound in wanted:
            if sound >> 16 not in banks: banks[sound >> 16] = self.bank(sound >> 16)
            waves, sounds, ids = banks[sound >> 16]
            word, = struct.unpack_from('<I', self.elf, self.place(SOUND_LIST) + 4 * (sound & 0xFFFF)); group, by = struct.unpack_from('<fB', self.elf, self.place(SOUND_GROUPS) + 8 * (word >> 25))
            which_one = ids[word & 0x3FF]; assert which_one; does = sounds[which_one - 1]
            S.append(struct.pack('<2I', len(C), len(does)))
            for c in does:
                key = c[0] & 0xFFFFFFFF
                if c[2] == 1 and key not in number:
                    w = waves[key]; number[key] = len(W); rate = w[3]
                    if w[6]:                        # music: left and right in turns, blocks of 32 KB of which only part is used
                        s = self.iso.read(self.music + w[4], w[5]); blocks = w[5] // 0x8000; used = [w[6]] * (blocks - 1) + [w[7] or w[6]]
                        body = b''.join(s[0x8000 * k + side * u:0x8000 * k + side * u + u] for side in (0, 1) for k, u in enumerate(used)); channels = 2; length = sum(used)
                    else:
                        _, o, _ = self.waves[key]; _, _, channels, rate, length = struct.unpack('<5I', self.iso.read(self.at + o, 20)); body = self.iso.read(self.at + o + 20, channels * length)
                        if channels == 2: body = b''.join(body[k:k + 16] for side in (0, 16) for k in range(side, len(body), 32))
                    W.append(struct.pack('<4I', rate, channels, size, length)); data.append(body); size += len(body)
                C.append(struct.pack('<8i2hi', number[key] if c[2] == 1 else c[0], c[2], c[3], c[4], c[5], c[6], c[8], c[9], *c[10:]))
            rows.append(struct.pack('<3IfI', sound, which, len(S), (word >> 13 & 127) / 100 * group, by))
        ids = [0, *range(1, len(S) + 1)]; os.makedirs(R + 'data/sound', exist_ok=True)
        open(R + 'data/sound/%s.bank' % name, 'wb').write(struct.pack('<4s4I', b'BANK', len(W), len(S), len(C), len(ids)) + b''.join(W + S + C) + struct.pack('<%dH' % len(ids), *ids) + bytes(2 * len(ids) & 2) + b''.join(data))
        return rows

def track(name, parts, shared, sounds):             # -> the two sections of a track's file; shared: the karts' effects, and the pictures there are for them; sounds: the disc's, and what the shared ones are
    number, items = members(parts[0][2]); old = Tables(parts[1][2]); find = lambda end: next(n for n in old.number if n.endswith(end))
    about = old.rows(find('_bgnd_data'))[0]; place = old.rows(find('_bgnd_tbl_data'))[0]; levels = old.rows(find('_levels'))[0]
    s = Script(); RAW, TEXT, REF = s.RAW, s.TEXT, s.TABLE
    def lamps(called, which):
        if which is None: return 0
        found = [s.table('%s_%d' % (called, i), [RAW] * 10, [(old.rows(at)[0] + [0] * 3)[:10]]) for i, at in enumerate(old.rows(which)[0]) if at is not None]
        return s.table(called, [REF], [(n,) for n in (found + [0] * 4)[:4]]) if found else 0
    ends = [struct.unpack('<I', struct.pack('<f', v))[0] for v in (0, 0, -1.5, 0, 0, 0, 1.5707964, 0, 1.5, 0, 0, 0, 4.712389, 0, 0, 0)]
    level = (0, 0, 0, *ends[1:], lamps('scenery_lamps', levels[18]), lamps('shine_lamps', levels[19]), lamps('kart_lamps', levels[20]), *levels[21:25], 0, 0)
    assert len(level) == 27
    where = s.table('levels', [RAW] * 18 + [REF] * 3 + [RAW] * 6, [level, (0,) * 27])
    used = s.table('effects', [TEXT], [(s.string(n),) for n in ('KART_FX', 'KART_FX_BOOST', 'TRACK_FX')] + [(0,)])
    s.table('arena', [TEXT] + [RAW] * 28 + [TEXT] + [RAW] * 5 + [TEXT] + [RAW] * 2 + [TEXT, REF] + [RAW] * 2 + [REF],
        [(s.string('MOTOR_' + name.upper()), *place[1:14], *[0xFFFFFFFF] * 9, 0, 0, 0, 0, 0, 1, 0, *[struct.unpack('<I', struct.pack('<f', 0.5))[0]] * 4, 0, s.string('SKY'), place[36], 0, 0, used, 0, 0, where)])
    # its effects and the karts', with their pictures
    banks = [('KART_FX', effects(shared[0])), ('KART_FX_BOOST', effects(shared[1])), ('TRACK_FX', effects(parts[2][2]))]; wanted = set().union(*(looks for _, (_, looks) in banks))
    items += [m for m in shared[2] if m[0] == 2 and m[1] in wanted and not any(m[1] == n for _, n, _ in items)]
    # what the game drives by, for src/motorgame.c: how things fall here, then the grounds that are dangerous
    falls = old.rows(about[10]); dangers = []
    for row in until(old.rows(about[18]), 1) if about[18] is not None else []:
        dangers.append(([v[0] for v in until(old.rows(row[1]))] + [0] * 4)[:4] + [row[2], row[5]])
    more = [(6, 'MOTOR_TRACK', words([about[0], about[29] if about[16] == 1 else 0, len(dangers)], *falls[:4], *dangers)), (6, 'MOTOR_TELLS', words(*old.told())), *((6, n, x) for n, (x, _) in banks),
            (6, 'MOTOR_NOISES', words(*old.rows(find('_road_snd_set')), *old.rows(find('_wall_snd_set'))))]
    first, last = TRACK_SOUNDS[name][1:]; tunes = [place[i] for i in (18, 19, 21, 22)]         # the race's, its last lap's, the winner's and the loser's
    if (n := next((n for n in old.number if n.endswith('_tracked_snd_data')), None)): more.append((6, 'MOTOR_PLACES', words(*old.rows(n))))       # what sounds from where it is
    things = until(old.rows(find('_powerup_box')), 4); more.append((6, 'MOTOR_PICKUPS', words(*things)))
    if (n := next((n for n in old.number if n.endswith('_lava_tweaker_data')), None)): more += [(6, 'MOTOR_LAVA', words(*old.rows(n))), (6, 'MOTOR_SPOTS', words(*until(old.rows(find('_lava_fissures_node_locators')))))]
    if about[17] is not None: more.append((6, 'MOTOR_LEAPS', words([about[9]], *until(old.rows(about[17])))))       # the most speed over a chasm, and the chasms
    for i in (0, 1):                                # where the camera leans with the car, on a whole screen and on a shared one
        if about[13 + i] is not None: more.append((6, 'MOTOR_VIEWS_%d' % i, words(*until(old.rows(about[13 + i])), [0xFFFFFFFF, 0])))
    if name in OWN:                                 # its own numbers, and what stands about in it
        more.append((6, 'MOTOR_OWN', words([x or 0 for x in old.rows(OWN[name][0])[0]])))
        more += [(6, 'MOTOR_POSTS_%d' % kind, words(*(([x or 0 for x in r] + [0] * 5)[:5] for r in (until(old.rows(at)) if kind != 10 else old.rows(at))))) for kind, at in OWN[name][1].items()]
    if about[19] is not None: more.append((6, 'MOTOR_DEATHS', words(old.rows(about[19])[0] if len(old.rows(about[19])) == 1 else [x for r in old.rows(about[19]) for x in r])))     # which text tells how somebody died here
    if about[25] is not None: more.append((6, 'MOTOR_BURSTS', words(*(r[:21] for r in old.rows(about[25])))))     # how a car bursts, and how it does that in what it has fallen into
    if about[26] is not None:                       # where the camera goes by to look at who falls: the points on a way, the ground, two times and what they share, and where its points begin among all
        rails = [(row, [p for v in old.rows(row[5]) for p in v]) for row in until(old.rows(about[26]), 5)]; starts = [sum(len(p) // 3 for _, p in rails[:i]) for i in range(len(rails) + 1)]
        more.append((6, 'MOTOR_RAILS', words([len(rails)], *([*row[:5], starts[i], starts[i + 1] - starts[i]] for i, (row, _) in enumerate(rails)), *(p for _, p in rails))))
    own = sounds[0].write('motor_' + name, [TRACK_SOUNDS[name][0] << 16 | i for i in range(first, last + 1)] + list(dict.fromkeys(tunes)), 1)
    more += [(6, 'MOTOR_SOUNDS', b''.join(sounds[1] + own)), (6, 'MOTOR_TUNES', words(tunes))]
    if about[22] is not None: more.append((6, 'MOTOR_DUST', b''.join(n.ljust(12, b'\0') for n in old.texts(about[22]))))     # the lava track has none
    seen = [flight(x) for part in parts[1:] if part[2][:4] == b' CES' for kind, n, x in members(part[2])[1] if n.endswith('_NIS_NSB')]
    if len(seen) != 1: stop('a track has no flight')
    more.append((6, 'MOTOR_FLIGHT', seen[0]))
    items = [(kind, n, gates(x) if n.startswith('KNAV') else x) for kind, n, x in items]
    out = art(items) + more; out.sort(key=lambda member: member[0] == 3)
    return (1, section(number, out, 256)), (2, s.bytes())

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    iso = Iso(sys.argv[1])
    pak, _ = iso.find('MKDA.PAK'); count, at, text = struct.unpack_from('<3I', iso.read(pak, 20), 8)
    index = iso.read(pak + at, 12 * count + text); names = {}
    if hashlib.sha1(index).hexdigest() != INDEX: stop('that is not the USA PS2 disc (SLUS-21410)')
    for i in range(count):
        n, start, size = struct.unpack_from('<3I', index, 12 * i); n += 12 * count
        names[index[n:index.index(b'\0', n)].decode().split('\\')[-1].lower()] = pak + start, size
    file = lambda name: members(iso.read(*names[name]))[1]
    def write(name, *inside):
        at, places, body = 2048, b'', b''
        for kind, x in inside: places += struct.pack('<4I', kind, at, len(x), 0); x += bytes(-len(x) % 2048); body += x; at += len(x)
        head = struct.pack('<4s6I', b' CES', 4, 0, 0, len(inside), 0, at) + places
        open(R + 'data/' + name, 'wb').write(head + bytes(2048 - len(head)) + body)

    # the karts: each driver's own section has him, his car and their pictures, and another one the shadow
    karts = file('kart.ssf'); old = Tables(karts[36][2]); sections = []
    shared = karts[37][2], karts[38][2], members(karts[0][2])[1] + members(karts[5][2])[1]
    kinds = [n for n in old.number if n.startswith('kart_char_data__') and n != 'kart_char_data__test']
    sounds = Sounds(iso); called = [old.rows(n, True)[0][4] for n in kinds]     # and what the announcer calls each driver
    sounds = sounds, sounds.write('motor', [bank << 16 | i for bank, first, last in SHARED_SOUNDS for i in range(first, last + 1)] + called, 0)
    for name in TRACKS: write('motor_%s.ssf' % name, *track(name, file('kart_track_%s.ssf' % name), shared, sounds))
    inside = [members(x) for _, _, x in karts if x[:4] == b' CES']
    for name in kinds:
        end = name.split('__')[1].upper(); has = lambda items, *what: any(kind == 4 and n in what for kind, n, _ in items)
        his = [m for m in inside if any(kind == 4 and n.startswith('KART_') and n.endswith(end + '_BIG') for kind, n, _ in m[1])]
        shadow = [x for m in inside if has(m[1], 'KART_SHADOW_' + end) for x in m[1] if 'SHADOW' in x[1]]
        if not his or not shadow: continue
        before = sum(kind == 3 for kind, _, _ in his[0][1])         # a model begins with which of the section's pictures it uses, by number
        shadow = [(kind, n, struct.pack('<2I', *(before + p for p in struct.unpack_from('<2I', x))) + x[8:] if kind == 4 else x) for kind, n, x in shadow]
        sections.append((1, section(his[0][0], art(his[0][1] + shadow), 256)))
    if len(sections) != len(kinds): stop(f'{len(sections)} karts found, not {len(kinds)}')
    # what stands on the screen: signs, digits, the dial and the lettering; those for a screen shared by several start with SS
    things = members(karts[5][2]); things = section(things[0], [m for m in art(things[1]) if not m[1].endswith("SS")], 256)     # what lies about, flies, and is left
    number, items = members(karts[0][2]); shown = section(number, [(2, *m[1:]) if m[0] == 3 else m for m in art(items) if m[0] in (2, 6) or m[1].startswith(('KART_RAIDEN_BOLT', 'KART_SINGLEFIRE'))], 256)
    number, items = members(karts[45][2]); clips = [(5, n, x) for kind, n, x in items if x]
    rules = [(6, 'RULES', words(old.rows('kart_tweaker_data', True)[0], most=256)), (6, 'KINDS', b''.join(words(old.rows(n, True)[0], most=117) for n in kinds)),
             (6, 'DRIVER_FIRES', words(*old.rows('kart_ani_fire_weapon_data'))), (6, 'DRIVERS', words(old.rows('kart_ani_tweaker_data', True)[0][19:31])), (6, 'CAMERAS', words(*old.rows('kart_cam_data'))), (6, 'TEXTS', b''.join(t + b'\0' for t in Tables(karts[40][2]).texts(0))), (6, 'WEAPONS', words(*old.rows('kart_weapon_data_table', True), most=28 * 26)), (6, 'LEAP', words(*old.rows('kart_jax_groundpound_grav'))), (6, 'TUMBLES', struct.pack('<3f', *(v / 1024 for v in struct.unpack_from('<3h', clips[53][2], struct.unpack_from('<I', clips[53][2], 68)[0] + 2))) + b''.join(tumble(x) for _, _, x in clips[53:56])), (6, 'REV_UP', words(*old.rows('kart_snd_engine_pitch_up'))), (6, 'REV_DOWN', words(*old.rows('kart_snd_engine_pitch_down')))]
    # the screens where one picks a track and a driver: the English ones of five languages
    def screens(n): here, _ = names['screen_engine.ssf']; _, at, size, _ = struct.unpack_from('<4I', iso.read(here, 28 + 16 * (n + 1)), 28 + 16 * n); return members(iso.read(here + at, size))
    frame = [x for x in screens(5)[1] if x[1].startswith(('FRAME', 'POP_DRAGON', '8X8'))]       # what all its screens share
    def ours(x, drop=0): first, = struct.unpack_from('<I', x, 8); return x[:4] + struct.pack('<I', 0x20001) + x[8:first] + (bytes(4) if drop else x[first:first + 4]) + x[first + 4:]     # the number: ours, as both games say 0x20000
    number, items = screens(25)
    items = [(kind, name, ours(x, 1) if name == 'SCREEN' else x) for kind, name, x in items]      # of its two screens the game shows one, for one or two drivers; the other is from an earlier version
    waits = [(n, [(kind, name, ours(x) if name == 'SCREEN' else x) for kind, name, x in m]) for n, m in (screens(i) for i in WAIT_SCREENS)]        # and what is shown while a track is read
    shown_by = struct.unpack_from('<80I', sounds[0].elf, sounds[0].place(SCREEN_SOUNDS))
    called = sounds[0].write('motor_menu', list(dict.fromkeys([1 << 16 | i for i in range(*MENU_SOUNDS)] + [shown_by[i] for i in MENU_ASKS] + [8 << 16 | i for i in MENU_NAMES])), 0)
    heard = [(6, 'MOTOR_SOUNDS', b''.join(called)), (6, 'SCREEN_SOUNDS', words(shown_by))]
    write('motor_screens.ssf', (1, section(number, art(items + frame) + heard, 256)), *((1, section(n, art(m), 256)) for n, m in waits))
    write('motor.ssf', (1, section(1, rules, 256)), (3, section(number, clips, 16)), (1, shown), (1, things), *sections)
    print('Armageddon: Motor Kombat is in')

if __name__ == '__main__': main()
