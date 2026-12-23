/* Flat pictures: takes the place of the GameCube drawing files under the game's 2D and font code (gc_2d.c, gc_font.c),
   and hands renderer.c plain lists of coloured, textured quads. */
#include "libmkparticle/gc_2d.h"
#include "libmkparticle/gc_font.h"
#include "platform/display_metrics.h"
#include "platform/fast_rw.h"
#include "rw/rwcore_types.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the lists ---- */

static SpriteList lists[3];         /* 0 stands in the scene, 1 lies on top of the picture, 2 behind the scene */
static int layer = 1;               /* where the flat pictures go */

SpriteList* sprites(int which) { return &lists[which]; }
void sprites_clear(int which) { lists[which].quad_count = lists[which].batch_count = 0; }

static const float whole[4] = {-1e6f, -1e6f, 1e6f, 1e6f};
static float box[4] = {-1e6f, -1e6f, 1e6f, 1e6f};

void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]) {
    SpriteList* l = &lists[which];
    const RwRaster* r = texture ? texture->raster : 0;
    SpriteBatch* b = l->batch_count ? &l->batches[l->batch_count - 1] : 0;
    if (texture && (r == 0 || r->unk04 == 0)) return;
    if (l->quad_count == l->quad_room) l->corners = realloc(l->corners, (l->quad_room = l->quad_room * 2 + 256) * 4 * sizeof *l->corners);
    if (b == 0 || b->pixels != (r ? r->unk04 : 0) || b->blend_from != from || b->blend_to != to) {
        if (l->batch_count == l->batch_room) l->batches = realloc(l->batches, (l->batch_room = l->batch_room * 2 + 32) * sizeof *l->batches);
        b = &l->batches[l->batch_count++];
        *b = (SpriteBatch){l->quad_count, 0, r ? r->unk04 : 0, r ? r->unk0C : 0, r ? r->unk10 : 0, texture ? texture->filter_flags : 0x3300, from, to};
    }
    memcpy(&l->corners[l->quad_count * 4], corners, 4 * sizeof *corners);
    for (int i = 0; i < 4; i++) memcpy(l->corners[l->quad_count * 4 + i].box, box, sizeof box);
    l->quad_count++; b->quads++;
}

/* The game's screen is 480 high, measured here from the top; the renderer wants 0 to 1. */
static int menu_side;       /* the game's menus and Puzzle Kombat are laid out for 640: on a wider screen they go in the middle */
extern int flow_is_puzzle(void);
int puzzle_side(void) { return flow_is_puzzle() ? (screen_width - 640) / 2 : 0; }
void native_menu_layer(int on) { menu_side = on ? (screen_width - 640) / 2 : puzzle_side(); }

static void on_screen(SpriteVertex* v, float x, float y) {
    v->pos[0] = (x + menu_side) / screen_width; v->pos[1] = y / screen_height; v->pos[2] = 0;
}

/* A wider screen than 4:3: more room at the sides. The bars and the styles' names stay as far from the edges as on a 4:3 screen,
   the timer in the middle, and the bars grow to meet it. */
void screen_shape(float wide_over_high) {
    extern int PB_CNTR_RING_X, FSTYLE_RGHT_END_X, FSTYLE_RGHT_START_X, native_bar_extra;
    screen_height = 480;
    screen_width = wide_over_high > 4 / 3.0f ? (int)(480 * wide_over_high / 2 + 0.5f) * 2 : 640;
    native_bar_extra = (screen_width - 640) / 2;
    PB_CNTR_RING_X = 0x100 + native_bar_extra;
    FSTYLE_RGHT_START_X = screen_width; FSTYLE_RGHT_END_X = screen_width - 0xF;
}

/* ---- render states: only the blending matters to flat pictures ---- */

static int blend_from = 5, blend_to = 6;
void set_render_state(int state, int value) { if (state == 10) blend_from = value; if (state == 11) blend_to = value; }
int RwRenderStateSet_SRCBLEND_DESTBLEND(int from, int to) { blend_from = from; blend_to = to; return 1; }
void RwRenderStateSet_rwRENDERSTATEVERTEXALPHAENABLE(int on) {}
void RwRenderStateSet_rwRENDERSTATECULLMODE(int mode) {}
void RwRenderStateSet_rwRENDERSTATEZTESTENABLE(int on) {}
void RwRenderStateSet_rwRENDERSTATEZWRITEENABLE(int on) {}
void RwRenderStateSet_rwRENDERSTATETEXTUREFILTER(int filter) {}

/* ---- pictures ---- */

int native2d_init(int pool_size) { return 1; }
void native2d_begin_render(void) {}
void native2d_end_render(void) {}
void native2d_set_renderstate(void) {}
void native2d_reset_renderstate(void) {}
void native2d_instance_geometry(Pfx2dObj* o) {}         /* native2d_draw works it out */
void native2d_init_object(Pfx2dObj* o) { memset(o->gpu, 0, sizeof o->gpu); o->alpha_texture = 0; o->native_keep = 0; }

void native2d_draw(Pfx2dObj* o) {
    const RwRaster* r = o->texture->raster;
    float w = r->unk28, h = r->unk2C;
    SpriteVertex v[4];
    for (int i = 0; i < 4; i++) {
        on_screen(&v[i], o->x + o->scale_x * o->verts[i].x, screen_height - (o->y + o->scale_y * o->verts[i].y));
        v[i].uv[0] = (0.5f + (w - 1) * o->verts[i].u) / w;
        v[i].uv[1] = (0.5f + (h - 1) * (1 - o->verts[i].v)) / h;
        v[i].color[0] = o->verts[i].r; v[i].color[1] = o->verts[i].g; v[i].color[2] = o->verts[i].b; v[i].color[3] = o->verts[i].a;
    }
    if (menu_side) {        /* what dims the whole screen dims all of the wider one */
        float least = 1, most = 0;
        for (int i = 0; i < 4; i++) { least = fminf(least, v[i].pos[0]); most = fmaxf(most, v[i].pos[0]); }
        float side = (menu_side + 1.0f) / screen_width;
        if (most <= side || least >= 1 - side) return;      /* parked out of sight on a 4:3 screen */
        if (least <= side && most >= 1 - side) for (int i = 0; i < 4; i++) v[i].pos[0] = v[i].pos[0] < 0.5f ? 0 : 1;
    }
    else {                  /* and so does a flash, which starts at the left edge */
        float least = 1, most = 0;
        for (int i = 0; i < 4; i++) { least = fminf(least, v[i].pos[0]); most = fmaxf(most, v[i].pos[0]); }
        if (least <= 0 && most < 1 && most * screen_width >= 640) for (int i = 0; i < 4; i++) v[i].pos[0] = v[i].pos[0] < 0.3f ? 0 : 1;
    }
    float drawn = fabsf(v[2].pos[0] - v[1].pos[0]) * screen_width;
    if (o->native_keep && drawn > w) {        /* two parts: the kept columns, on the side where the picture begins, and the stretched rest */
        int mirrored = v[1].uv[0] > v[2].uv[0], first = mirrored ? 2 : 0;       /* corners 0 and 1 are on the left, 2 and 3 on the right */
        SpriteVertex a[4], b[4];
        float at = o->native_keep / drawn, u = o->native_keep / w;
        memcpy(a, v, sizeof a); memcpy(b, v, sizeof b);
        for (int i = 0; i < 2; i++) {
            SpriteVertex *outer = &v[first + i], *inner = &v[(first + 2) % 4 + i];
            a[(first + 2) % 4 + i].pos[0] = b[first + i].pos[0] = outer->pos[0] + (inner->pos[0] - outer->pos[0]) * at;
            a[(first + 2) % 4 + i].uv[0] = b[first + i].uv[0] = u;
        }
        for (int i = 0; i < 4; i++) if (o->native_keep == (int)w - 1) b[i].uv[0] = (w - 0.5f) / w;       /* the last column alone, not a blend with the one before */
        sprite_add(layer, o->texture, blend_from, blend_to, a);
        sprite_add(layer, o->texture, blend_from, blend_to, b);
        return;
    }
    sprite_add(layer, o->texture, blend_from, blend_to, v);
}

/* ---- text: each run of letters keeps its quads in the space the font code gives it ---- */

int nativefont_system_init(void) { return 1; }
int nativefont_estimate_geometry_size(int letters) { return letters * (int)sizeof(NativeFontQuad) + 64; }
void nativefont_instance_lock(PfxFontInstance* i) { if (i && !i->locked) { i->locked = 1; i->dl = i->verts; i->dl_size = 0; } }
void nativefont_instance_unlock(PfxFontInstance* i) { if (i) i->locked = 0; }
void nativefont_instance_addglyph(PfxFontString* s, PfxFontInstance* i, NativeFontQuad* q) {
    if (q == 0 || !i->locked || i->dl == 0) return;
    if ((char*)i->dl + (i->dl_size + 1) * sizeof *q > (char*)i->verts_raw + i->verts_bytes) return;
    ((NativeFontQuad*)i->dl)[i->dl_size++] = *q;
}
void nativefont_begin_render(void) { blend_from = 5; blend_to = 6; }
void nativefont_end_render(void) {}
void nativefont_string_cleanup(PfxFontString* s) {}
void pfxfont_release_delayed_vertex_buffers(void) {}

void nativefont_string_render(PfxFontString* s, float x, float y) {
    const float (*m)[4] = (const float (*)[4])s->transform->elements;
    float left = floorf(0.5f + m[3][0] + x), top = floorf(0.5f + m[3][1] + screen_height - y);
    for (PfxFontInstance* i = &s->instance0; i; i = i->next) {
        const NativeFontQuad* q = i->dl;
        for (unsigned int k = 0; q && k < i->dl_size; k++, q++) {
            float xs[4] = {q->x0, q->x0, q->x1, q->x1}, ys[4] = {q->y1, q->y0, q->y0, q->y1};
            float us[4] = {q->u0, q->u0, q->u1, q->u1}, vs[4] = {q->v1, q->v0, q->v0, q->v1};
            /* enlarged letters would show the edge of their neighbours in the picture: stay within this one's own texels */
            const RwRaster* r = s->face ? s->face->raster : 0;
            float iu = r && r->unk0C ? 0.5f / r->unk0C : 0, iv = r && r->unk10 ? 0.5f / r->unk10 : 0;
            box[0] = fminf(q->u0, q->u1) + iu; box[1] = fminf(q->v0, q->v1) + iv; box[2] = fmaxf(q->u0, q->u1) - iu; box[3] = fmaxf(q->v0, q->v1) - iv;
            SpriteVertex v[4];
            for (int c = 0; c < 4; c++) {
                float px = truncf(xs[c]), py = truncf(ys[c]);
                on_screen(&v[c], left + m[0][0] * px + m[0][1] * py, top + m[1][0] * px + m[1][1] * py);
                v[c].uv[0] = us[c]; v[c].uv[1] = vs[c];
                memcpy(v[c].color, i->rgba, 4);
            }
            sprite_add(layer, s->face, blend_from, blend_to, v);
            memcpy(box, whole, sizeof box);
        }
    }
}

/* Everything flat that the game wants on the screen now. */
void sprites_gather(void) {
    extern void render_2d_objs(int layer), particles_gather(void);
    sprites_clear(1);
    native_menu_layer(0);
    particles_gather();
    blend_from = 5; blend_to = 6;
    render_2d_objs(0);
}

/* Puzzle Kombat's boards, with the little fighters in front of them. Once every tick, because drawing them also moves them along. */
void sprites_behind(void) {
    extern void render_2d_objs(int layer), render_minigame_list(void);
    extern int __mini_game_display_ctrl;
    sprites_clear(2);
    if (!__mini_game_display_ctrl) return;
    native_menu_layer(0);
    layer = 2; blend_from = 5; blend_to = 6;
    render_2d_objs(1);
    render_minigame_list();
    layer = 1;
}
