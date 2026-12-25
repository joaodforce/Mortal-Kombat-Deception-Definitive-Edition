/* Flat pictures: takes the place of the GameCube drawing files under the game's 2D and font code (gc_2d.c, gc_font.c),
   and hands renderer.c plain lists of coloured, textured quads. */
#include "libmkparticle/gc_2d.h"
#include "libmkparticle/gc_font.h"
#include "platform/display_metrics.h"
#include "platform/fast_rw.h"
#include "rw/rwcore_types.h"
#include "game/pwrbar.h"
#include "game/settings.h"
#include "places.h"
#include "input.h"
#include "minihud.h"
#include "runtime/fonts.h"
#include <strings.h>
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the lists ---- */

static SpriteList lists[ALL_LISTS];
static int share;      /* scene.h says what each holds */
static int layer = 1;               /* where the flat pictures go */

SpriteList* sprites(int which) { return &lists[which]; }
void sprites_clear(int which) { if (which == 0 && share) which = SHARED_LISTS + share - 1; lists[which].quad_count = lists[which].batch_count = 0; }

void sprites_share(int which) { share = which; }

static const float whole[4] = {-1e6f, -1e6f, 1e6f, 1e6f};
static float box[4] = {-1e6f, -1e6f, 1e6f, 1e6f};

void sprite_pixels(int which, const unsigned char* pixels, int width, int height, int sampling, int from, int to, const SpriteVertex corners[4]) {
    if (which == 0 && share) which = SHARED_LISTS + share - 1;
    SpriteList* l = &lists[which];
    SpriteBatch* b = l->batch_count ? &l->batches[l->batch_count - 1] : 0;
    if (l->quad_count == l->quad_room) l->corners = realloc(l->corners, (l->quad_room = l->quad_room * 2 + 256) * 4 * sizeof *l->corners);
    if (b == 0 || b->pixels != pixels || b->blend_from != from || b->blend_to != to) {
        if (l->batch_count == l->batch_room) l->batches = realloc(l->batches, (l->batch_room = l->batch_room * 2 + 32) * sizeof *l->batches);
        b = &l->batches[l->batch_count++];
        *b = (SpriteBatch){l->quad_count, 0, pixels, width, height, sampling, from, to};
    }
    memcpy(&l->corners[l->quad_count * 4], corners, 4 * sizeof *corners);
    for (int i = 0; i < 4; i++) memcpy(l->corners[l->quad_count * 4 + i].box, box, sizeof box);
    l->quad_count++; b->quads++;
}
void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]) {
    const RwRaster* r = texture ? texture->raster : 0;
    if (texture && (r == 0 || r->unk04 == 0)) return;
    sprite_pixels(which, r ? r->unk04 : 0, r ? r->unk0C : 0, r ? r->unk10 : 0, texture ? texture->filter_flags : 0x3300, from, to, corners);
}

/* The game's screen is 480 high, measured here from the top; the renderer wants 0 to 1. */
static int menu_side;       /* the game's menus and Puzzle Kombat are laid out for 640: on a wider screen they go in the middle */
extern int flow_is_puzzle(void);
int puzzle_side(void) { return flow_is_puzzle() ? (screen_width - 640) / 2 : 0; }
void native_menu_layer(int on) { menu_side = on ? (screen_width - 640) / 2 : puzzle_side(); }

/* Menus of our own shape: their backgrounds reach the sides of a wider screen, and some of their parts stand at its edges.
   screens.cpp says which when it reads them (pad04 of each part): */
static int fill;            /* how far the screen goes on beyond the 640 on either side; 0: a 4:3 screen, or a menu over a fight */
int native_place;
void menus_fill(int on) { fill = on ? (screen_width - 640) / 2 : 0; }
int native_aside(void) { return native_place & PLACE_LEFT ? -fill : native_place & PLACE_RIGHT ? fill : 0; }
void native_widen(Pfx2dObj* o) {
    Pfx2dVert* v = o->verts;
    float start = -fill - 1 - native_aside(), end = 641 + fill - native_aside(), l = v[0].x, r = v[0].x, low = v[0].y, high = v[0].y, u[2] = {0, 0};
    o->native_more = 0;
    if (native_place & (PLACE_LEADS | PLACE_FOLLOWS)) {      /* the menu's courtyard ends just below the PS2's 448 lines: it goes on in a mirror there too */
        for (int i = 0; i < 4; i++) low = fminf(low, v[i].y);
        if (low > 0 && low < 40) o->native_more = 4;
    }
    if (fill == 0) return;
    static Pfx2dVert first;
    if (native_place & PLACE_LEADS) first = v[0];
    if (native_place & PLACE_FOLLOWS) for (int i = 0; i < 4; i++) { v[i].r = first.r; v[i].g = first.g; v[i].b = first.b; v[i].a = first.a; }
    for (int i = 1; i < 4; i++) { l = fminf(l, v[i].x); r = fmaxf(r, v[i].x); low = fminf(low, v[i].y); high = fmaxf(high, v[i].y); }
    for (int i = 0; i < 4; i++) u[v[i].x == r] = v[i].u;
    for (int i = 0; i < 4; i++) if (v[i].x != l && v[i].x != r) {       /* turned: corners beyond a 4:3 screen keep as far from the edge */
        int shade = native_place & PLACE_SHADE && r - l > 320;
        for (int k = 0; k < 4; k++) v[k].x += shade && v[k].x < -20 ? -fill : shade && v[k].x > 640 ? fill : native_aside();
        return;
    }
    if (l == r) return;
    float to_l = l, to_r = r, each = 0;
    if ((native_place & PLACE_STRIP && (!(native_place & PLACE_MIRROR) || r <= 20 || l >= 620)) || (native_place & PLACE_SHADE && r - l < 100 && (r <= 0 || l >= 640))) {        /* or parked there */
        for (int i = 0; i < 4; i++) v[i].a = 0;
        return;
    }
    if (native_place & PLACE_SHADE && o->tex_w <= 32) {     /* larger: a picture was put in its place */
        if (l >= 640 && high - low > 470) { for (int i = 0; i < 4; i++) v[i].a = 0; return; }       /* it hid the end of the background */
        if (l > start && l <= -20) to_l = start;
        if (r < end && r >= 660) to_r = end;
    }
    if (native_place & PLACE_TILES) {
        each = (u[1] - u[0]) / (r - l);
        if (l <= 110) to_l = fminf(l, start);
        if (r >= 590) to_r = fmaxf(r, end);
    }
    for (int i = 0; i < 4; i++) {
        int right = v[i].x == r;
        v[i].x = right ? to_r : to_l;
        v[i].u += each * (right ? to_r - r : to_l - l);
        v[i].x += native_aside();
    }
    if (native_place & PLACE_MIRROR) o->native_more |= (l > start && l <= 45 && !(native_place & PLACE_NOT_LEFT)) | (r < end && r >= 600 && !(native_place & PLACE_NOT_RIGHT)) << 1;
}

static void on_screen(SpriteVertex* v, float x, float y) {
    v->pos[0] = (x + menu_side) / screen_width; v->pos[1] = y / screen_height; v->pos[2] = 0;
}

/* Where each part of the menus is drawn, in the menus' own 640 by 480 with y down: pointer.cpp looks what the mouse is on. */
static const float nothing[5] = {1e6f, 1e6f, -1e6f, -1e6f, 0};
static float drawn[5] = {1e6f, 1e6f, -1e6f, -1e6f, 0};      /* and how well it is seen: a part may have faded away */
void native_drew(float x, float y, int alpha) { drawn[0] = fminf(drawn[0], x); drawn[1] = fminf(drawn[1], y); drawn[2] = fmaxf(drawn[2], x); drawn[3] = fmaxf(drawn[3], y); drawn[4] = fmaxf(drawn[4], alpha); }
void native_box_open(float before[5]) { memcpy(before, drawn, sizeof drawn); memcpy(drawn, nothing, sizeof drawn); }
void native_box_close(void* node, const float before[5]) {
    extern void native_box_keep(void* node, const float box[5]);
    if (drawn[0] <= drawn[2]) native_box_keep(node, drawn);
    drawn[0] = fminf(drawn[0], before[0]); drawn[1] = fminf(drawn[1], before[1]); drawn[2] = fmaxf(drawn[2], before[2]); drawn[3] = fmaxf(drawn[3], before[3]); drawn[4] = fmaxf(drawn[4], before[4]);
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

/* Buttons to touch lie in the lower corners, so the styles' names move up to under the health bars. */
int native_style_y;
void screen_touch(int on) {
    extern void native_realm_sign(int high), native_skip_text(int on);
    extern int mode_of_play;
    native_style_y = !on ? 0 : mode_of_play == 8 ? 318 : 352 + NATIVE_BARS_UP;       /* lessons have their own signs there */
    if (touch_layout() == TOUCH_KONQUEST) native_realm_sign(on);
    if (touch_layout() == TOUCH_TALK) native_skip_text(!on);        /* there is a button that says so */
}

/* Hints in Konquest that name a button which is not on the screen when playing by touch. The sign in the middle is one letter. */
const char* native_words(const char* text) {
    static const char *const said[] = {" to meditate.", " to break the boards"}, *const says[] = {"Tap the calendar to meditate.", "Tap PUNCH to break the boards"};
    if (strncmp(text, "Press ", 6) || !text[6] || native_style_y == 0) return text;       /* that: by touch */
    for (int i = 0; i < 2; i++) if (!strcmp(text + 7, said[i])) return says[i];
    return text;
}

float screen_laid_for(void) { return (float)screen_width / screen_height; }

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
void native2d_init_object(Pfx2dObj* o) { memset(o->gpu, 0, sizeof o->gpu); o->alpha_texture = 0; o->native_keep = o->native_more = 0; }

static const unsigned char* sign_for(unsigned int bit, int playing);
static unsigned int sign_named(const char* name);
static void sign_corners(SpriteVertex v[4], float x, float y, float half);
static int sign_time;           /* one more with every picture of the whole screen */
/* The Krypt's and Konquest's pictures of a button with a word beside it: the word stays, the button is drawn over. All are made alike. */
static int draw_word_and_sign(const Pfx2dObj* o) {
    static const char *const go_on[] = {"OK_BUTTON", "YES_BUTTON", "OPEN_BUTTON", "TRY_AGAIN_BUTTON"}, *const go_back[] = {"NO_BUTTON", "EXIT_BUTTON", "BUTTONCANCEL", "RETURN_BUTTON"};
    enum { MIDDLE = 12, ROOM = 24 };        /* the button's, from the end where it is */
    int found = -1;
    for (int i = 0; i < 4 && found < 0; i++) found = !strncasecmp(o->texture->name, go_on[i], 32) ? 1 : !strncasecmp(o->texture->name, go_back[i], 32) ? 0 : -1;
    const unsigned char* p = found < 0 ? 0 : sign_for(found ? PAD_3 : pointer_usual_back(), 0);
    if (p == 0) return 0;
    float l = 1e6f, r = -1e6f, t = 1e6f, b = -1e6f, wide = o->texture->raster->unk0C;
    for (int i = 0; i < 4; i++) {
        float x = o->x + o->scale_x * o->verts[i].x, y = screen_height - (o->y + o->scale_y * o->verts[i].y);
        l = fminf(l, x); r = fmaxf(r, x); t = fminf(t, y); b = fmaxf(b, y);
    }
    float each = (r - l) / wide, from = found ? 0 : ROOM, to = found ? wide - ROOM : wide;
    SpriteVertex v[4];
    for (int i = 0; i < 4; i++) {
        float x = i < 2 ? from : to; int low = i == 0 || i == 3;
        on_screen(&v[i], l + x * each, low ? b : t); v[i].uv[0] = x / wide; v[i].uv[1] = low;
        v[i].color[0] = o->verts[0].r; v[i].color[1] = o->verts[0].g; v[i].color[2] = o->verts[0].b; v[i].color[3] = o->verts[0].a;
    }
    sprite_add(layer, o->texture, blend_from, blend_to, v);
    sign_corners(v, found ? r - MIDDLE * each : l + MIDDLE * each, (t + b) / 2, MIDDLE * each);
    sprite_pixels(layer, p, BUTTON_SIDE, BUTTON_SIDE, 0x3300, blend_from, blend_to, v);
    return 1;
}
/* the menus' picture of a button */
static int draw_sign(const Pfx2dObj* o) {
    if (draw_word_and_sign(o)) return 1;
    unsigned int bit = sign_named(o->texture->name);
    const unsigned char* p = bit ? sign_for(bit, !pointer_wanted()) : 0;
    if (p == 0) return 0;
    float l = 1e6f, r = -1e6f, t = 1e6f, b = -1e6f;
    SpriteVertex v[4];
    for (int i = 0; i < 4; i++) {
        float x = o->x + o->scale_x * o->verts[i].x, y = screen_height - (o->y + o->scale_y * o->verts[i].y);
        l = fminf(l, x); r = fmaxf(r, x); t = fminf(t, y); b = fmaxf(b, y);
    }
    sign_corners(v, (l + r) / 2, (t + b) / 2, fmaxf(r - l, b - t) * 0.46f);
    for (int i = 0; i < 4; i++) { v[i].color[0] = o->verts[0].r; v[i].color[1] = o->verts[0].g; v[i].color[2] = o->verts[0].b; v[i].color[3] = o->verts[0].a; }
    sprite_pixels(layer, p, BUTTON_SIDE, BUTTON_SIDE, 0x3300, blend_from, blend_to, v);
    return 1;
}

static void add_with_floor(Pfx2dObj* o, const SpriteVertex v[4]) {
    SpriteVertex b[4];
    sprite_add(layer, o->texture, blend_from, blend_to, v);
    if (!(o->native_more & 4)) return;
    float end = fmaxf(fmaxf(v[0].pos[1], v[1].pos[1]), v[2].pos[1]);
    memcpy(b, v, sizeof b);
    for (int i = 0; i < 4; i++) b[i].pos[1] = 2 * end - v[i].pos[1];
    sprite_add(layer, o->texture, blend_from, blend_to, b);
}

void native2d_draw(Pfx2dObj* o) {
    if (controls_hides(o->texture->name) || draw_sign(o)) return;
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
        if (!fill && (most <= side || least >= 1 - side)) return;       /* parked out of sight on a 4:3 screen */
        if (least <= side && most >= 1 - side) for (int i = 0; i < 4; i++) v[i].pos[0] = v[i].pos[0] < 0.5f ? 0 : 1;
    }
    else {                  /* and so does a flash, which starts at the left edge */
        float least = 1, most = 0;
        for (int i = 0; i < 4; i++) { least = fminf(least, v[i].pos[0]); most = fmaxf(most, v[i].pos[0]); }
        if (least <= 0 && most < 1 && most * screen_width >= 640) for (int i = 0; i < 4; i++) v[i].pos[0] = v[i].pos[0] < 0.3f ? 0 : 1;
    }
    for (int side = 0; side < 2; side++) if (o->native_more & 1 << side) {      /* mirrored over and over up to the edge */
        SpriteVertex a[4], b[4];
        float l = fminf(fminf(v[0].pos[0], v[1].pos[0]), v[2].pos[0]), r = fmaxf(fmaxf(v[0].pos[0], v[1].pos[0]), v[2].pos[0]), at = side ? r : l;
        memcpy(a, v, sizeof a);
        for (int n = 0; n < 8 && (side ? at < 1 : at > 0); n++) {       /* each corner stays where the last picture ended, or goes to its other side */
            memcpy(b, a, sizeof b);
            for (int i = 0; i < 4; i++) b[i].pos[0] = 2 * at - a[i].pos[0];
            add_with_floor(o, b);
            memcpy(a, b, sizeof a); at += side ? r - l : l - r;
        }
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
    add_with_floor(o, v);
}

/* ---- the pictures of buttons in menus and texts: what this player presses, on what they hold ---- */

typedef struct Sign { const char* name; unsigned int bit; } Sign;
static unsigned int sign_named(const char* name) {
    static const Sign all[] = {
        {"PS2_X_BTN", PAD_3}, {"PS2_CIRCLE_BTN", PAD_4}, {"PS2_SQUARE_BTN", PAD_1}, {"PS2_TRIANGLE_BTN", PAD_2}, {"PS2_L1_BTN", PAD_STYLE}, {"PS2_R1_BTN", PAD_THROW},
        {"PS2_BUTTONS_X", PAD_3}, {"PS2_BUTTONS_CIRC", PAD_4}, {"PS2_BUTTONS_SQR", PAD_1}, {"PS2_BUTTONS_TRI", PAD_2}, {"PS2_BUTTONS_L1", PAD_STYLE}, {"PS2_BUTTONS_R1", PAD_THROW},
        {"PS2_BUTTONS_L2", PAD_ITEM}, {"PS2_BUTTONS_R2", PAD_BLOCK},
        {"GC_A_BTN", PAD_3}, {"GC_X_BTN", PAD_4}, {"GC_Y_BTN", PAD_2}, {"GC_L_BTN", PAD_STYLE}, {"GC_R_BTN", PAD_THROW}};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strncasecmp(name, all[i].name, 32)) return all[i].bit;
    return strncasecmp(name, "GC_B_BTN", 32) ? 0 : pointer_usual_back();        /* the PS2's select screen has it too, beside CANCEL */
}
/* In these fonts some letters are pictures of buttons. Each place in the list is one of the PAD_ buttons from the lowest on. */
#ifdef MKD_PS2
static const char fight_letters[] = "LRlrABXY", talk_letters[] = "]<[|+={}";
#else
static const char fight_letters[] = "LRlrYXAB", talk_letters[] = "<][|}{+=";
#endif
static const char menu_letters[] = "]>[<+={}";
char native_button_letter(unsigned int bit) { for (int i = 0; i < 8; i++) if (bit == 1u << i) return fight_letters[i]; return ' '; }
static const char* letters_of(const FontFace* face) {
    if (face == font_table[7].slot.face) return fight_letters;
    if (face == font_table[6].slot.face) return talk_letters;
    return !strcasecmp(face->name, "MINIONCOND_14") || !strcasecmp(face->name, "GC_MINIONCOND_14") ? menu_letters : 0;
}
static const unsigned char* sign_for(unsigned int bit, int playing) {
    static unsigned int last_bit; static int last_playing; static const unsigned char* last;       /* one text after the other asks for the same */
    static int picture_of;
    if (picture_of == sign_time && bit == last_bit && playing == last_playing) return last;
    picture_of = sign_time; last_bit = bit; last_playing = playing;
    return last = input_sign(flow_signs_for(), bit, playing);
}
static void sign_corners(SpriteVertex v[4], float x, float y, float half) {
    static const float to[4][2] = {{0, 1}, {0, 0}, {1, 0}, {1, 1}};
    for (int i = 0; i < 4; i++) { on_screen(&v[i], x + (to[i][0] * 2 - 1) * half, y + (to[i][1] * 2 - 1) * half); v[i].uv[0] = to[i][0]; v[i].uv[1] = to[i][1]; }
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
    if (controls_hides("")) return;
    const char* letters = s->face ? letters_of(s->face) : 0;
    int playing = letters == fight_letters || !pointer_wanted();        /* a list of moves is about the fight, wherever it is shown */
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
                float x = left + m[0][0] * px + m[0][1] * py, y = top + m[1][0] * px + m[1][1] * py;
                on_screen(&v[c], x, y); native_drew(x, y, i->rgba[3]);
                v[c].uv[0] = us[c]; v[c].uv[1] = vs[c];
                memcpy(v[c].color, i->rgba, 4);
            }
            const char* sign = letters && q->letter ? strchr(letters, q->letter) : 0;
            const unsigned char* p = !sign ? 0 : letters == fight_letters && hud_button_of(s) == 1 ? input_sign(1, 1u << (sign - letters), 1) : sign_for(1u << (sign - letters), playing);
            if (sign && p == 0 && letters == menu_letters && input_look(0) == LOOK_TOUCH) continue;        /* the words themselves are what to touch */
            if (p) {
                float x = (q->x0 + q->x1) / 2, y = (q->y0 + q->y1) / 2, half = fminf(fmaxf(fabsf(q->x1 - q->x0), fabsf(q->y1 - q->y0)), s->face == font_table[7].slot.face ? 29 : 25) * 0.56f * hypotf(m[0][0], m[0][1]);
                sign_corners(v, left + m[0][0] * x + m[0][1] * y, top + m[1][0] * x + m[1][1] * y, half);
                memcpy(box, whole, sizeof box);
                for (int c = 0; c < 4; c++) memcpy(v[c].color, i->rgba, 4);
                sprite_pixels(layer, p, BUTTON_SIDE, BUTTON_SIDE, 0x3300, blend_from, blend_to, v);
                continue;
            }
            sprite_add(layer, s->face, blend_from, blend_to, v);
            memcpy(box, whole, sizeof box);
        }
    }
}

/* Everything flat that the game wants on the screen now. */
void sprites_gather(void) {
    extern void render_2d_objs(int layer), particles_gather(void);
    extern void pointer_picture(void);
    sign_time++;
    sprites_clear(1); sprites_clear(4); pointer_picture();
    native_menu_layer(0);
    particles_gather();
    blend_from = 5; blend_to = 6;
    render_2d_objs(0);
    { extern void outfits_draw(void); outfits_draw(); }
    motor_seats_draw();
    controls_draw();
    pause_options_draw();
    quests_draw();
    hdr_setup_draw();
}

/* Puzzle Kombat's place and boards. Once every tick, because drawing them also moves them along. */
void sprites_behind(void) {
    extern void render_2d_objs(int layer), render_minigame_list(void);
    extern int __mini_game_display_ctrl;
    sprites_clear(2); sprites_clear(3);
    if (!__mini_game_display_ctrl) return;
    native_menu_layer(0);
    layer = 3; blend_from = 5; blend_to = 6;
    render_2d_objs(1);
    layer = 3;
    render_minigame_list();
    layer = 1;
}
/* image.c, for each picture: the place itself (object 0x601C) stays behind the fighters whatever the boards do. */
void native_picture(int oid) { if (layer != 1) layer = oid == 0x601C ? 2 : 3; }

/* Whether the boards and pieces cover the fighters. During a fatality they are only a dark backdrop to it. */
int boards_in_front(void) {
    extern int puzzle_fatality(void);
    return !(game_settings.extras & EXTRA_PUZZLE_BEHIND) && !puzzle_fatality();
}
