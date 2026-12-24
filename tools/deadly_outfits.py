"""The outfits of six fighters who are in Deadly Alliance too, for tools/deadly_alliance.py: each brought into the shape Deception's own have.
A fighter there and here has the same bones under the same numbers; only those of loose cloth differ, and src/outfits.c sets them up."""
import math, struct
# file; its name on the character select, and the pictures in PSELART.SSF (section, first of a pair); in the program, the table of its loose cloth and its rows; the picture that takes the bruises, for both colours
OUTFITS = [
    ('rayden', 'RAIDEN_1', (1, 4), 0x3658A0, 22, 'rd_bruise', 'rd_bruise'), ('alt_rayden', 'RAIDEN_2', (12, 0), 0x365C10, 28, 'rd_bruise', 'rd_bruise'),
    ('scorpion', 'SCORPION_1', (0, 45), 0x361B80, 3, 'sc_face', 'sc_face'), ('alt_scorpion', 'SCORPION_2', (14, 0), 0x361B80, 3, 'alt_face', 'alt_face'),
    ('subzero', 'SUBZERO_1', (0, 47), 0x366070, 10, 'SZ_HEAD', 'SZ_HEAD'), ('alt_subzero', 'SUBZERO_2', (18, 0), 0x366070, 10, 'altSZ_face', 'altSZ_face'),
    ('limei', 'LIMEI_1', (0, 67), 0x362C20, 27, 'lm_face', 'APLM_face'), ('alt_limei', 'LIMEI_2', (9, 0), 0x363060, 30, 'lmface_256', 'APALTLM_face'),
    ('blind', 'KENSHI_1', (0, 49), 0x361C00, 11, 'HI-FACE', 'HI-FACE'), ('alt_blind', 'KENSHI_2', (2, 0), 0x361DC0, 30, 'blindALT_face', 'blindALT_face'),
    ('drunkenfighter', 'BORAICHO_1', (1, 8), 0x364C60, 35, 'BRC_head', 'APBRC_head'), ('alt_drunkenfighter', 'BORAICHO_2', (10, 0), 0x3651E0, 11, 'AltBRC_head', 'APAltBRC_head')]
NUMBERS = 0x7D00                    # of the sections: no other has them
MATERIAL = struct.pack('<I', 0x895303)
# where each of the fifteen parts that can come off begins, as in limb_root_bids (mk_obj.c)
LIMBS = [0x1010, 0x1019, 0x1015, 0x1011, 0x1018, 0x1014, 0x100F, 0x1008, 0x1005, 0x1002, 0x1007, 0x1004, 0x1001, 0x1000, 0x1003]
TORSO, PELVIS = 14, 13
HANGS_ON = {12: 13, 9: 13, 11: 12, 10: 11, 8: 9, 7: 8, 3: 14, 6: 14, 0: 14, 2: 3, 1: 2, 5: 6, 4: 5}

def convert(tool, load, program):       # -> what goes into outfits.ssf: for each outfit both colours, then the pictures of the character select
    new = tool.NEW
    chunk = lambda kind, x: struct.pack('<3I', kind, len(x), new) + x
    def split(b):
        out, o = [], 0
        while o + 12 <= len(b): kind, size = struct.unpack_from('<2I', b, o); out.append((kind, b[o + 12:o + 12 + size])); o += 12 + size
        return out
    name = lambda picture: struct.pack('<I', new) + picture[1:1 + picture[0]] + b'\0'        # as a model's material has it
    def skeleton(frames):               # -> each bone's number, parent, turn and place, and the order its corners count them in
        parts = split(frames); count, = struct.unpack_from('<I', parts[0][1]); world, ids, order = [], [], []
        for i in range(count):
            f = struct.unpack_from('<12fi', parts[0][1], 4 + 56 * i); m, t, parent = f[:9], f[9:12], f[12]
            if parent >= 0:
                M, T = world[parent]
                m, t = [sum(m[3 * a + k] * M[3 * k + b] for k in range(3)) for a in range(3) for b in range(3)], [sum(t[k] * M[3 * k + b] for k in range(3)) + T[b] for b in range(3)]
            world.append((m, t)); extra = [x for kind, x in split(parts[1 + i][1]) if kind == 0x11E]
            number, nodes = struct.unpack_from('<4x2i', extra[0]) if extra else (None, 0)
            ids.append((number, parent))
            if nodes: order = [struct.unpack_from('<i', extra[0], 20 + 12 * k)[0] for k in range(nodes)]
        return world, ids, order
    def costume(x):
        """One shape of all its parts, as each Deception outfit is, and every triangle under the number of the part of the body it goes with, so that it can come off with it."""
        parts = split(split(tool.chunks(x[8:]))[0][1]); shapes = split(parts[2][1])[1:]; atomic = next(x for kind, x in parts if kind == 0x14)
        world, ids, order = skeleton(parts[1][1]); frame = {number: i for i, (number, _) in enumerate(ids) if number is not None}; at = [world[frame[n]][1] for n in order]
        def limb(number):
            while number not in LIMBS:
                if number is None or number == -1 or ids[frame[number]][1] < 0: return TORSO
                number = ids[ids[frame[number]][1]][0]
            return LIMBS.index(number)
        limbs = [limb(n) for n in order]; places, normals, flat, corners, bones, shares, materials, flags = [], [], [], [], [], [], [], 0
        for _, shape in shapes:
            inside = split(shape); s = inside[0][1]; f, triangles, count, _ = struct.unpack_from('<4I', s); o, first, first_material = 16, len(places), len(materials); flags |= f & 0xFFFF
            assert not f & 8 and f >> 16 & 255 == 1
            flat += [s[o + 8 * i:o + 8 * i + 8] for i in range(count)]; o += 8 * count
            corners += [(a + first, b + first, c + first, m + first_material) for a, b, c, m in struct.iter_unpack('<4H', s[o:o + 8 * triangles])]; o += 8 * triangles + 24
            places += [s[o + 12 * i:o + 12 * i + 12] for i in range(count)]; o += 12 * count
            normals += [s[o + 12 * i:o + 12 * i + 12] for i in range(count)]; assert o + 12 * count == len(s)
            materials += [m for kind, m in split(inside[1][1]) if kind == 7]
            skin = next(x for kind, x in split(inside[2][1]) if kind == 0x116); to = []
            for b in range(skin[0]):    # each part counts the bones it uses in its own way; where they are tells which they are
                m = struct.unpack_from('<16f', skin, 4 + 20 * count + 68 * b + 4); place = [-sum(m[12 + k] * m[4 * a + k] for k in range(3)) for a in range(3)]
                near = [i for i, p in enumerate(at) if math.dist(p, place) < 1e-3]; to.append(b if b in near and len(shapes) == 1 else near[0])
            for i in range(count):
                which, much = skin[4 + 4 * i:8 + 4 * i], struct.unpack_from('<4f', skin, 4 + 4 * count + 16 * i)
                most = sorted(((w, to[b]) for w, b in zip(much, which) if w > 0.03), reverse=True)[:3]; whole = sum(w for w, _ in most)
                most = [(w / whole, b) for w, b in most] + [(0.0, 0)] * (4 - len(most)); bones.append(bytes(b for _, b in most)); shares.append(struct.pack('<4f', *(w for w, _ in most)))
        made, out, count, depth, pieces, triangles = {}, [], {}, [], [], []
        for a, b, c, m in corners:
            pull = {}
            for v in (a, b, c):
                for bone, w in zip(bones[v], struct.unpack('<4f', shares[v])): pull[limbs[bone]] = pull.get(limbs[bone], 0) + w
            hangs = [(w, limbs[b]) for v in (a, b, c) for b, w in zip(bones[v], struct.unpack('<4f', shares[v])) if w > 0 and order[b] & 0x2000]
            key = max(hangs)[1] if hangs else max(pull, key=pull.get), m        # loose cloth stays with what it hangs from
            if key not in made:         # ten for each part, the last of which are its wounds
                part = key[0]; k = count[part] = count.get(part, -1) + 1; made[key] = len(out); pieces.append(part); x = materials[m]; i = x.index(MATERIAL) + 12
                before, = struct.unpack_from('<I', x, i + 4); now = (part + 1) * 10 + min(k, {TORSO: 5, PELVIS: 6}.get(part, 7))
                if before: depth.append((len(out), before))
                out.append(x[:i + 4] + struct.pack('<I', now) + x[i + 8:])
            triangles.append((a, b, c, made[key]))
        # Each part that can come off has bones of its own: copies of those it shares with the part it hangs on. The first is the one the game moves.
        above = {n: ids[ids[frame[n]][1]][0] for n in order}; up = lambda n: [n] + (up(above[n]) if above[n] in frame and above[n] != -1 else [])
        trees, tops = {}, {}
        for part in (PELVIS, TORSO, 12, 11, 10, 9, 8, 7, 3, 2, 1, 6, 5, 4, 0):
            used = {LIMBS[part]} | {n for n, l in zip(order, limbs) if l == part} | {order[b] for a, c, d, m in triangles if pieces[m] == part for v in (a, c, d) for b, w in zip(bones[v], struct.unpack('<4f', shares[v])) if w > 0}
            ways = [up(n) for n in used]; top = next(n for n in ways[0] if all(n in w for w in ways)); on = trees.get(HANGS_ON.get(part), ())
            while above[top] in frame and above[top] != -1 and above[top] not in on: top = above[top]
            trees[part] = {n for w in ways for n in w[:w.index(top)] + [top]} if all(top in w for w in ways) else set(); tops[part] = top
        first = {n: limbs[i] if n & 0x2000 else next(part for part in trees if n in trees[part]) for i, n in enumerate(order)}
        listing, where = [], {}
        def write(part, n, more):
            inside = [(part, k) for k in order if k in trees[part] and k != tops[part] and above[k] == n] + [(k, tops[k]) for k in trees if HANGS_ON.get(k) == part and above[tops[k]] == n]
            where[part, n] = len(listing); listing.append((part << 16 | (0 if first[n] == part else 0x8000) | n, (2 if more else 0) | (0 if inside else 1)))
            for i, (k, b) in enumerate(inside): write(k, b, i + 1 < len(inside))
        roots = [part for part in trees if above[tops[part]] not in trees.get(HANGS_ON.get(part), ())]
        for i, part in enumerate(roots): write(part, tops[part], i + 1 < len(roots))
        listing[-1] = (listing[-1][0], listing[-1][1] & ~1)        # after the last there is nothing to go back to
        assert len(listing) <= 160 and all(tops[part] == tops[PELVIS] for part in roots) and sorted(n & 0x7FFF for n, _ in listing if not n & 0x8000) == sorted(order), (len(listing), roots)
        spare = len(order); nodes = b''
        for n, f in listing:
            if n & 0x8000: at_key, spare = spare, spare + 1
            else: at_key = order.index(n & 0x7FFF)
            nodes += struct.pack('<3I', n, at_key, f)
        many = {}                # a corner that two parts share becomes two
        for i, (a, b, c, m) in enumerate(triangles):
            triangles[i] = tuple(many.setdefault((v, pieces[m]), len(many)) for v in (a, b, c)) + (m,)
        flat, places, normals, corners = ([x[v] for v, _ in many] for x in (flat, places, normals, bones))
        bones = [bytes(where[part, order[b]] if w > 0 else 0 for b, w in zip(corners[i], struct.unpack('<4f', shares[v]))) for i, (v, part) in enumerate(many)]; shares = [shares[v] for v, _ in many]
        renewed = b''
        for kind, x_ in split(parts[1][1]):
            if kind == 3:
                x_ = b''.join(chunk(k, e[:8] + struct.pack('<I', len(listing)) + e[12:20] + nodes if k == 0x11E and struct.unpack_from('<I', e, 8)[0] else e) for k, e in split(x_))
            renewed += chunk(kind, x_)
        matrices = b''
        for n in (n & 0x7FFF for n, _ in listing):
            m, t = world[frame[n]]; m = [m[3 * b + a] for a in range(3) for b in range(3)]; t = [-sum(t[k] * m[3 * k + j] for k in range(3)) for j in range(3)]
            matrices += struct.pack('<I16f', 0, *m[:3], 0, *m[3:6], 0, *m[6:], 0, *t, 1)
        points = [struct.unpack('<3f', p) for p in places]; middle = [(min(p[k] for p in points) + max(p[k] for p in points)) / 2 for k in range(3)]; radius = max(math.dist(p, middle) for p in points)
        shape = (struct.pack('<4I', flags | 1 << 16, len(triangles), len(places), 1) + b''.join(flat) + b''.join(struct.pack('<4H', *t) for t in triangles)
                 + struct.pack('<4f2I', *middle, radius, 1, 1) + b''.join(places) + b''.join(normals))
        listed = chunk(8, chunk(1, struct.pack('<I', len(out)) + b'\xff' * 4 * len(out)) + b''.join(chunk(7, m) for m in out))
        skin = struct.pack('<4B', len(listing), 0, 0, 0) + b''.join(bones) + b''.join(shares) + matrices
        body = (chunk(1, struct.pack('<3I', 1, 0, 0)) + chunk(0xE, renewed) + chunk(0x1A, chunk(1, struct.pack('<I', 1)) + chunk(0xF, chunk(1, shape) + listed + chunk(3, chunk(0x116, skin))))
                + chunk(0x14, atomic) + chunk(3, b''))
        return x[:8] + chunk(0x10, body), b''.join(struct.pack('<2I', *d) for d in depth)

    effects = tool.members(load('gameart.ssf')[0][1])[1]; art = [tool.members(x)[1] for kind, x in load('pselart.ssf') if x[:4] == b' CES']; out, pictures = [], []
    for n, (file, title, (page, first), table, rows, *faces) in enumerate(OUTFITS):
        parts = load(file + '.ssf'); shared = tool.members(parts[2][1])[1]
        clips = tool.members(parts[10][1])[1]; looks = [clips[51 + i][1] or clips[51][1] for i in range(6)]       # the face at rest, blinking, grinning, in pain, mad and snarling: each head has bones of its own for it
        assert all(b'_rest' in x[:24].lower() if i == 0 else x[:4] == b'MKA1' for i, x in enumerate(looks))
        for colors in range(2):
            items = tool.members(parts[colors][1])[1]; models = [x for kind, x in items if kind == 4]; textures = [tool.picture(x) for kind, x in items if kind == 3]
            body, depth = costume(models[0]); whole = lambda x: x[:8] + tool.chunks(x[8:])
            def ranged(x):              # a model says between which pictures its own are
                at = [i for i, picture in enumerate(textures) if name(picture) in x]
                return struct.pack('<2I', at[0], at[-1]) + x[8:] if at else struct.pack('<2i', 0, -1) + x[8:]
            inside = [(1, 'FACEDAM', items[0][1]), (4, 'COSTUME', ranged(body)), (4, 'REFLECT', ranged(whole(models[1]))), (1, 'FACE', faces[colors].encode() + b'\0'), (1, 'DEPTH', depth),
                      (1, 'CLOTH', program.b[table - 0xFFF00:table - 0xFFF00 + 40 * rows])] + [(1, 'FACE_ANI_%d' % i, tool.animation(x)) for i, x in enumerate(looks)]
            if 'rayden' in file:        # the lightning about him: a skin of its own, and its flip book
                count, at, _ = struct.unpack('<3I', shared[1][1]); frames = [x for kind, x in shared if kind == 3][at:at + count]; assert len(frames) == count and len(models) == 3
                inside += [(4, 'ENERGY', ranged(whole(models[2]))), (1, 'ENERGY_BOOK', struct.pack('<3I', count, len(textures), 0))]; textures += [tool.picture(x) for x in frames]
            if file == 'alt_scorpion': inside.append((2, 'HEAD_FIRE', tool.picture(shared[20][1])))
            if 'subzero' in file: inside.append((2, 'ARM_MIST', tool.picture(effects[0x83][1])))
            out.append((1, tool.section(NUMBERS + 2 * n + colors, inside + [(3, 'TEXTURE_%d' % i, x) for i, x in enumerate(textures)], 256)))
        pictures += [(2, title + '_TOP', tool.picture(art[page][first][1])), (2, title, tool.picture(art[page][first + 1][1]))]
    return out + [(1, tool.section(NUMBERS + 2 * len(OUTFITS), pictures, 256))]
