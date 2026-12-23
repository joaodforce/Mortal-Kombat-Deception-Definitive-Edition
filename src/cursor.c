/* The mouse pointer: Scorpion's spear. It is drawn once at the start from the model on the player's own disc, by this file and
   not by the graphics chip, so that the system can move it: then it never lags behind the hand. */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "scene.h"

enum { SIDE = 48, FINE = 6, ROOM = 4096 };      /* points on the screen, dots looked at for each dot of the picture along one side, triangles */
typedef struct Corner { float pos[3], normal[3], uv[2]; } Corner;
static struct { Corner at[3]; const unsigned char* pixels; int width, height; } *piece;
static int pieces;
static SDL_Cursor* cursor;

/* The spear lies along z in its file, with the point at the far end. Here it points up and to the left, seen a little from the side. */
static void turn(const float from[3], float to[3]) {
    static const float ROLL = 0.35f, LEAN = 0.74f;     /* around its own length, and away from upright */
    float across = from[0] * cosf(ROLL) - from[1] * sinf(ROLL), toward = from[0] * sinf(ROLL) + from[1] * cosf(ROLL), along = from[2];
    to[0] = across * cosf(LEAN) - along * sinf(LEAN);
    to[1] = -across * sinf(LEAN) - along * cosf(LEAN);      /* down the screen */
    to[2] = toward;
}

/* From stage.c, for each part of the model, while it is loaded. The pictures it names have to stay until cursor_make. */
void cursor_part(const NativeMesh* mesh, const SceneMaterial* materials, int count) {
    if (piece == 0) piece = SDL_calloc(ROOM, sizeof *piece);
    for (int s = 0; piece && s < mesh->sub_count; s++) {
        const NativeSubMesh* sub = &mesh->subs[s];
        const SceneMaterial* m = sub->material < count ? &materials[sub->material] : 0;
        for (unsigned int i = 0; i + 2 < sub->index_count && pieces < ROOM; i += 3, pieces++) {
            for (int k = 0; k < 3; k++) {
                const NativeVertex* v = &mesh->vertices[mesh->indices[sub->first_index + i + k]];
                turn(v->pos, piece[pieces].at[k].pos); turn(v->normal, piece[pieces].at[k].normal);
                memcpy(piece[pieces].at[k].uv, v->uv, sizeof v->uv);
            }
            if (m) { piece[pieces].pixels = m->pixels; piece[pieces].width = m->width; piece[pieces].height = m->height; }
        }
    }
}

static void picture_at(const unsigned char* pixels, int w, int h, float u, float v, float out[3]) {
    float x = (u - floorf(u)) * w - 0.5f, y = (v - floorf(v)) * h - 0.5f, fx = x - floorf(x), fy = y - floorf(y);
    int x0 = ((int)floorf(x) + w) % w, y0 = ((int)floorf(y) + h) % h, x1 = (x0 + 1) % w, y1 = (y0 + 1) % h;
    for (int c = 0; c < 3; c++)
        out[c] = (pixels[(y0 * w + x0) * 4 + c] * (1 - fx) + pixels[(y0 * w + x1) * 4 + c] * fx) * (1 - fy) + (pixels[(y1 * w + x0) * 4 + c] * (1 - fx) + pixels[(y1 * w + x1) * 4 + c] * fx) * fy;
}

static float unit(float v[3]) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) for (int i = 0; i < 3; i++) v[i] /= l; return l; }

/* Colour and depth of the spear on a square of n dots; the picture's tip goes to (tip, tip). */
static void paint(float* color, float* depth, int n, float tip) {
    float light[3] = {-0.55f, -0.6f, 0.75f}, half[3], low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    unit(light); half[0] = light[0]; half[1] = light[1]; half[2] = light[2] + 1; unit(half);
    for (int p = 0; p < pieces; p++) for (int k = 0; k < 3; k++) for (int c = 0; c < 2; c++) {
        low[c] = fminf(low[c], piece[p].at[k].pos[c]); high[c] = fmaxf(high[c], piece[p].at[k].pos[c]);
    }
    float scale = (n - tip * 2.6f) / fmaxf(high[0] - low[0], high[1] - low[1]);
    for (int p = 0; p < pieces; p++) {
        float q[3][3];
        for (int k = 0; k < 3; k++) { for (int c = 0; c < 2; c++) q[k][c] = (piece[p].at[k].pos[c] - low[c]) * scale + tip; q[k][2] = piece[p].at[k].pos[2]; }
        float whole = (q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (q[1][1] - q[0][1]);
        if (fabsf(whole) < 1e-6f) continue;
        int x0 = SDL_max(0, (int)fminf(q[0][0], fminf(q[1][0], q[2][0]))), x1 = SDL_min(n - 1, (int)fmaxf(q[0][0], fmaxf(q[1][0], q[2][0])));
        int y0 = SDL_max(0, (int)fminf(q[0][1], fminf(q[1][1], q[2][1]))), y1 = SDL_min(n - 1, (int)fmaxf(q[0][1], fmaxf(q[1][1], q[2][1])));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f - q[0][0], py = y + 0.5f - q[0][1], w[3], normal[3] = {0}, uv[2] = {0}, base[3] = {150, 150, 150};
            w[1] = (px * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * py) / whole;
            w[2] = ((q[1][0] - q[0][0]) * py - px * (q[1][1] - q[0][1])) / whole;
            w[0] = 1 - w[1] - w[2];
            if (w[0] < -1e-5f || w[1] < -1e-5f || w[2] < -1e-5f) continue;
            float z = w[0] * q[0][2] + w[1] * q[1][2] + w[2] * q[2][2];
            if (z <= depth[y * n + x]) continue;
            depth[y * n + x] = z;
            for (int k = 0; k < 3; k++) { for (int c = 0; c < 3; c++) normal[c] += w[k] * piece[p].at[k].normal[c]; for (int c = 0; c < 2; c++) uv[c] += w[k] * piece[p].at[k].uv[c]; }
            unit(normal); if (normal[2] < 0) for (int c = 0; c < 3; c++) normal[c] = -normal[c];
            if (piece[p].pixels) picture_at(piece[p].pixels, piece[p].width, piece[p].height, uv[0], uv[1], base);
            float lit = 0.55f + 1.15f * fmaxf(0, normal[0] * light[0] + normal[1] * light[1] + normal[2] * light[2]);
            float gleam = 170 * powf(fmaxf(0, normal[0] * half[0] + normal[1] * half[1] + normal[2] * half[2]), 24);
            for (int c = 0; c < 3; c++) color[(y * n + x) * 3 + c] = fminf(255, base[c] * lit + gleam);
        }
    }
}

/* One picture of the pointer: the spear, a dark line around it so that it shows on anything, and a soft shadow. */
static SDL_Surface* draw(int side, float scale) {
    int n = side * FINE;
    float *color = SDL_calloc((size_t)n * n, 3 * sizeof(float)), *depth = SDL_malloc((size_t)n * n * sizeof(float)), *cover = SDL_calloc((size_t)side * side, sizeof(float)), *line = SDL_calloc((size_t)side * side, sizeof(float));
    SDL_Surface* s = SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGBA32);
    if (color && depth && cover && line && s) {
        for (int i = 0; i < n * n; i++) depth[i] = -1e9f;
        paint(color, depth, n, 2.2f * scale * FINE);
        for (int i = 0; i < n * n; i++) if (depth[i] > -1e9f) cover[i / n / FINE * side + i % n / FINE] += 1.0f / (FINE * FINE);
        float wide = 1.15f * scale, soft = 1.6f * scale; int reach = (int)ceilf(wide) + 1, far = (int)ceilf(soft * 2.5f);
        for (int y = 0; y < side; y++) for (int x = 0; x < side; x++)
            for (int b = -reach; b <= reach; b++) for (int a = -reach; a <= reach; a++) {
                int u = x + a, v = y + b;
                if (u < 0 || v < 0 || u >= side || v >= side) continue;
                float near = wide + 0.5f - sqrtf(a * a + b * b);
                line[y * side + x] = fmaxf(line[y * side + x], cover[v * side + u] * fminf(1, fmaxf(0, near)));
            }
        for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
            float shade = 0, all = 0, sum[3] = {0}, *c = &cover[y * side + x];
            for (int b = -far; b <= far; b++) for (int a = -far; a <= far; a++) {
                int u = x + a - (int)lroundf(1.2f * scale), v = y + b - (int)lroundf(1.8f * scale);
                float w = expf(-(a * a + b * b) / (2 * soft * soft));
                all += w; if (u >= 0 && v >= 0 && u < side && v < side) shade += w * line[v * side + u];
            }
            for (int b = 0; b < FINE; b++) for (int a = 0; a < FINE; a++) for (int k = 0; k < 3; k++) sum[k] += color[((y * FINE + b) * n + x * FINE + a) * 3 + k] / (FINE * FINE);
            float dark = fmaxf(line[y * side + x], *c), under = dark + (1 - dark) * 0.5f * shade / all;
            unsigned char* out = (unsigned char*)s->pixels + y * s->pitch + x * 4;
            for (int k = 0; k < 3; k++) out[k] = (unsigned char)(under > 0 ? fminf(255, sum[k] / under) : 0);
            out[3] = (unsigned char)lroundf(255 * under);
        }
    } else { SDL_DestroySurface(s); s = 0; }
    SDL_free(color); SDL_free(depth); SDL_free(cover); SDL_free(line);
    return s;
}

static SDL_Surface* pictures;       /* for a usual screen, and with it those for finer ones */
/* Once all parts are there. Without them, the system's own pointer stays. */
void cursor_make(void) {
    static const float finer[] = {1.5f, 2, 3};
    if (pieces) pictures = draw(SIDE, 1);
    for (size_t i = 0; pictures && i < SDL_arraysize(finer); i++) {
        SDL_Surface* more = draw((int)(SIDE * finer[i]), finer[i]);
        if (more) { SDL_AddSurfaceAlternateImage(pictures, more); SDL_DestroySurface(more); }
    }
    SDL_free(piece); piece = 0; pieces = 0;
    if (pictures && getenv("MKD_CURSOR")) {        /* a test: the pictures as files */
        int count = 0; SDL_Surface** all = SDL_GetSurfaceImages(pictures, &count);
        for (int i = 0; i < count; i++) { char name[600]; SDL_snprintf(name, sizeof name, "%s-%d.png", getenv("MKD_CURSOR"), all[i]->w); SDL_SavePNG(all[i], name); }
        SDL_free(all);
    }
}
/* With the window. */
void cursor_show(void) {
    if (pictures == 0) return;
    cursor = SDL_CreateColorCursor(pictures, 2, 2);
    if (cursor) SDL_SetCursor(cursor); else fprintf(stderr, "the pointer: %s\n", SDL_GetError());
    SDL_DestroySurface(pictures); pictures = 0;
}
