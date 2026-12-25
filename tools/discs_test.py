"""Checks tools/discs.py with small made-up discs that hold no part of any game."""
import os, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import discs

def pak(names):
    text = b''; rows = b''; body = b''
    for n in names: rows += struct.pack('<3I', len(text), 20 + len(body), 4); text += b'art\\' + n.encode() + b'\0'; body += b'DATA'
    return struct.pack('<5I', 0, 0, len(names), 20 + len(body), len(text)) + body + rows + text
def iso(files):
    """One folder deep is enough here."""
    def row(name, at, size, folder): n = name.encode(); r = struct.pack('<BBI4xI4x7xB6xB', 0, 0, at, size, 2 * folder, len(n)) + n; r += bytes(len(r) & 1); return bytes([len(r)]) + r[1:]
    tops = {}
    for n, d in files.items(): top, _, rest = n.rpartition('/'); tops.setdefault(top, []).append((rest, d))
    at = 18 + len(tops); body = b''; tables = {}
    for top, inside in tops.items():
        t = b''
        for n, d in inside: t += row(n + ';1', at + len(body) // 2048, len(d), 0); body += d + bytes(-len(d) % 2048)
        tables[top] = t
    places = {top: 18 + i for i, top in enumerate(tops)}; tables[''] += b''.join(row(t, places[t], 2048, 1) for t in tops if t)
    head = b'\1CD001' + bytes(150) + row('\0', places[''], 2048, 1)
    return bytes(16 * 2048) + head + bytes(4096 - len(head)) + b''.join(tables[t] + bytes(2048 - len(tables[t])) for t in tops) + body
def cube(files, packed=False):
    dol = bytes(0x90) + struct.pack('>I', 0) + bytes(0x100 - 0x94); names = b''; rows = b''; body = b''; start = 0x4000; n = 1; tree = {}
    for f, d in files.items(): top, _, rest = f.rpartition('/'); tree.setdefault(top, []).append((rest, d))
    for top, inside in tree.items():
        rows += struct.pack('>3I', 1 << 24 | len(names), 0, n + 1 + len(inside)); names += top.encode() + b'\0'; n += 1 + len(inside)
        for f, d in inside: rows += struct.pack('>3I', len(names), start + len(body), len(d)); names += f.encode() + b'\0'; body += d
    table = struct.pack('>3I', 1 << 24, 0, n) + rows + names
    head = bytearray(start); head[:6] = b'TEST01'; head[0x1C:0x20] = b'\xC2\x33\x9F\x3D'; head[0x420:0x42C] = struct.pack('>3I', 0x500, 0x1000, len(table)); head[0x500:0x600] = dol; head[0x1000:0x1000 + len(table)] = table
    whole = bytes(head) + body
    if not packed: return whole
    whole += bytes(-len(whole) % 0x800); blocks = [whole[i:i + 0x800] for i in range(0, len(whole), 0x800)]; used = [any(b) for b in blocks]
    return (b'CISO' + struct.pack('<I', 0x800) + bytes(used)).ljust(0x8000, b'\0') + b''.join(b for b in blocks if any(b))

def main():
    ran = 0
    def says(what, file, *words, kind=None, **needs):
        nonlocal ran; ran += 1
        try: k, d = discs.open_game(file); gone = discs.missing(k, d, **needs); got = f'{k} {gone}'
        except discs.Problem as e: k, got = None, str(e)
        assert k == kind and all(w in got for w in words), f'{what}: {got}'
        if k: d.close()
    with tempfile.TemporaryDirectory() as t:
        def put(name, data): f = os.path.join(t, name); os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'wb').write(data); return f
        ps2 = {'MKDA.PAK': pak(['mk_chess.ssf', 'scorpion.ssf']), 'SNDSPS2/A.MS2': b'sound'}
        needs = dict(loose=['SNDSPS2/A.MS2'], packed=['scorpion.ssf'])
        good = put('ps2.iso', iso(ps2)); says('image', good, '[]', kind='ps2', **needs)
        says('a packed file is missing', good, 'jade.ssf (inside MKDA.PAK)', kind='ps2', packed=['jade.ssf'])
        says('a loose file is missing', good, "'MOVIEPS2/B.SFD'", kind='ps2', loose=['MOVIEPS2/B.SFD'])
        for n, d in ps2.items(): put('mine/The Game/' + n.lower(), d)
        says('a folder above the game, in small letters', os.path.join(t, 'mine'), '[]', kind='ps2', **needs)
        says('Deadly Alliance', put('da.iso', iso({'MKDA.PAK': pak(['tymight.ssf'])})), kind='deadly-alliance')
        says('Armageddon, which has some of the others\' files', put('a.iso', iso({'MKDA.PAK': pak(['kart.ssf', 'mk_chess.ssf'])})), kind='armageddon')
        says('another PS2 game', put('other.iso', iso({'GAME.DAT': b'x'})), 'none of the games')
        says('cut short', put('short.iso', iso(ps2)[:21 * 2048 + 2]), 'A.MS2 (cut short)', kind='ps2', **needs)
        says('cut off at the start', put('shorter.iso', iso(ps2)[:20 * 2048 + 10]), 'damaged')
        gc = {'art/mk_chess.ssf': b'chess', 'art/goro.ssf': b'goro', 'sndsgc/a.msg': b'sound'}; needs = dict(loose=['sys/main.dol', 'files/art/goro.ssf', 'files/sndsgc/a.msg'])
        for name, packed in ('gc.iso', False), ('gc.ciso', True):
            f = put(name, cube(gc, packed)); says(name, f, '[]', kind='gamecube', **needs); assert discs.open_game(f)[1].whole('files/ART/Goro.SSF') == b'goro'
        says('another GameCube game', put('gc2.iso', cube({'art/x.ssf': b'x'})), 'not Mortal Kombat: Deception')
        for n, d in gc.items(): put('dolphin/files/' + n, d); put('rebuilder/' + n, d)
        says('no main program', os.path.join(t, 'dolphin'), 'sys/main.dol')
        put('dolphin/sys/main.dol', b'x'); put('rebuilder/&&systemdata/Start.dol', b'x')
        for f in 'dolphin', 'rebuilder': says(f, os.path.join(t, f), '[]', kind='gamecube', **needs)
        try: discs.check(*discs.open_game(os.path.join(t, 'dolphin'))); assert 0
        except discs.Problem as e: assert 'USA version' in str(e)
        says('not a disc', put('notes.txt', b'hello'), 'not a disc image'); says('nothing there', os.path.join(t, 'no'), 'there is no file')
        os.makedirs(os.path.join(t, 'empty')); says('an empty folder', os.path.join(t, 'empty'), 'none of the games')
    print(f'discs: {ran} checks passed')

if __name__ == '__main__': main()
