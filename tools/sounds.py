"""Takes the PS2 disc's sound tables and sound banks apart for this build.
   sounds.py <SLUS_208.81> <MSLASSET.MS2> <MSLASSET.MS4> [bank names...]
Writes geninclude/src/game/sound_ps2.inc (the tables inside the PS2 program, which number sounds differently from the
GameCube source) and data/sound/<name>.bank (one bank with everything it plays, still in the PS2's own ADPCM)."""
import re, struct, sys, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/'
elf = open(sys.argv[1], 'rb').read()
BASE = 0xFFF00                                      # address - place in the file
I = lambda a, n: list(struct.unpack_from('<%di' % n, elf, a - BASE))
def text(a):
    o = a - BASE; return elf[o:elf.index(b'\0', o)].decode('latin1')

# Places in the USA disc's program.
SOUNDS, BANKS, MODES, RANDOM, VOLUMES = 0x515CF0, 0x4F9950, 0x4FB3A0, 0x56AFA0, 0x569F80
VOICE, HIT, PF_HIT, FOOT, FEET, PLAYERS = 0x4F94D0, 0x4F9680, 0x4F97A0, 0x4F9850, 0x4F9870, 0x4F98E0
banks = [(text(I(BANKS + 36 * i + 12, 1)[0]), elf[BANKS - BASE + 36 * i + 8]) for i in range(163)]
sounds = [struct.unpack_from('<4if2i', elf, SOUNDS - BASE + 28 * i) for i in range(7224)]
assert banks[0][0] == 'permanent' and banks[-1][0] == 'pf_fat_stomper' and sounds[0][:2] == (6, 0)

# The source's own numbers (GameCube) to this disc's. The same bank and the same place in it is the same sound.
src = open(R + 'game/src/game/sound_assets.c').read(); body = src[src.index('mk_sound_table['):]; body = body[:body.index('};')]
gc = [[float(x.strip().rstrip('f')) for x in m.split(',')] for m in re.findall(r'\{([^{}]*)\}', body)]
names = re.findall(r'"(\w+)"', open(R + 'geninclude/src/game/sound_bank_data.inc').read())[:136]
place = {(banks[s[0]][0], s[1]): i for i, s in enumerate(sounds)}
def same(bank, n):          # the end of fightfx1 is numbered 10 lower on the PS2; seen in the same functions of both programs
    if bank == 'fightfx1' and n >= 195: return n - 10 if n >= 210 else None
    if bank == 'announcr' and n >= 103: return n - 2 if 105 <= n < 136 else None       # two more names, and what they win with
    return n
to = [place.get((names[b], same(names[b], n)), -1) for b, n in ((int(g[0]), int(g[1])) for g in gc)]
to[0x1C06] = place['permanent', 11]          # the tune of the credits: another file there, the same call in both programs
# Tunes that the GameCube keeps in its jukebox. The PS2's own banks have them in the same order and with the same volumes.
for start, bank, n in (0x1BF8, 'music_boss_fight', 0), (0x1BFD, 'shell_music', 1), (0x1BFF, 'puzzle', 0):     # the Dragon King; character select and the arenas; Puzzle Kombat
    for k in range(2 if bank == 'shell_music' else 5):
        to[start + k] = place[bank, n + k]; assert round(sounds[to[start + k]][4], 3) == round(gc[start + k][4], 3)
# The arenas' music is one bank on the GameCube and one for each arena on the PS2, in the same order: 80 pieces, Yin Yang Island's last.
first = next(i for i, s in enumerate(sounds) if banks[s[0]][0] == 'music_tune_1')
jukebox = next(i for i, g in enumerate(gc) if names[int(g[0])] == 'shell_jukebox' and g[1] == 125)
for i in range(80):
    s = sounds[first + i]; assert banks[s[0]][0].startswith('music_tune_') and [*s[2:4], round(s[4], 3), *s[5:7]] == [*gc[jukebox + i][2:4], round(gc[jukebox + i][4], 3), *gc[jukebox + i][5:7]]
    to[jukebox + i] = first + i
# Goro and Shao Kahn are on the GameCube only: tools/bosses.py brings them over, with four banks of their own and one for what
# the announcer calls them. Their sounds are numbered after the PS2's.
def bring(numbers, name, active, own=False):
    for k, i in enumerate(numbers):
        to[i] = len(sounds); sounds.append((len(banks), k if own else int(gc[i][1]), *map(int, gc[i][2:4]), gc[i][4], *map(int, gc[i][5:7])))
    banks.append((name, active))
for name, active in ('c_shao_kahn', 26), ('c_goro', 27), ('fighter_goro', 26), ('fighter_sk', 27):
    bring([i for i, g in enumerate(gc) if names[int(g[0])] == name], name, active)
    if name == 'fighter_goro': boss_voices = [len(sounds) - 92]
boss_voices.append(len(sounds) - 92); bring((103, 104, 136, 137), 'announcr_bosses', 0, True)
groups = open(R + 'game/src/game/sound_groups.c').read()
roars = [[to[int(x, 16)] for x in re.findall(r'0x(\w+?)U?,', re.search(r'int rsr_vo_goro_%s_roar\[2\] = \{(.*?)\}' % n, groups, re.S)[1])] for n in ('short', 'medium', 'long')]
out = ['/* Made by tools/sounds.py from the PS2 disc. */']
out.append('static const short sound_from_source[%d] = {%s};' % (len(to), ','.join(map(str, to))))

def table(kind, name, at, n, step, last='', more=()):
    rows = []
    for i in range(n):
        a, c = I(at + step * i, 2)
        if c: out.append('static int %s_%d[] = {%s};' % (name, i, ', '.join(map(str, I(a, c)))))
        rows.append('{%s, %d%s}' % ('%s_%d' % (name, i) if c else '0', c, last))
    for i, a in enumerate(more):
        out.append('static int %s_%d[] = {%s};' % (name, n + i, ', '.join(map(str, a)))); rows.append('{%s_%d, %d%s}' % (name, n + i, len(a), last))
    out.append('%s %s[%d] = {\n    %s\n};' % (kind, name, len(rows), ',\n    '.join(rows)))
table('static SoundCallTable', 'voice_call_table', VOICE, 23, 8); table('static SoundCallTable', 'hit_call_table', HIT, 19, 8)
table('static SoundCallTable', 'pf_hit_call_table', PF_HIT, 19, 8); table('static SoundCallTable', 'foot_call_table', FOOT, 3, 8)
table('RandomSoundRequest', 'random_sound_request', RANDOM, 178, 12, ', 0', roars)
f = I(FEET, 28); out.append('int mk_foot_sound_table[7][4] = {%s};' % ', '.join('{%s}' % ', '.join(map(str, f[4*i:4*i+4])) for i in range(7)))
out.append('int mk_plyr_sound_table[28] = {%s};' % ', '.join(map(str, I(PLAYERS, 26) + boss_voices)))
v = struct.unpack_from('<' + 'fi' * 12, elf, VOLUMES - BASE)
out.append('SoundSubgroupVolume subgroup_volume[12] = {%s};' % ', '.join('{%.4ff, %d}' % (v[2*i], v[2*i+1]) for i in range(12)))
out.append('SoundEntry mk_sound_table[%d] = {\n%s\n};' % (len(sounds), '\n'.join('    {%d, %d, %d, %d, %.4ff, %d, %d},' % s for s in sounds)))
out.append('static SoundBankData sbank_data[%d] = {\n%s\n};' % (len(banks), '\n'.join('    {0, 0, %d, {0, 0, 0}, "%s", {{0, 0, 0}, 0}, %d},' % (b[1], b[0], i) for i, b in enumerate(banks))))
out.append('LoadedSoundBank loaded_sbank_data[29] = {%s};' % ', '.join(['{-1, 0}'] * 29))
modes = []
for i in range(15):
    a, n, how, keep, nm = I(MODES + 20 * i, 5); nm = text(nm)
    items = I(a, 2 * n)
    if nm in ('shell_sounds_bank_list', 'in_game_sounds_bank_list'): items += [len(banks) - 1, 28]; n += 1      # and a place more
    out.append('static unsigned int %s[] = {%s};' % (nm, ', '.join('0x%X' % (x & 0xFFFFFFFF) for x in items))); modes.append('{%s, %d, %d, %d, "%s"}' % (nm, n, how, keep, nm))
out.append('static SoundBankLoadMode bank_load_table[15] = {\n    %s\n};' % ',\n    '.join(modes))
open(R + 'geninclude/src/game/sound_ps2.inc', 'w').write('\n'.join(out) + '\n')
print(len(to), 'source sounds,', to.count(-1), 'are not on this disc')

# Banks.
b = open(sys.argv[2], 'rb').read(); ms4 = open(sys.argv[3], 'rb')
n, end = struct.unpack_from('<2I', b, 4); T = [struct.unpack_from('<3I', b, 24 + 12 * i) for i in range(n)]
waves = {t[0]: t for t in T if t[0] >> 28 == 2}
z = b[:end + 12]; files = [x.decode()[:-4] for x in z[z.rfind(b'announcr.mst'):].split(b'\0') if x.endswith(b'.mst')]
assert files[-1] == 'shell_music'
where = dict(zip(files, [t for t in T if t[0] >> 28 == 0 and t[2]]))
os.makedirs(R + 'data/sound', exist_ok=True)
for name in sys.argv[4:] or files:
    t = where[name]; d = b[t[1]:t[1] + t[2]]
    ver, flags, nw, ns, ni, _ = struct.unpack_from('<2I4H', d); p = struct.unpack_from('<5I', d, 16)
    assert ver == 11
    data, W, S, C, number = b'', [], [], [], {}
    for i in range(nw):
        w = struct.unpack_from('<9I', d, p[0] + 36 * i); number.setdefault(w[2], i)
        if w[5]:                                    # music: left and right in turns, blocks of 32 KB of which only part is used
            ms4.seek(w[4]); s = ms4.read(w[5]); blocks = w[5] // 0x8000; left = right = b''
            for k in range(blocks):
                u = w[6] if k < blocks - 1 else w[7] or w[6]; left += s[0x8000*k:0x8000*k+u]; right += s[0x8000*k+u:0x8000*k+2*u]
            ch, size, body = 2, len(left), left + right
        else:
            _, o, whole = waves[w[2]]; _, _, ch, rate, size = struct.unpack_from('<5I', b, o)
            assert whole == 20 + ch * size; body = b[o + 20:o + 20 + ch * size]
            if ch == 2: body = b''.join(body[k:k + 16] for side in (0, 16) for k in range(side, len(body), 32))     # 16 bytes of one, 16 of the other
        W.append(struct.pack('<4I', w[3], ch, len(data), size)); data += body
    at = 0
    for i in range(ns):
        k = struct.unpack_from('<4I', d, p[2] + 16 * i)[2]; S.append(struct.pack('<2I', at, k))
        for j in range(at, at + k):
            c = struct.unpack_from('<iibBh5ihhi', d, p[3] + 40 * j)
            C.append(struct.pack('<8i2hi', number[c[0] & 0xFFFFFFFF] if c[2] == 1 else c[0], c[2], c[3], c[4], c[5], c[6], c[8], c[9], *c[10:]))
        at += k
    ids = d[p[4]:p[4] + 2 * ni] + bytes(2 * ni & 2)
    open(R + 'data/sound/%s.bank' % name, 'wb').write(struct.pack('<4s4I', b'BANK', nw, ns, len(C), ni) + b''.join(W) + b''.join(S) + b''.join(C) + ids + data)
