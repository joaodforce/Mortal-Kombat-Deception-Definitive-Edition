/* Reads the PS2 models' ready-made vector-unit packets and turns them into
   plain vertex and index arrays. */
#include <stdio.h>
#include "native.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct Stream { const unsigned char* data; unsigned int count; } Stream;

typedef struct Batch {
    Stream pos, normal, tangent, uv16, uv32, uv_pair, v28, v48, copies;
    Stream one[5];              /* slots, [slots,] weight 1, weight 2, second slots */
    int ones;
} Batch;

typedef struct Slot { int vertex; int skip; } Slot;

static uint16_t u16(const unsigned char* p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t u32(const unsigned char* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static float f32(const unsigned char* p) { float v; memcpy(&v, p, 4); return v; }

static void* grow(void* old, unsigned int count, unsigned int add, unsigned int size) {
    /* capacity is the next power of two, so only grow when crossing one */
    unsigned int need = count + add, cap = 256, had = 256;
    while (cap < need) cap *= 2;
    while (had < count) had *= 2;
    if (old != 0 && cap == had) return old;
    return realloc(old, (size_t)cap * size);
}

static void add_triangle(NativeMesh* m, int a, int b, int c, int odd) {
    const float *p = m->vertices[a].pos, *q = m->vertices[b].pos, *r = m->vertices[c].pos;
    if (!memcmp(p, q, 12) || !memcmp(q, r, 12) || !memcmp(p, r, 12)) return;
    m->indices = grow(m->indices, m->index_count, 3, sizeof(unsigned int));
    m->indices[m->index_count++] = odd ? b : a;
    m->indices[m->index_count++] = odd ? a : b;
    m->indices[m->index_count++] = c;
}

static void flush(NativeMesh* m, Batch* b, Slot* slots) {
    unsigned int n = b->pos.count, k;
    int base = (int)m->vertex_count;
    const unsigned char *w1 = 0, *w2 = 0, *second = 0;

    if (n == 0) { memset(b, 0, sizeof *b); return; }
    if (b->ones >= 4) {         /* skinned: slots, weight 1, weight 2, slots */
        w1 = b->one[1].data; w2 = b->one[2].data; second = b->one[3].data;
    } else if (b->ones > 0) {
        second = b->one[b->ones - 1].data;
    }
    m->vertices = grow(m->vertices, m->vertex_count, n, sizeof(NativeVertex));
    for (k = 0; k < n; k++) {
        NativeVertex* v = &m->vertices[m->vertex_count++];
        memset(v, 0, sizeof *v);
        memset(v->color, 255, 4);
        v->weight[0] = 1.0f;
        for (int c = 0; c < 3; c++) {
            uint32_t raw = u32(b->pos.data + k * 12 + c * 4);
            if (w1) {           /* the low 10 bits hold (bone + 1) * 4 */
                uint32_t id = (raw & 0x3FF) >> 2;
                v->bone[c] = id ? id - 1 : 0;
                raw &= ~0x3FFu;
            }
            memcpy(&v->pos[c], &raw, 4);
        }
        if (w1) {
            v->weight[0] = u16(w1 + k * 2) / 4096.0f;
            v->weight[1] = u16(w2 + k * 2) / 4096.0f;
            v->weight[2] = 1.0f - v->weight[0] - v->weight[1];
            if (v->weight[2] < 0.001f) {   /* rounding: 4095 of 4096 */
                v->weight[0] += v->weight[2];
                v->weight[2] = 0.0f;
            }
        }
        if (b->normal.count > k) {
            const signed char* s = (const signed char*)b->normal.data + k * 3;
            for (int c = 0; c < 3; c++) v->normal[c] = s[c] / 127.0f;
        }
        if (b->uv16.count > k) {
            v->uv[0] = (int16_t)u16(b->uv16.data + k * 4) / 4096.0f;
            v->uv[1] = (int16_t)u16(b->uv16.data + k * 4 + 2) / 4096.0f;
        } else if (b->uv32.count > k) {
            v->uv[0] = f32(b->uv32.data + k * 8);
            v->uv[1] = f32(b->uv32.data + k * 8 + 4);
        } else if (b->uv_pair.count > k) {
            for (int c = 0; c < 2; c++) {
                v->uv[c] = f32(b->uv_pair.data + k * 16 + c * 4);
                v->uv2[c] = f32(b->uv_pair.data + k * 16 + 8 + c * 4);
            }
        }
        if (b->v28.count == n) {        /* blue and alpha; red and green are the lowest bytes of the place's x and y, where a skinned model has bone numbers */
            const unsigned char *c = b->v28.data + k * 2, *at = b->pos.data + k * 12;
            v->color[0] = w1 ? c[0] : at[0]; v->color[1] = w1 ? c[0] : at[4]; v->color[2] = c[0]; v->color[3] = c[1];
        }
        if (b->v48.count == n) {
            const unsigned char* c = b->v48.data + k * 4;
            if (b->uv32.count || b->uv_pair.count) memcpy(v->color, c, 4);
            else { int id = c[0] >> 2; v->bone[0] = id ? id - 1 : 0; }     /* (bone + 1) * 4 here too */
        }
    }

    if (b->ones == 0) {         /* one strip; without UVs byte 3 restarts it */
        const unsigned char* f = (!b->uv32.count && !b->uv16.count && !b->uv_pair.count && b->v48.count == n) ? b->v48.data : 0;
        for (k = 2; k < n; k++) {
            if (f && (f[k * 4 + 3] & 1)) continue;
            add_triangle(m, base + k - 2, base + k - 1, base + k, k & 1);
        }
    } else {
        static int order[0x2000];
        unsigned int used = 0, i;
        static Slot now[0x8000];
        static unsigned char set[0x8000];
        for (i = 0; i < b->copies.count * 2; i++) {   /* reused vertices */
            uint16_t from = u16(b->copies.data + i * 4), to = u16(b->copies.data + i * 4 + 2);
            now[to & 0x7FFF].vertex = slots[from & 0x7FFF].vertex;
            now[to & 0x7FFF].skip = from & 0x8000;     /* the "no triangle ends here" mark is on the source */
            set[to & 0x7FFF] = 1;
        }
        for (int pass = 0; pass < 2; pass++) {
            const unsigned char* l = pass ? second : b->one[0].data;
            for (k = 0; k < n; k++) {
                uint16_t s = u16(l + k * 2);
                now[s & 0x7FFF].vertex = base + k;
                now[s & 0x7FFF].skip = s & 0x8000;
                set[s & 0x7FFF] = 1;
            }
        }
        for (i = 0; i < 0x8000 && used < 0x2000; i++) {
            if (set[i]) { order[used++] = i; set[i] = 0; slots[i] = now[i]; }
        }
        for (i = 2; i < used; i++) {
            Slot *a = &now[order[i - 2]], *c = &now[order[i - 1]], *d = &now[order[i]];
            if (d->skip || a->vertex < 0 || c->vertex < 0 || d->vertex < 0) continue;
            add_triangle(m, a->vertex, c->vertex, d->vertex, i & 1);
        }
    }
    memset(b, 0, sizeof *b);
}

int ps2_decode_mesh(NativeMesh* m, int material, const int* bones, int bone_count, const unsigned char* d, unsigned int size) {
    static Slot slots[0x8000];
    unsigned char* code;
    unsigned int i = 0, n = 0, first = m->index_count, first_vertex = m->vertex_count;
    Batch b;
    int good = 1;

    for (unsigned int k = 0; k < 0x8000; k++) slots[k].vertex = -1;
    while (i < size && d[i] == "PAD128"[i % 6]) i++;
    /* the first real byte can look like more filler: step back to a sane tag */
    for (n = i, i = n + 1; i-- > 0 && n - i < 6;) {
        uint32_t tag, address;
        if (i + 16 > size) continue;
        tag = u32(d + i); address = u32(d + i + 4);
        if ((tag & 0x0FFF0000) == 0 && address == 0 && (tag & 0xFFFF) != 0 && i + 16 + (tag & 0xFFFF) * 16 <= size) break;
    }
    n = 0;
    code = malloc(size + 16);
    while (i + 16 <= size) {    /* DMA tags: keep their two inline words and the payload */
        uint32_t tag = u32(d + i), qwc = tag & 0xFFFF, id = (tag >> 28) & 7;
        if (i + 16 + qwc * 16 > size) { good = 0; break; }
        memcpy(code + n, d + i + 8, 8 + qwc * 16);
        n += 8 + qwc * 16;
        i += 16 + qwc * 16;
        if (id == 6 || id == 7) break;
    }
    memset(&b, 0, sizeof b);
    for (i = 0; good && i + 4 <= n;) {
        uint32_t w = u32(code + i), cmd = (w >> 24) & 0x7F, num = (w >> 16) & 0xFF;
        i += 4;
        if (cmd >= 0x60) {
            unsigned int vn = ((cmd >> 2) & 3) + 1, vl = cmd & 3, bits = 32u >> vl;
            Stream s;
            if (num == 0) num = 256;
            s.data = code + i; s.count = num;
            i += (bits * vn * num + 31) / 32 * 4;
            if (i > n) { good = 0; break; }
            if (num == 1 && vn == 4 && (w & 0x3FF) < 2) continue;     /* the batch's bounds and counts */
            if (vn == 3 && bits == 32) b.pos = s;
            else if (vn == 3 && bits == 8) *(b.normal.data ? &b.tangent : &b.normal) = s;
            else if (vn == 4 && bits == 32) b.uv_pair = s;
            else if (vn == 2 && bits == 16) b.uv16 = s;
            else if (vn == 2 && bits == 32) b.uv32 = s;
            else if (vn == 2 && bits == 8) b.v28 = s;
            else if (vn == 4 && bits == 16) b.copies = s;
            else if (vn == 4 && bits == 8) b.v48 = s;
            else if (vn == 1 && bits == 16 && b.ones < 5) b.one[b.ones++] = s;
            else { good = 0; break; }
        } else if (cmd == 0x30 || cmd == 0x31) i += 16;
        else if (cmd == 0x20) i += 4;
        else if (cmd == 0x14 || cmd == 0x15 || cmd == 0x17) flush(m, &b, slots);
        else if (cmd > 0x13) { good = 0; break; }
    }
    if (good) flush(m, &b, slots);
    free(code);
    if (!good) return 0;
    for (i = first_vertex; bones && i < m->vertex_count; i++) {
        NativeVertex* v = &m->vertices[i];
        for (int c = 0; c < 3; c++) {
            if (v->bone[c] < bone_count) v->bone[c] = bones[v->bone[c]];
            else if (v->weight[c] > 0) { if (getenv("MKD_BADPART")) printf("bone %d of %d, material %d\n", v->bone[c], bone_count, material); return 0; }
        }
    }
    m->subs = realloc(m->subs, (m->sub_count + 1) * sizeof *m->subs);
    m->subs[m->sub_count].material = material;
    m->subs[m->sub_count].first_index = first;
    m->subs[m->sub_count].index_count = m->index_count - first;
    m->sub_count++;
    return 1;
}
