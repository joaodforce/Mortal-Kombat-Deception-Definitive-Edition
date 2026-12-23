/* Turns the PS2's prepared texture uploads back into ordinary pixels. */
#include "native.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

unsigned char* ps2_decode_texture(const unsigned char* d, unsigned int size, int w, int h, int depth) {
    /* a GIF tag announcing three registers, written through "address + data" */
    static const unsigned char tag[16] = {3, 0, 0, 0, 0, 0, 0, 0x10, 0x0E};
    const unsigned char *image = 0, *palette = 0;
    unsigned int image_size = 0, palette_size = 0, i = 0, chain = 0;
    unsigned char* out;
    uint32_t colors[256];

    while (i + 80 <= size) {
        if (memcmp(d + i, tag, 16) == 0) {
            uint64_t next; memcpy(&next, d + i + 64, 8);
            unsigned int bytes = (unsigned int)(next & 0x7FFF) * 16;
            if (((next >> 58) & 3) != 2 || i + 80 + bytes > size || memmem(d + i + 80, bytes, tag, 16)) { i++; continue; }  /* a cut-off start; the real one follows */
            if (palette != image && i != chain) break;      /* leftovers of another texture follow the palette */
            if (image == 0) {
                image = d + i + 80; image_size = bytes;
            }
            palette = d + i + 80; palette_size = bytes;     /* the last upload */
            i += 80 + bytes; chain = i;
        } else i++;    /* padding length depends on where the file was packed */
    }
    if (depth == 32) {      /* its colours as they are, row by row */
        if (image == 0 || image_size < (unsigned)w * h * 4) return 0;
        out = malloc((size_t)w * h * 4);
        memcpy(out, image, (size_t)w * h * 4);
        for (i = 3; i < (unsigned)w * h * 4; i += 4) out[i] = out[i] >= 128 ? 255 : out[i] * 255 / 128;
        return out;
    }
    int wide = w < 16 ? 16 : w;     /* the smallest pictures sit in the corner of a wider block */
    if (image == 0 || depth != 8 || palette == image || palette_size != 1024 || image_size < (unsigned)(wide * h) ||
        (w & 15 && w & (w - 1)) || (h & 15 && h & (h - 1)))
        return 0;
    for (i = 0; i < 256; i++) {
        unsigned int from = (i & ~0x18u) | ((i & 8) << 1) | ((i & 16) >> 1), a;
        unsigned char c[4];
        memcpy(c, palette + from * 4, 4);
        a = c[3] * 255u / 128u;
        c[3] = a > 255 ? 255 : a;
        memcpy(&colors[i], c, 4);
    }
    out = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        int row = (y & ~15) * wide, swap = (((y + 2) >> 2) & 1) * 4;
        int line = ((((y & ~3) >> 1) + (y & 1)) & 7) * wide * 2;
        for (int x = 0; x < w; x++) {
            int at = row + (x & ~15) * 2 + line + ((x + swap) & 7) * 4 + ((y >> 1) & 1) + ((x >> 2) & 2);
            memcpy(out + (y * w + x) * 4, &colors[image[at]], 4);
        }
    }
    return out;
}
