/* Turns the section files of the GameCube disc into ones this build can read: gamecube FROM TO.
   Every item keeps its place and size; only the order of the bytes changes. Pictures and the corners of models
   keep the GameCube's layout, and the game has its own readers for those (gcmesh.c, gctexture.c). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
static u8 *file, *file_end;
static const char* file_name;
static int wrong;

static void complain(const char* what, const char* item) { fprintf(stderr, "%s: %s %s\n", file_name, item, what); wrong = 1; }
static uint32_t big(const u8* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t little(const u8* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static u8* two(u8* p) { u8 a = p[0]; p[0] = p[1]; p[1] = a; return p + 2; }
static u8* four(u8* p) { uint32_t v = big(p); memcpy(p, &v, 4); return p + 4; }
static void words(u8* p, u8* end) { while (p + 4 <= end) p = four(p); }

/* ---- animations ---- */

/* x, y, z and w with 12 bits each: fields start at the top bit on the GameCube and at the bottom one here */
static u8* turn(u8* p) {
    unsigned a = p[0] << 8 | p[1]; uint32_t b = big(p + 2);
    uint16_t h = (uint16_t)(a >> 4 | (a & 15) << 12);
    uint32_t w = b >> 24 | (b >> 12 & 0xFFF) << 8 | (b & 0xFFF) << 20;
    memcpy(p, &h, 2); memcpy(p + 2, &w, 4);
    return p + 6;
}
static const int key_size[13] = {0, 8, 12, 20, 8, 4, 4, 20, 4, 8, 8, 20, 12};
static u8* key(u8* p, int type) {
    switch (type) {
    case 1: case 9: case 10: return two(two(two(two(p))));
    case 2: case 12: return turn(two(two(two(p))));
    case 3: case 11: return four(four(four(four(two(two(p))))));
    case 4: return turn(two(p));
    case 5: return two(p) + 2;
    case 6: case 8: return two(two(p));
    case 7: return two(two(two(two(four(two(two(two(two(p)))))))));
    }
    return p;
}
static void animation(u8* a, uint32_t size, const char* name) {
    u8 *end = a + size, *head = a + 60;
    if (size == 0) return;
    if (size < 60) { complain("is too short", name); return; }
    words(a + 24, a + 44); two(a + 44); two(a + 46); words(a + 48, head);
    /* some frames in the tag list have commands: frame, ?, command, two bytes, a word */
    uint32_t frames = little(a + 24), tracks = little(a + 28), stride = little(a + 32), tags = little(a + 36), tags_end = little(a + 40);
    uint16_t flags; memcpy(&flags, a + 44, 2);
    if (tags) {
        if (tags > size || tags_end > size) { complain("has tags outside of it", name); return; }
        for (u8* p = a + tags; p + 12 <= a + tags_end; p += 12) { two(two(two(p))); four(p + 8); }
    }
    if (flags & 1) {            /* one record a frame with every track in it */
        u8* from = head + tracks * 8;
        words(head, from);
        for (uint32_t f = 0; from + (size_t)stride * f + stride <= end && f < frames + 1; f++) {
            u8 *start = from + (size_t)stride * f, *p = start;
            if (tags && p >= a + tags) break;
            for (uint32_t t = 0; t < tracks; t++) p = key(p, little(head + t * 8));
            if (f == 0 && p != start + stride) { fprintf(stderr, "%d of %u ", (int)(p - start), stride); complain("has frames of another size", name); return; }
        }
        return;
    }
    words(head, head + (tracks + 1) * 12);      /* the last one only says where the one before it ends */
    for (uint32_t t = 0; t < tracks; t++) {
        int type = little(head + t * 12); uint32_t from = little(head + t * 12 + 8), to = size;
        if (type < 0 || type > 12) { complain("has a track of an unknown kind", name); return; }
        for (uint32_t k = 0; k < tracks; k++) { uint32_t o = little(head + k * 12 + 8); if (o > from && o < to) to = o; }
        if (tags > from && tags < to) to = tags;
        if (key_size[type]) for (u8* p = a + from; p + key_size[type] <= a + to;) p = key(p, type);
    }
}

/* ---- the scripts of moves, arenas and menus: 32-bit words, except for their names, texts and lists of column types ---- */

static void script(u8* s, uint32_t size, const char* name) {
    if (size < 32) { complain("is too short", name); return; }
    words(s, s + 32);
    /* functions, bytes of code, of names, of texts and of types, two counts of tables, bytes of tables */
    uint32_t h[8]; memcpy(h, s, 32);
    u8 *p = s + 32, *text = p + h[0] * 12 + h[6] * 16, *tables = text + h[2] + h[3] + h[4], *end = tables + h[7] + h[1];
    if (end > s + size || (tables - s) % 4) { complain("has parts outside of it", name); return; }
    words(p, text); words(tables, end);
}

/* ---- models: their files keep numbers as we do, but for the ones the GameCube uses as they are ---- */

static int is_chunk(const u8* p, uint32_t kind) { return little(p) == kind && p[8] == 0xFF && p[9] == 0xFF && p[10] == 3 && p[11] == 0x18; }
static void model(u8* p, uint32_t size, const char* name) {
    words(p, p + 8);
    if (size < 20 || !is_chunk(p + 8, 0x10)) { complain("is not a model", name); return; }
    for (u8 *g = p + 20, *end = p + size; g + 12 + 12 + 40 <= end; g++) {      /* geometries with plain lists */
        if (!is_chunk(g, 0xF) || !is_chunk(g + 12, 1)) continue;
        u8* s = g + 24; uint32_t flags = little(s), triangles = little(s + 4), corners = little(s + 8), sets = flags >> 16 & 0xFF, targets = little(s + 12);
        if (flags >> 24 & 1) continue;
        s += 16;
        if (flags & 8) s += corners * 4;
        if (sets == 0) sets = flags & 0x80 ? 2 : flags & 4 ? 1 : 0;
        if (s + (size_t)corners * sets * 8 + triangles * 8 > end) { complain("has corners outside of it", name); return; }
        words(s, s + corners * sets * 8); s += corners * sets * 8;
        for (uint32_t i = 0; i < triangles * 4; i++) s = two(s);
        for (uint32_t t = 0; t < targets && s + 24 <= end; t++) {
            uint32_t have = little(s + 16), normals = little(s + 20), n = ((have != 0) + (normals != 0)) * corners * 12;
            s += 24;
            if (s + n > end) { complain("has corners outside of it", name); return; }
            words(s, s + n); s += n;
        }
    }
}

/* ---- the menus' screens: tables that point at each other, each number turned around once ---- */

static u8 *set, *screen, *turned;       /* the whole item; the screen being read, which its offsets count from; what is done */
static uint32_t set_size;
static int fits(uint32_t at, uint32_t n) { if ((uint64_t)(screen - set) + at + n <= set_size) return 1; wrong = 1; return 0; }
static uint32_t word(uint32_t at) {
    size_t i = screen - set + at;
    if (!fits(at, 4)) return 0;
    if (!(turned[i] & 1)) { turned[i] |= 1; four(screen + at); }
    return little(screen + at);
}
static void numbers(uint32_t at, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4) word(at + i); }
static int again(uint32_t at) {         /* 0 the first time a thing is come by */
    size_t i = screen - set + at;
    if (at == 0 || !fits(at, 1) || turned[i] & 2) return 1;
    turned[i] |= 2;
    return 0;
}
static uint32_t field(uint32_t at) {    /* as word(), for the first number of a thing, which again() marked */
    size_t i = screen - set + at;
    if (!(turned[i] & 1)) { turned[i] |= 1; four(screen + at); }
    return little(screen + at);
}
static void element(uint32_t at);
static void elements(uint32_t at) { if (!again(at)) for (uint32_t i = 0, n = field(at); i < n && !wrong; i++) element(word(at + 4 + 4 * i)); }
static void attributes(uint32_t at) {
    if (again(at)) return;
    for (uint32_t i = 0, n = field(at); i < n && !wrong; i++) {
        uint32_t a = word(at + 4 + 4 * i), type = word(a), value = word(a + 4);
        if (type == 5 || type == 6) element(value);
    }
}
static void events(uint32_t at) {
    if (again(at)) return;
    for (uint32_t i = 0, n = field(at); i < n && !wrong; i++) {
        uint32_t e = word(at + 4 + 4 * i), actions;
        if (again(e)) continue;
        field(e); actions = word(e + 4); word(e + 8);
        for (uint32_t k = 0, a = e + 12; k < actions && !wrong; k++, a += 16) {
            word(a); word(a + 4);
            if (fits(a, 16)) two(two(screen + a + 8));
            attributes(word(a + 12));
        }
    }
}
static void element(uint32_t at) {
    if (again(at)) return;
    switch (field(at)) {
    case 'OBJ ': case 'GROP':
        numbers(at + 4, 28);
        events(word(at + 16));
        if (word(at + 20)) numbers(word(at + 20), 80);
        elements(word(at + 24));
        if (word(at + 28)) { numbers(word(at + 28), 8); attributes(word(word(at + 28) + 4)); }
        break;
    case 'POLY': numbers(at + 4, 12 + 48); numbers(at + 80, 36); break;      /* between them, the colours of the corners */
    case 'TEXT': numbers(at + 4, 40); break;                                /* and then bytes */
    default: numbers(at + 4, 12); break;
    }
}
static void movement(uint32_t at) {
    if (again(at)) return;
    field(at); word(at + 4);
    for (uint32_t i = 0, n = word(at + 8); i < n && !wrong; i++) {
        uint32_t t = at + 12 + 12 * i, e = word(t + 8);
        numbers(t, 8);
        for (uint32_t k = 0, count = word(e); k < count && !wrong; k++) {
            uint32_t f = word(e + 4 + 4 * k), list = word(f + 12);
            numbers(f, 12);
            for (uint32_t c = 0, controls = word(list); c < controls && !wrong; c++) {
                uint32_t control = word(list + 4 + 4 * c), keys = word(control + 24);
                numbers(control, 24);
                for (uint32_t j = 0, many = word(keys); j < many && !wrong; j++) { uint32_t one = word(keys + 4 + 4 * j); numbers(one, 32); numbers(one + 32, 4 * word(one + 28)); }
            }
        }
    }
}
static void screens(u8* p, uint32_t size, const char* name) {
    uint32_t list, n;
    set = screen = p; set_size = size; turned = calloc(size, 1);
    numbers(0, 20); list = word(8); n = word(16);
    for (uint32_t i = 0; i < n && !wrong; i++) {
        uint32_t at, table, moves;
        screen = set; word(20 + 4 * i); at = word(list + 4 * i);
        if (at == 0) continue;
        screen = set + at;
        numbers(0, 24); table = word(20); moves = word(16);
        for (uint32_t k = 0, many = word(table); k < many && !wrong; k++) word(table + 4 + 4 * k);
        element(word(12));
        if (moves) for (uint32_t k = 0, many = word(moves); k < many && !wrong; k++) {
            uint32_t s = moves + 4 + 24 * k;
            numbers(s, 24); elements(word(s + 16)); movement(word(s + 20));
        }
    }
    free(turned);
    if (wrong) complain("has offsets that lead out of it", name);
}

/* ---- section files ---- */

/* What is in the Krypt's koffins: ten numbers each, two of them places in the text that follows. */
enum { KOFFINS = 0x1B7, KOFFIN = 40 };
static int koffins(u8* s, uint32_t size) {
    if (size <= KOFFINS * KOFFIN) return 0;
    for (uint32_t i = 0, text = size - KOFFINS * KOFFIN; i < KOFFINS; i++) if (big(s + i * KOFFIN + 20) >= text || big(s + i * KOFFIN + 36) >= text) return 0;
    words(s, s + KOFFINS * KOFFIN);
    return 1;
}

/* What Konquest's chests unlock: as many of the same rows as count on from one, then their texts. */
static int chests(u8* s, uint32_t size) {
    uint32_t n = 0;
    while ((n + 1) * KOFFIN <= size && big(s + n * KOFFIN + 8) == n + 1) n++;
    for (uint32_t i = 0; i < n; i++) if (big(s + i * KOFFIN + 20) >= size - n * KOFFIN || big(s + i * KOFFIN + 36) >= size - n * KOFFIN) return 0;
    words(s, s + n * KOFFIN);
    return n > 0;
}

enum { MAGIC = 0x53454320 };
static void section(u8* s, uint32_t size) {
    if (size >= 28 && big(s) != MAGIC && (!strcmp(file_name, "krypt.ssf") || !strcmp(file_name, "galleryart.ssf"))) {
        if (!koffins(s, size) && !chests(s, size)) complain("is not a list of koffins", "a section");
        return;
    }
    if (size >= 28 && big(s) != MAGIC && !strncmp(file_name, "kon_", 4) && chests(s, size)) return;
    if (size < 28 || big(s) != MAGIC) { complain("is not a list of items", "a section"); return; }
    uint32_t count = big(s + 16);
    if (28 + (size_t)count * 16 > size) { complain("has items outside of it", "a section"); return; }
    words(s, s + 28 + count * 16);
    s[8] = 1;       /* always 0 on the disc: tells the game whose files these are */
    const char* names = (const char*)s + 28 + count * 16;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t item[4]; memcpy(item, s + 28 + i * 16, 16);
        const char* name = names + item[3]; u8* p = s + item[1]; uint32_t n = item[2];
        if (n > size || item[1] > size - n) { complain("is outside of its section", name); continue; }
        switch (item[0] & 0x3FFFFFFF) {
        case 2: case 3: if (n > 9u + p[0]) words(p + 1 + p[0], p + 9 + p[0]); break;     /* a name, then the size it is shown in */
        case 4: model(p, n, name); break;
        case 5: animation(p, n, name); break;
        case 1: case 6: case 8: case 9: words(p, p + n); break;
        case 7: if (strstr(name, "_MET")) words(p + 32, p + n);
            else if (!strcmp(name, "SCREEN")) screens(p, n, name); else if (strcmp(name, "STRINGS")) complain("is not converted yet", name); break;
        default: complain("is of an unknown kind", name);
        }
    }
}

int main(int count, char** words_in) {
    if (count != 3) { fprintf(stderr, "gamecube FROM TO\n"); return 2; }
    FILE* f = fopen(words_in[1], "rb"); long size;
    if (f == 0) { perror(words_in[1]); return 1; }
    file_name = strrchr(words_in[1], '/') ? strrchr(words_in[1], '/') + 1 : words_in[1];
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
    file = malloc(size); file_end = file + size;
    if (fread(file, 1, size, f) != (size_t)size) { perror(words_in[1]); return 1; }
    fclose(f);
    if (size < 28 || big(file) != MAGIC) { fprintf(stderr, "%s is not a section file\n", file_name); return 1; }
    uint32_t parts = big(file + 16);
    words(file, file + 28 + parts * 16);
    for (uint32_t i = 0; i < parts; i++) {
        uint32_t p[4]; memcpy(p, file + 28 + i * 16, 16);
        if (p[2] > size || p[1] > size - p[2]) { complain("is outside of the file", "a section"); continue; }
        if (p[0] == 2) script(file + p[1], p[2], "a script"); else section(file + p[1], p[2]);
    }
    f = fopen(words_in[2], "wb");
    if (f == 0 || fwrite(file, 1, size, f) != (size_t)size || fclose(f)) { perror(words_in[2]); return 1; }
    return wrong;
}
