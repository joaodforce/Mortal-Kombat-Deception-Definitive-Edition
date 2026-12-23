/* Turns the GameCube's pictures, stored in small tiles, into ordinary pixels. */
#include "native.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static unsigned two(const unsigned char* p) { return p[0] << 8 | p[1]; }
static void rgb565(unsigned v, unsigned char* c) {
    unsigned r = v >> 11, g = v >> 5 & 63, b = v & 31;
    c[0] = r << 3 | r >> 2; c[1] = g << 2 | g >> 4; c[2] = b << 3 | b >> 2; c[3] = 255;
}
static void rgb5a3(unsigned v, unsigned char* c) {
    if (v & 0x8000) {
        for (int i = 0; i < 3; i++) { unsigned x = v >> (10 - 5 * i) & 31; c[i] = x << 3 | x >> 2; }
        c[3] = 255;
    } else {
        unsigned a = v >> 12 & 7;
        for (int i = 0; i < 3; i++) c[i] = (v >> (8 - 4 * i) & 15) * 17;
        c[3] = a << 5 | a << 2 | a >> 1;
    }
}
static void grey(unsigned i, unsigned a, unsigned char* c) { c[0] = c[1] = c[2] = i; c[3] = a; }
static void wide(unsigned v, int kind, unsigned char* c) {     /* 16 bits: grey with alpha, plain colour, or colour with some alpha */
    if (kind == 0) grey(v & 255, v >> 8, c); else if (kind == 1) rgb565(v, c); else rgb5a3(v, c);
}

/* kind: the console's number for the format; palette kinds are those of wide(). */
unsigned char* gc_decode_texture(const unsigned char* d, unsigned int size, int w, int h, int kind, const unsigned char* palette, int palette_kind) {
    static const struct { unsigned char w, h, bytes; } tiles[16] = {[0] = {8, 8, 32}, {8, 4, 32}, {8, 4, 32}, {4, 4, 32}, {4, 4, 32}, {4, 4, 32}, {4, 4, 64},
                                                                    [8] = {8, 8, 32}, {8, 4, 32}, [14] = {8, 8, 32}};
    if (kind < 0 || kind > 15 || tiles[kind].w == 0) return 0;
    int tw = tiles[kind].w, th = tiles[kind].h, bytes = tiles[kind].bytes;
    if ((size_t)((w + tw - 1) / tw) * ((h + th - 1) / th) * bytes > size) return 0;
    if ((kind == 8 || kind == 9) && palette == 0) return 0;
    unsigned char* out = malloc((size_t)w * h * 4);
    for (int ty = 0; ty < h; ty += th) for (int tx = 0; tx < w; tx += tw, d += bytes) for (int i = 0; i < tw * th; i++) {
        unsigned char c[4];
        int x = i % tw, y = i / tw;
        switch (kind) {
        case 0: { unsigned v = (i & 1 ? d[i / 2] & 15 : d[i / 2] >> 4) * 17; grey(v, v, c); break; }
        case 1: grey(d[i], d[i], c); break;
        case 2: grey((d[i] & 15) * 17, (d[i] >> 4) * 17, c); break;
        case 3: case 4: case 5: wide(two(d + i * 2), kind - 3, c); break;
        case 6: c[3] = d[i * 2]; c[0] = d[i * 2 + 1]; c[1] = d[32 + i * 2]; c[2] = d[33 + i * 2]; break;
        case 8: wide(two(palette + (i & 1 ? d[i / 2] & 15 : d[i / 2] >> 4) * 2), palette_kind, c); break;
        case 9: wide(two(palette + d[i] * 2), palette_kind, c); break;
        case 14: {      /* four blocks of 4 x 4, each with two colours and mixes of them */
            const unsigned char* b = d + (y / 4 * 2 + x / 4) * 8;
            unsigned one = two(b), other = two(b + 2), pick = b[4 + y % 4] >> (6 - 2 * (x % 4)) & 3;
            unsigned char p[2][4];
            rgb565(one, p[0]); rgb565(other, p[1]);
            if (pick < 2) memcpy(c, p[pick], 4);
            else if (one > other) { for (int k = 0; k < 3; k++) c[k] = (p[pick - 2][k] * 5 + p[3 - pick][k] * 3) >> 3; c[3] = 255; }
            else { for (int k = 0; k < 3; k++) c[k] = (p[0][k] + p[1][k]) / 2; c[3] = pick == 2 ? 255 : 0; }
        }}
        if (tx + x < w && ty + y < h) memcpy(out + ((size_t)(ty + y) * w + tx + x) * 4, c, 4);
    }
    return out;
}
