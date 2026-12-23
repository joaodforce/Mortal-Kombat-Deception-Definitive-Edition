"""bosses.py <folder with the GameCube's .ssf files, converted> <folder with its .bank files> <geninclude> <data>
Goro and Shao Kahn are fighters on the GameCube disc only. This brings them into the files that setup read from the PS2
disc. Both discs' scripts are the same but for the numbers of functions, sounds and sound banks, so those are changed
here, once, and the game never has to know. Run after sounds.py and file_tables.py, which make the lists used here."""
import os, re, struct, sys
CUBE, BANKS, GEN, DATA = sys.argv[1:5]
FIGHTERS = ('goro', 'goro_alt', 'shaokahn', 'shaokahn_alt')
read = lambda *p: open(os.path.join(*p), 'rb').read()
u32 = lambda d, at, n=1: list(struct.unpack_from('<%dI' % n, d, at))
put = lambda d, at, *v: struct.pack_into('<%dI' % len(v), d, at, *(x & 0xFFFFFFFF for x in v))
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---- numbers ----

STEPS = ((303, 2), (541, 3), (611, 4), (1100, 8), (1375, 9), (1427, 10), (1481, 11), (1513, 12), (1570, 13), (1636, 14))    # as in src/arena.c
def functions():
    """The GameCube's number of each script function to the PS2's. Those the PS2 does not have follow at the end."""
    to, by, count = {}, 0, 1713
    for n in range(1, count + 1):
        by = max([by] + [b for a, b in STEPS if a <= n])
        if n + by <= count: to[n + by] = n
    for n in range(1, count + 1): to.setdefault(n, len(to) + 1)
    return to
FUNCTION = functions()
NAMES = re.search(r'ScriptEntryFn script_callable_function_table\[1713\] = \{(.*?)\};', open(ROOT + '/game/src/runtime/script_functions.c').read(), re.S)[1]
NAMES = re.findall(r'(\w+)\s*,', re.sub(r'/\*.*?\*/', '', NAMES) + ',')
assert len(NAMES) == 1713
tables = open(GEN + '/src/game/sound_ps2.inc').read()
SOUND = [int(x) for x in re.search(r'sound_from_source\[\d+\] = \{(.*?)\}', tables, re.S)[1].split(',')]
bank_names = lambda s: re.findall(r'\{0, 0, -?\d+, \{0, 0, 0\}, "(\w+)"', s)
PS2_BANKS = {n: i for i, n in enumerate(bank_names(tables))}
CUBE_BANKS = bank_names(open(GEN + '/src/game/sound_bank_data.inc').read())
def sound(n):
    if not 0 < n < len(SOUND): return n         # nothing, or put there while the script runs
    if SOUND[n] < 0: sys.exit('bosses.py: sound %d is not known' % n)
    return SOUND[n]
def bank(n): return PS2_BANKS.get(CUBE_BANKS[n], -1) if n < len(CUBE_BANKS) else n
def group(n): return n if n < 29 else 178 + n - 29 if n < 32 else n - 3         # three of Goro's are not on the PS2 (see sound.c)
SOUNDS_IN = {'_snd_req': 1, '_snd_req_vol': 1, '_snd_req_delay': 1, '_pan_vol_snd_req': 1, '_pan_vol_pitch_snd_req': 1,
             '_set_active_projectile_sound': 3, '_set_active_projectile_dn_sound': 1}
BUTTONS = bytes.maketrans(b'BYAX', b'YAXB')     # how the move lists write the four attacks

# ---- scripts ----

class Script:
    def __init__(self, d):
        d = bytes(d); h = u32(d, 0, 8); p = 32
        def take(n):
            nonlocal p
            p += n; return d[p - n:p]
        self.functions = [list(struct.unpack('<3I', take(12))) for _ in range(h[0])]
        self.unused, self.defs = h[5], [list(struct.unpack('<4I', take(16))) for _ in range(h[6])]
        self.names, self.text, self.types, self.cells, self.code = (bytearray(take(n)) for n in (h[2], h[3], h[4], h[7], h[1]))
        assert p <= len(d) and len(d) - p < 128
    def bytes(self):
        while (len(self.names) + len(self.text) + len(self.types)) % 4: self.types += b'\0'
        out = struct.pack('<8I', len(self.functions), len(self.code), len(self.names), len(self.text), len(self.types), self.unused, len(self.defs), len(self.cells))
        out += b''.join(struct.pack('<3I', *f) for f in self.functions) + b''.join(struct.pack('<4I', *t) for t in self.defs)
        return out + bytes(self.names + self.text + self.types + self.cells + self.code)
    def string(self, where, at): return bytes(where[at - 1:where.index(b'\0', at - 1)])
    def add_string(self, where, s): where += s + b'\0'; return len(where) - len(s)
    def calls(self, start=0, end=None):
        """Each call: where its function's number is, that number, how many arguments follow two words later."""
        end = len(self.code) // 4 if end is None else end
        while start < end:
            f = u32(self.code, 4 * start)[0]
            if f == 0: start += 1; continue
            n = u32(self.code, 4 * start + 4)[0] & 0xFFFF
            yield start, f, n
            start += 2 + n
    def renumber_code(self, start=0, end=None):
        waiting = []                                    # constants since the function began, for sounds that are worked out
        for at, f, n in self.calls(start, end):
            args = u32(self.code, 4 * at + 8, n)
            if f - 1 >> 24:
                if f - 1 & 0xFFFFFF == 1 and n == 2: waiting = waiting[-7:] + [(at, args[1])]       # a register is set
                continue
            name = NAMES[f - 1]; put(self.code, 4 * at, FUNCTION[f])
            for i in range(min(n, SOUNDS_IN.get(name, 0))):
                if args[i] == 0xBABABABA:               # filled in from a register: its first sound was a constant
                    for w, v in waiting:
                        if v < len(SOUND) and v > 255: put(self.code, 4 * w + 12, sound(v))
                    waiting = []
                else: put(self.code, 4 * at + 8 + 4 * i, sound(args[i]))
    def renumber(self):
        self.renumber_code()
        for name, types, first, rows in self.defs:
            columns = self.types[types + 3]; kinds = self.types[types + 4:types + 4 + columns]; label = self.string(self.names, name)
            for r in range(rows):
                at = 4 * (first + r * columns); row = u32(self.cells, at, columns)
                for c, kind in enumerate(kinds):
                    if kind == 6 and row[c]: row[c] = FUNCTION[row[c]]
                if label.endswith(b'_player_data'):
                    for c in (24, 25, 26, 30, 31): row[c] = bank(row[c])
                    row[27] = sound(row[27]); row[80] = group(row[80])
                if columns == 110:                      # a fighting style
                    for c in (13, 17, 26): row[c] = sound(row[c])
                put(self.cells, at, *row)
        for t in self.defs:
            if self.string(self.names, t[0]).endswith(b'_movelist'): self.move_list(t)
    def move_list(self, table):
        """The PS2's rows have one more column: a copy of the buttons' text for the game to change."""
        _, types, first, rows = table; assert self.types[types + 3] == 5
        new = []
        for r in range(rows):
            style, name, held, buttons, special = u32(self.cells, 4 * (first + 5 * r), 5); copy = 0
            if buttons:
                text = self.string(self.text, buttons).translate(BUTTONS)
                buttons, copy = self.add_string(self.text, text), self.add_string(self.text, text)
            new += [style, name, held, buttons, copy, special]
        self.cells[4 * first:4 * (first + 5 * rows)] = struct.pack('<%dI' % len(new), *new)
        for t in self.defs:
            if t[2] > first: t[2] += rows
        table[1] = len(self.types); self.types += bytes((0, 0, 0, 6, 0, 4, 4, 4, 4, 0))
    def add_function(self, other, which):
        """The last function of another script, which has everything it needs in itself."""
        name, start, more = other.functions[which]; assert which == len(other.functions) - 1 and more == 0
        name = other.string(other.names, name); at = len(self.code) // 4
        self.code += other.code[4 * start:]; self.renumber_code(at)
        self.functions.append([self.add_string(self.names, name), at, 0])
    def replace_function(self, other, name):
        """The same function of the other disc's version of this script, whose lists of functions and tables are the same."""
        which = [other.string(other.names, f[0]) for f in other.functions].index(name)
        assert [self.string(self.names, f[0]) for f in self.functions] == [other.string(other.names, f[0]) for f in other.functions]
        start = other.functions[which][1]; end = min([f[1] for f in other.functions if f[1] > start] + [len(other.code) // 4])
        at = len(self.code) // 4; self.code += other.code[4 * start:4 * end]; self.renumber_code(at); self.functions[which][1] = at

# ---- section files ----

class Section:
    """A list of pictures, models or animations."""
    def __init__(self, d):
        self.head = u32(d, 0, 7); n = self.head[4]; names = 28 + 16 * n; self.items = []
        for i in range(n):
            kind, at, size, name = u32(d, 28 + 16 * i, 4)
            self.items.append([kind, bytes(d[names + name:d.index(b'\0', names + name)]), bytes(d[at:at + size])])
    def find(self, name): return next((i for i in self.items if i[1] == name), None)
    def bytes(self):
        names = b''; rows = []; at = 28 + 16 * len(self.items) + sum(len(i[1]) + 1 for i in self.items); body = b''
        at = start = (at + 127) // 128 * 128
        for kind, name, data in self.items:
            rows.append((kind, at, len(data), len(names))); names += name + b'\0'
            data += bytes(-len(data) % 128); body += data; at += len(data)
        out = struct.pack('<7I', *self.head[:4], len(rows), len(names), at) + b''.join(struct.pack('<4I', *r) for r in rows) + names
        return out + bytes(start - len(out)) + body

listing = open(GEN + '/src/runtime/mk_fileinfo_data.inc').read()
source = open(ROOT + '/game/src/runtime/mk_fileinfo_data.inc').read()
TABLE = r'const MkFileEntry %s_file_table\[\d+\] = \{(.*?)\n\};'
def parts(text, file):
    names = dict(re.findall(r'MkFileInfo (\w+) = \{"([^"]+)"', text))
    return [(v, names[v], int(at, 0), int(size, 0)) for v, at, size in re.findall(r'\{&(\w+), (\w+), (\w+)\}', re.search(TABLE % file, text, re.S)[1])]
def cube_part(file, name): return next(read(CUBE, file + '.ssf')[at:at + size] for _, n, at, size in parts(source, file) if n == name)

def write_file(file, rows, contents):
    """A file with these parts, and its list: (variable, contents) after the entry for the file itself."""
    global listing
    out = bytearray(); lines = ['    {&%s, 0, 0},' % rows]
    for variable, data in contents:
        out += bytes(-len(out) % 2048 or (0 if out else 2048)); lines.append('    {&%s, %d, %d},' % (variable, len(out), len(data))); out += data
    text = 'const MkFileEntry %s_file_table[%d] = {\n%s\n    {0, 0, 0},\n};' % (file, len(lines) + 1, '\n'.join(lines))
    old = re.search(TABLE % file, listing, re.S)
    listing = listing[:old.start()] + text + listing[old.end():] if old else listing + text + '\n'
    open(os.path.join(DATA, file + '.ssf'), 'wb').write(out + bytes(-len(out) % 2048))

def new_part(variable, name, file):
    """A part the PS2 has under the same name is the same part to the game."""
    global listing
    for v, n in re.findall(r'MkFileInfo (\w+) = \{"([^"]+)"', listing):
        if n == name: return v
    kind = 4 if name.endswith('.ssf') else 3 if name.endswith('.mko') else 1
    first, rest = listing.split('\n', 1); listing = '%s\nextern MkFileInfo %s;\n%s' % (first, variable, rest)
    listing += 'MkFileInfo %s = {"%s", %s_file_table, %d};\n' % (variable, name, file, kind)
    return variable

def change_file(file, change, add=()):
    """Rewrites some parts of a file from the PS2 and adds others."""
    d = read(DATA, file + '.ssf'); all_parts = parts(listing, file); assert all(n in {p[1] for p in all_parts} for n in change), change
    contents = [(v, change[n](d[at:at + size]) if n in change else d[at:at + size]) for v, n, at, size in all_parts[1:]]
    write_file(file, all_parts[0][0], contents + list(add))

# ---- the fighters ----

if 'goro_file_table' in listing: sys.exit(0)
listing += ''.join('extern const MkFileEntry %s_file_table[];\n' % f for f in FIGHTERS)
for f in FIGHTERS:
    d = read(CUBE, f + '.ssf'); contents = []; of = parts(source, f)
    for v, n, at, size in of[1:]:
        part = d[at:at + size]
        if n.endswith('.mko'): s = Script(part); s.renumber(); part = s.bytes()
        contents.append((new_part(v, n, f), part))
    write_file(f, new_part(of[0][0], of[0][1], f), contents)

# The way a fighter falls when Shao Kahn's beam hits, and Goro's hands.
def reactions(d):
    s, o = Script(d), Script(cube_part('misc_anims_list', 'script_reactions.mko')); assert len(o.functions) == len(s.functions) + 1
    s.add_function(o, len(s.functions)); return s.bytes()
def with_more(file, part, wanted=lambda item: True):
    """The PS2's part, and whatever the GameCube's has besides."""
    def change(d):
        s, o = Section(d), Section(cube_part(file, part))
        s.items += [i for i in o.items if s.find(i[1]) is None and wanted(i)]; return s.bytes()
    return change
change_file('misc_anims_list', {'script_reactions.mko': reactions, 'hand_anims.sec': with_more('misc_anims_list', 'hand_anims.sec')})

# Finishing moves: the bosses' own, and the three that the GameCube does another way when it is Goro who is finished.
def poses(d):
    s, o = Section(d), Section(cube_part('fatalityanims', 'fat_anims_backpull.sec'))
    for i, item in enumerate(s.items):
        if b'GORO' in o.items[i][1]: assert item[1].endswith(b'NULL'); s.items[i] = o.items[i]
    return s.bytes()
OWN = [n for _, n, _, _ in parts(source, 'fatalityanims')[1:] if n not in {p[1] for p in parts(listing, 'fatalityanims')}]
change_file('fatalityanims', {'fat_anims_backpull.sec': poses}, [(new_part(v, n, 'fatalityanims'), cube_part('fatalityanims', n)) for v, n, _, _ in parts(source, 'fatalityanims') if n in OWN])
def with_goro(file, function):
    def change(d): s = Script(d); s.replace_function(Script(cube_part(file, file.replace('_alt', '') + '.mko')), function); return s.bytes()
    return change
for name, function in ('dairou', b'backpull_fatality'), ('kenshi', b'kenshi_fatality'), ('subzero', b'subzero2_fatality'):
    for file in (name, name + '_alt'): change_file(file, {name + '.mko': with_goro(file, function)})

# ---- their chess pieces ----

def pieces(d):
    s, o = Script(d), Script(cube_part('mk_chess', 'board_game_config.mko')); table, more = s.defs[0], o.defs[0]
    first, rows = table[2], table[3]; assert s.string(s.names, table[0]) == o.string(o.names, more[0]) == b'board_piece_definition' and more[3] == rows + 2
    new = [u32(o.cells, 4 * (more[2] + 4 * r), 4) for r in range(rows, rows + 2)]
    for row in new: row[0] = s.add_string(s.text, o.string(o.text, row[0]))
    s.cells[4 * (first + 4 * rows):4 * (first + 4 * rows)] = struct.pack('<8I', *new[0], *new[1])
    for t in s.defs:
        if t[2] > first: t[2] += 8
    table[3] += 2; return s.bytes()
change_file('mk_chess', {'board_game_config.mko': pieces}, [(new_part(v, n, 'mk_chess'), cube_part('mk_chess', n)) for v, n, _, _ in parts(source, 'mk_chess') if n in ('mkc_goro.sec', 'mkc_shaokhan.sec')])

# ---- the select screen: the GameCube's, for 27, with the PS2's own pictures wherever it has the same one ----

flat = lambda item: item[0] & 0x3FFFFFFF == 2 and item[1].startswith((b'HEAD_', b'BODY_'))
size = lambda item: item[2][:8]
bodies = [(new_part('sec_body_' + n, 'body_%s.sec' % n, 'pselect'), cube_part('pselect', 'body_%s.sec' % n)) for n in ('goro_alt', 'shaokahn_alt')]
change_file('pselect', {n: with_more('pselect', n, flat) for n in ('pselect_art.sec', 'bg_pselect_art.sec')}, bodies)
TRIANGLE, B = 0x3F9, 0x3F7         # the buttons that go back
def screen(d):
    old, new = Section(d), Section(cube_part('screen_engine', 'scr_p_select.sec')); new.head = old.head
    items, before = [], b''
    for i in new.items:
        same, again, before = old.find(i[1]), i[1] == before, i[1]
        if i[1] == b'SCREEN': i[2] = events(i[2])
        elif i[1] != b'STRINGS' and same and (size(same) == size(i) or i[1].startswith(b'SCARECROW')) and not i[1].startswith(b'PS_FRAME'):      # the frame is wider
            if again: continue          # the GameCube keeps the alpha in a second picture of the same name
            i[2] = same[2]
        items.append(i)
    new.items = items
    back = old.find(b'PS2_TRIANGLE_BTN'); items.append([back[0], b'GC_B_BTN', back[2]])        # its name is too long to put into the screen
    return new.bytes()
def events(d):
    """Goes through the elements as tools/gamecube.c does and changes the button that goes back."""
    d = bytearray(d); seen = set()
    def element(base, at):
        w = lambda a: u32(d, base + a)[0]
        if at == 0 or (base, at) in seen or struct.pack('>I', w(at)) not in (b'OBJ ', b'GROP'): return
        seen.add((base, at)); list_of, inside = w(at + 16), w(at + 24)
        for i in range(w(list_of) if list_of else 0):
            e = w(list_of + 4 + 4 * i)
            if w(e) == B: put(d, base + e, TRIANGLE)
        for i in range(w(inside) if inside else 0): element(base, w(inside + 4 + 4 * i))
    first, count = u32(d, 8)[0], u32(d, 16)[0]
    for i in range(count):
        base = u32(d, first + 4 * i)[0]
        if base: element(base, u32(d, base + 12)[0])
    for cube, ps2 in (b'gc_minionCond_14', b'minionCond_14'), (b'GC_A_btn', b'Ps2_x_btn'), (b'press_start_XBOX', b'press_start_PS2'):       # the letters with this disc's buttons
        d = d.replace(cube + b'\0\0\0\0', ps2 + bytes(len(cube) + 4 - len(ps2)))
    return bytes(d)
change_file('screen_engine', {'scr_p_select.sec': screen})
every = re.search(r'const MkFileEntry\* const native_disc_files\[\] = \{(.*?), 0\};\n', listing); listing = listing.replace(every[0], '')
listing += 'const MkFileEntry* const native_disc_files[] = {%s, %s, 0};\n' % (every[1], ', '.join(f + '_file_table' for f in FIGHTERS))
open(GEN + '/src/runtime/mk_fileinfo_data.inc', 'w').write(listing)

# ---- sounds ----

for b in ('c_goro', 'c_shao_kahn', 'fighter_goro', 'fighter_sk'): open(os.path.join(DATA, 'sound', b + '.bank'), 'wb').write(read(BANKS, b + '.bank'))
def some_sounds(d, wanted):
    """A bank with only these of another's sounds, numbered from 0."""
    magic, waves, sounds, commands, ids = struct.unpack_from('<4s4I', d); assert magic == b'BNKG'
    w = 20; s = w + 16 * waves; c = s + 8 * sounds; n = c + 40 * commands; by = n + 2 * (ids + ids % 2); data = by + 64 * waves
    W, S, C, F, body, number = [], [], [], [], b'', {}
    for i in wanted:
        first, count = u32(d, s + 8 * (struct.unpack_from('<h', d, n + 2 * i)[0] - 1), 2); S.append(struct.pack('<2I', len(C), count))
        for k in range(first, first + count):
            command = bytearray(d[c + 40 * k:c + 40 * k + 40]); wave, what = u32(command, 0, 2)
            if what == 1:
                if wave not in number:
                    rate, sides, at, size = u32(d, w + 16 * wave, 4); number[wave] = len(W)
                    W.append(struct.pack('<4I', rate, sides, len(body), size)); F.append(d[by + 64 * wave:by + 64 * wave + 64]); body += d[data + at:data + at + sides * size]
                put(command, 0, number[wave])
            C.append(bytes(command))
    table = list(range(1, len(S) + 1)) + [0] * (len(S) % 2)
    return struct.pack('<4s4I', b'BNKG', len(W), len(S), len(C), len(S)) + b''.join(W + S + C) + struct.pack('<%dh' % len(table), *table) + b''.join(F) + body
open(os.path.join(DATA, 'sound', 'announcr_bosses.bank'), 'wb').write(some_sounds(read(BANKS, 'announcr.bank'), (103, 104, 136, 137)))
