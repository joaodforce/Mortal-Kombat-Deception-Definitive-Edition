/* Turns the GameCube models' ready-made drawing lists into plain vertex and index arrays. */
#include "native.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef const unsigned char* Bytes;
static unsigned two(Bytes p) { return p[0] << 8 | p[1]; }
static uint32_t four(Bytes p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static float real(Bytes p) { uint32_t v = four(p); float f; memcpy(&f, &v, 4); return f; }

enum { PLACE = 9, NORMAL = 10, COLOR = 11, UV = 13, UV2 = 14 };
typedef struct Column { unsigned kind, stride, wide; Bytes at; } Column;

static void triangle(NativeMesh* m, int a, int b, int c) {
    const NativeVertex* v = m->vertices;
    if (!memcmp(v[a].pos, v[b].pos, 12) || !memcmp(v[b].pos, v[c].pos, 12) || !memcmp(v[a].pos, v[c].pos, 12)) return;
    m->indices[m->index_count++] = a; m->indices[m->index_count++] = b; m->indices[m->index_count++] = c;
}

static int count_vertices(Bytes head, int lists, Bytes data, unsigned data_size, const Column* column, unsigned columns, unsigned bone, unsigned* total) {
    unsigned each = bone;
    *total = 0;
    for (unsigned i = 0; i < columns; i++) each += column[i].wide - 1;
    for (int l = 0; l < lists; l++) {
        unsigned at = four(head + l * 8), size = four(head + l * 8 + 4);
        if (at > data_size || size > data_size - at) return 0;
        Bytes p = data + at, end = p + size;
        while (p + 3 <= end && *p) {
            unsigned n = two(p + 1);
            if ((*p & 0xF8) != 0x80 && (*p & 0xF8) != 0x90 && (*p & 0xF8) != 0x98 && (*p & 0xF8) != 0xA0) return 0;
            p += 3; *total += n;
            for (unsigned k = 0; k < n; k++) {
                if (p + each > end) return 0;
                if (bone && *p % 3) return 0;
                p += bone;
                for (unsigned i = 0; i < columns; i++) {
                    unsigned which = column[i].wide == 3 ? two(p) : *p;
                    if (column[i].at + (size_t)(which + 1) * column[i].stride > data + data_size) return 0;
                    p += column[i].wide - 1;
                }
            }
        }
        while (p < end) if (*p++) return 0;
    }
    return 1;
}

/* head: the model's lists and columns; data: what they point into. materials[i] goes with list i.
   places gets each vertex's number in the column of places, by which a skin's weights are stored. */
int gc_decode_mesh(NativeMesh* m, Bytes head, unsigned head_size, Bytes data, unsigned data_size, const int* materials, int lists,
                   unsigned int** places) {
    Column column[8];
    unsigned columns = head_size >= 12 ? four(head + 8) : 0, total = 0;
    if (columns == 0 || columns > 8 || 12 + columns * 8 + lists * 8 > head_size) return 0;
    for (unsigned i = 0; i < columns; i++) {
        Bytes c = head + 12 + i * 8;
        column[i] = (Column){c[4], c[5], c[6], data + four(c)};
        if (four(c) > data_size || column[i].wide < 2 || column[i].wide > 3) return 0;
    }
    head += 12 + columns * 8;
    /* Models that hang on several bones, one for each vertex, have that bone in front of the columns. Nothing says so, but
       only one of the two readings ends where the list ends. */
    unsigned bone = 0;
    for (; bone < 2; bone++) if (count_vertices(head, lists, data, data_size, column, columns, bone, &total)) break;
    if (bone == 2) return 0;
    m->vertices = calloc(total + 1, sizeof *m->vertices);
    m->indices = calloc(total + 1, 3 * sizeof *m->indices);
    m->subs = calloc(lists + 1, sizeof *m->subs);
    *places = calloc(total + 1, sizeof **places);
    float scale = 1 / 4096.0f;
    m->from_gamecube = 1;
    float uv_scale = column[0].stride == 6 ? 1 / 4096.0f : 1 / 2048.0f;
    for (int l = 0; l < lists; l++) {
        NativeSubMesh* sub = &m->subs[m->sub_count++];
        sub->material = materials[l]; sub->first_index = m->index_count;
        for (Bytes p = data + four(head + l * 8), end = p + four(head + l * 8 + 4); p + 3 <= end && *p;) {
            int shape = *p & 0xF8, n = two(p + 1), first = m->vertex_count;
            p += 3;
            for (int k = 0; k < n; k++) {
                NativeVertex* v = &m->vertices[m->vertex_count];
                memset(v->color, 255, 4); v->weight[0] = 1;
                if (bone) v->bone[0] = *p++ / 3;      /* a place in the skin's list of bones */
                for (unsigned i = 0; i < columns; i++) {
                    unsigned which = column[i].wide == 3 ? two(p) : *p;
                    Bytes a = column[i].at + (size_t)which * column[i].stride;
                    p += column[i].wide - 1;
                    switch (column[i].kind) {
                    case PLACE:
                        (*places)[m->vertex_count] = which;
                        for (int c = 0; c < 3; c++) v->pos[c] = column[i].stride == 6 ? (int16_t)two(a + c * 2) * scale : real(a + c * 4);
                        break;
                    case NORMAL: for (int c = 0; c < 3; c++) v->normal[c] = (signed char)a[c] / 64.0f; break;
                    case COLOR: for (int c = 0; c < 3; c++) v->color[c] = (a[c] + 1) / 2; v->color[3] = a[3]; break;      /* 128 is full, for alpha too as on the PS2, whose files hold the same alpha */
                    case UV: for (int c = 0; c < 2; c++) v->uv[c] = column[i].stride == 4 ? (int16_t)two(a + c * 2) * uv_scale : real(a + c * 4); break;
                    case UV2: for (int c = 0; c < 2; c++) v->uv2[c] = column[i].stride == 4 ? (int16_t)two(a + c * 2) * uv_scale : real(a + c * 4); break;
                    }
                }
                m->vertex_count++;
            }
            for (int k = 2; k < n; k++) {
                if (shape == 0x98) { if (k & 1) triangle(m, first + k - 1, first + k - 2, first + k); else triangle(m, first + k - 2, first + k - 1, first + k); }
                else if (shape == 0xA0) triangle(m, first, first + k - 1, first + k);
                else if (shape == 0x90) { if (k % 3 == 2) triangle(m, first + k - 2, first + k - 1, first + k); }
                else if (shape == 0x80) { if (k % 4 == 3) { triangle(m, first + k - 3, first + k - 2, first + k - 1); triangle(m, first + k - 3, first + k - 1, first + k); } }
                else return 0;
            }
        }
        sub->index_count = m->index_count - sub->first_index;
    }
    return 1;
}
