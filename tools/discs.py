#!/usr/bin/env python3
"""Opens the player's games: a disc image, or a folder with a disc's files already taken out.

    discs.py GAME...      says which game each is, and what is missing from it

A game is known by the files in it and never by a hash, so a disc that was changed or repacked works as long as the files the
port reads are there. Only the main program has to be laid out as on the USA disc, because tables are read from fixed places in it."""
import os, re, struct, subprocess, sys

TITLES = {'gamecube': 'Mortal Kombat: Deception for the GameCube', 'ps2': 'Mortal Kombat: Deception for the PS2',
          'deadly-alliance': 'Mortal Kombat: Deadly Alliance for the PS2', 'armageddon': 'Mortal Kombat: Armageddon for the PS2'}
IMAGES = ('.iso', '.gcm', '.ciso', '.rvz')
# For a PS2 game: a file in its MKDA.PAK that only this one has, its main program, and how that is laid out, see layout()
PS2_GAMES = {'ps2': ('mk_chess.ssf', 'SLUS_208.81', (0x100008, 0x100, 0x100000, 5071488)), 'deadly-alliance': ('tymight.ssf', 'SLUS_204.23', (0x100008, 0x100, 0x100000, 3186688)), 'armageddon': ('kart.ssf', 'SLUS_214.10', (0x100008, 0x100, 0x100000, 5561984))}
GAMECUBE_PROGRAM = (256, 9696, 3043264, 3043296, 3043328, 3260576, 3827040, 3829536, 2147496192, 2147505632, 2150539200, 2150539232, 2150539264, 2150756512, 2152790080, 2152798112, 9440, 3033568, 32, 32, 217248, 566464, 2496, 13568, 2151322976, 1488780, 2147496276)

class Problem(Exception):
    """What is wrong, in words for the player."""

def slashes(name): return name.replace('\\', '/').strip('/').split(';')[0].lower()

class Disc:
    """Files by name, whatever case the names are in. As in one long image, each has a place, and read() takes any part."""
    def __init__(self, name): self.name = name; self.files = {}         # small name -> place, size
    def has(self, name): return slashes(name) in self.files
    def find(self, name):
        if not self.has(name): raise Problem(f'{name} is missing from {self.name}')
        return self.files[slashes(name)]
    def cut(self, name): at, size = self.find(name); return size > 0 and not self.read(at + size - 1, 1)
    def whole(self, name):
        data = self.read(*self.find(name))
        if len(data) != self.find(name)[1]: raise Problem(f'{name} is cut short in {self.name}')
        return data
    def copy(self, name, to):
        at, left = self.find(name)
        with open(to, 'wb') as out:
            while left:
                block = self.read(at, min(left, 1 << 24))
                if not block: raise Problem(f'{name} is cut short in {self.name}')
                out.write(block); at += len(block); left -= len(block)
    def close(self):
        f = getattr(self, 'f', None) or getattr(self, 'open', None)
        if f: f.close()
    def copy_all(self, names, folder):
        for n in names: self.copy(n, os.path.join(folder, os.path.basename(n)))

class Folder(Disc):
    def __init__(self, folder):
        super().__init__(os.path.basename(folder.rstrip('/\\')) or folder); self.parts = []; at = 0; self.open = None
        for here, _, names in os.walk(folder):
            for n in sorted(names):
                file = os.path.join(here, n)
                if n.startswith('._') or not os.path.isfile(file): continue
                size = os.path.getsize(file); self.files[slashes(os.path.relpath(file, folder))] = at, size; self.parts.append((at, size, file)); at += size + 1
            if len(self.parts) > 50000: raise Problem(f'{self.name} holds far more than one game; choose the folder of the game itself')
        self.starts = [p[0] for p in self.parts]
    def read(self, at, size):
        from bisect import bisect_right
        start, length, file = self.parts[bisect_right(self.starts, at) - 1]
        if not self.open or self.open.name != file:
            if self.open: self.open.close()
            self.open = open(file, 'rb')
        self.open.seek(at - start); return self.open.read(size)
    def from_(self, name):
        """The player may have chosen the folder above the game's own: go down to the one where `name` is."""
        tops = sorted({n[:-len(name)] for n in self.files if n == slashes(name) or n.endswith('/' + slashes(name))}, key=len)
        if not tops: return False
        self.files = {n[len(tops[0]):]: v for n, v in self.files.items() if n.startswith(tops[0])}; return True

class Iso(Disc):
    """An ISO 9660 image, as PS2 discs are."""
    def __init__(self, file):
        super().__init__(os.path.basename(file)); self.f = open(file, 'rb'); d = self.read(16 * 2048, 2048)
        def go(at, size, path, deep):
            d = self.read(at * 2048, size); i = 0
            while i + 33 < len(d):
                if d[i] == 0: i = (i // 2048 + 1) * 2048; continue
                n = d[i + 33:i + 33 + d[i + 32]]; place, long = struct.unpack_from('<I4xI', d, i + 2)
                if n not in (b'\0', b'\1'):
                    n = path + n.split(b';')[0].decode('latin1').lower()
                    if not d[i + 25] & 2: self.files[n] = place * 2048, long
                    elif deep < 8: go(place, long, n + '/', deep + 1)
                i += d[i]
        go(*struct.unpack_from('<I4xI', d, 156 + 2), '', 0)
    def read(self, at, size): self.f.seek(at); return self.f.read(size)

class GameCube(Disc):
    """A GameCube image, plain or as .ciso, where empty blocks are left out. The files are under files/, as other tools take them out."""
    def __init__(self, file):
        super().__init__(os.path.basename(file)); self.f = open(file, 'rb'); self.block = 0
        head = self.f.read(0x8000)
        if head[:4] == b'CISO':
            self.block, = struct.unpack_from('<I', head, 4); self.at = {}
            for i, used in enumerate(head[8:]):
                if used: self.at[i] = 0x8000 + len(self.at) * self.block
        head = self.read(0, 0x440)
        self.id = head[:6].decode('latin1'); dol, fst, size = struct.unpack_from('>3I', head, 0x420)
        d = self.read(dol, 0x100); self.files['sys/main.dol'] = dol, dol_size(d)
        table = self.read(fst, size); count, = struct.unpack_from('>I', table, 8); names = 12 * count; ends = [(count, 'files/')]
        for i in range(1, count):
            while i >= ends[-1][0]: ends.pop()
            kind, at, long = struct.unpack_from('>3I', table, 12 * i); n = names + (kind & 0xFFFFFF)
            n = ends[-1][1] + table[n:table.index(b'\0', n)].decode('latin1').lower()
            if kind >> 24: ends.append((long, n + '/'))
            else: self.files[n] = at, long
    def read(self, at, size):
        if not self.block: self.f.seek(at); return self.f.read(size)
        out = []
        while size:
            i, inside = divmod(at, self.block); n = min(size, self.block - inside)
            if i in self.at: self.f.seek(self.at[i] + inside); d = self.f.read(n)
            else: d = bytes(n)
            out.append(d); at += n; size -= n
            if len(d) < n: break
        return b''.join(out)

class Packed(Disc):
    """An .rvz, which decomp-toolkit reads."""
    def __init__(self, file, dtk):
        super().__init__(os.path.basename(file)); self.file, self.dtk = file, dtk
        if not dtk or not os.path.exists(dtk): raise Problem(f'{self.name}: the reader for .rvz files is not there yet')
        said = subprocess.run([dtk, 'vfs', 'ls', '-r', '-s', file + ':'], capture_output=True, text=True, encoding='utf-8', errors='replace')
        if said.returncode: raise Problem(f'{self.name} cannot be read')
        for l in said.stdout.splitlines():
            n = l.split('|')[-1].strip() if '|' in l else l.strip()
            if n and not n.endswith('/'): self.files[slashes(n)] = n, None
    def whole(self, name):
        import tempfile
        with tempfile.TemporaryDirectory() as t: self.copy(name, os.path.join(t, 'x')); return open(os.path.join(t, 'x'), 'rb').read()
    def cut(self, name): return False        # an incomplete .rvz fails when it is read
    def copy(self, name, to): self.take([name], to)
    def copy_all(self, names, folder): self.take(names, folder)
    def take(self, names, to):
        if subprocess.run([self.dtk, 'vfs', 'cp', '-q', '--no-decompress', *(f'{self.file}:{self.find(n)[0]}' for n in names), to], stdout=subprocess.DEVNULL).returncode: raise Problem(f'{self.name} cannot be read')

def dol_size(d):
    words = struct.unpack_from('>54I', d); return max(a + n for a, n in zip(words[:18], words[36:54]))

def packed_files(disc):
    """The files inside a PS2 game's MKDA.PAK: name -> place, size."""
    try:
        pak, _ = disc.find('MKDA.PAK'); count, at, text = struct.unpack_from('<3I', disc.read(pak, 20), 8)
        index = disc.read(pak + at, 12 * count + text); names = {}
        for i in range(count):
            n, start, size = struct.unpack_from('<3I', index, 12 * i); n += 12 * count
            names[index[n:index.index(b'\0', n)].decode('latin1').split('\\')[-1].lower()] = pak + start, size
        return names
    except (struct.error, ValueError): raise Problem(f'MKDA.PAK in {disc.name} is damaged')

def layout(program):
    """How a main program is laid out: the same numbers mean that its tables are in the same places."""
    if program[:4] == b'\x7fELF':       # where it starts, then place in the file, address and size of each part
        start, at = struct.unpack_from('<2I', program, 24); parts = (struct.unpack_from('<6I', program, at + 32 * i) for i in range(*struct.unpack_from('<H', program, 44)))
        return start, *(n for p in parts if p[0] == 1 and p[4] for n in (p[1], p[2], p[4]))
    return tuple(n for n in struct.unpack_from('>57I', program) if n)       # places, addresses and sizes of its parts, and where it starts

def open_game(file, dtk=None):
    """-> which of the games it is, and its files. An archive has to be unpacked first."""
    file = os.path.abspath(os.path.expanduser(file)); name = os.path.basename(file)
    try:
        if os.path.isdir(file):
            disc = Folder(file)
            if disc.from_('MKDA.PAK'): return ps2_game(disc), disc
            if disc.from_('sys/main.dol'): pass
            elif disc.from_('&&systemdata/start.dol'):          # as GCRebuilder takes them out
                disc.files = {'sys/main.dol' if n == '&&systemdata/start.dol' else 'files/' + n: v for n, v in disc.files.items()}
            elif any(re.search(r'(^|/)(art/goro\.ssf|sndsgc/)', n) for n in disc.files): raise Problem(f'{name} has the GameCube game\'s files, but not its main program, sys/main.dol')
            else: raise Problem(f'none of the games is in the folder {name}')
            return gamecube_game(disc), disc
        if not os.path.isfile(file): raise Problem(f'there is no file {file}')
        with open(file, 'rb') as f: head = f.read(0x20); f.seek(0x8000); more = f.read(0x20); f.seek(16 * 2048 + 1); iso = f.read(5)
        if head[:3] == b'RVZ' or head[:3] == b'WIA': disc = Packed(file, dtk); return gamecube_game(disc), disc
        if (more if head[:4] == b'CISO' else head)[0x1C:0x20] == b'\xC2\x33\x9F\x3D': disc = GameCube(file); return gamecube_game(disc), disc
        if iso == b'CD001': disc = Iso(file); return ps2_game(disc), disc
    except (struct.error, IndexError, ValueError, RecursionError): raise Problem(f'{name} is damaged or incomplete')
    except OSError as e: raise Problem(f'{name} cannot be read ({e.strerror})')
    raise Problem(f'{name} is not a disc image the builder knows')

def gamecube_game(disc):
    if disc.has('files/art/mk_chess.ssf'): return 'gamecube'
    raise Problem(f'{disc.name} is a GameCube game, but not Mortal Kombat: Deception' if any(n.startswith('files/') for n in disc.files) else f'{disc.name} has no files of the GameCube game')

def ps2_game(disc):
    if not disc.has('MKDA.PAK'): raise Problem(f'none of the games is in {disc.name}')
    names = packed_files(disc)
    for kind in ('armageddon', 'ps2', 'deadly-alliance'):
        if PS2_GAMES[kind][0] in names: return kind
    raise Problem(f'{disc.name} is not one of the games the port can use')

def missing(kind, disc, loose=(), packed=()):
    """What the port needs from this game and does not find, in words. `loose` are files on the disc, `packed` those in MKDA.PAK."""
    out = [n if not disc.has(n) else n + ' (cut short)' for n in loose if not disc.has(n) or disc.cut(n)]
    if kind in PS2_GAMES:
        have = packed_files(disc); out += [f'{n} (inside MKDA.PAK)' for n in packed if n not in have]
        if disc.has('MKDA.PAK'):
            at, size = disc.find('MKDA.PAK'); out += [f'{n} (inside MKDA.PAK, which is cut short)' for n in packed if n in have and sum(have[n]) > at + size]
    return out

def program(kind, disc):
    """The main program, if its tables are where the port reads them."""
    name, want = ('sys/main.dol', GAMECUBE_PROGRAM) if kind == 'gamecube' else PS2_GAMES[kind][1:]
    if not disc.has(name): raise Problem(f'{disc.name}: the main program, {name}, is missing' + ('' if kind == 'gamecube' else '. Is this the USA version?'))
    data = disc.whole(name)
    try: fits = layout(data) == want
    except struct.error: fits = False
    if not fits: raise Problem(f'{disc.name}: the main program is from another version of the game. The port needs the one of the USA version')
    return data

def check(kind, disc, loose=(), packed=()):
    """Stops with the names of all missing files, or gives the main program back."""
    gone = missing(kind, disc, loose, packed)
    if gone: raise Problem(f'{TITLES[kind]}, in {disc.name}, lacks {len(gone)} of the files the port needs: ' + ', '.join(gone[:8]) + (f' and {len(gone) - 8} more' if len(gone) > 8 else ''))
    return program(kind, disc)

if __name__ == '__main__':
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, root); import setup
    if len(sys.argv) < 2: sys.exit(__doc__)
    bad = 0
    for file in sys.argv[1:]:
        try: kind, disc = open_game(file, setup.DTK); check(kind, disc, *setup.needs(kind)); print(f'{file}: {TITLES[kind]}, complete')
        except Problem as e: print(f'{file}: {e}'); bad = 1
    sys.exit(bad)
