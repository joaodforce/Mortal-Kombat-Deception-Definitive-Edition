/* The windows of our own pages. The pause menu of the mode being played is in memory all the time, so its frame, its background and
   its letters are taken from there and stand to each other as they do in it: Konquest's has red cloth and a stone foot, the other
   modes' brown leather and the dragon. Only the straight parts are longer. */
#include "game/menu.h"
#include "platform/display_metrics.h"
#include "runtime/asset.h"
#include "rw/rwcore_types.h"
#include "scene.h"
#include "window.h"
#include <string.h>

extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);

static const RwTexture* named(const char* name) { return load_named_tga_from_slot(get_pause_menu_ssh(), name); }

/* corners from the lower left on, clockwise */
static void quad(const RwTexture* t, float l, float top, float r, float b, float u0, float v0, float u1, float v1, const unsigned char left[4], const unsigned char right[4]) {
    SpriteVertex v[4];
    memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) {
        int low = i == 0 || i == 3;
        v[i].pos[0] = ((i < 2 ? l : r) + (screen_width - 640) / 2) / screen_width; v[i].pos[1] = (low ? b : top) / screen_height;
        v[i].uv[0] = i < 2 ? u0 : u1; v[i].uv[1] = low ? v1 : v0;
        memcpy(v[i].color, i < 2 ? left : right, 4);
    }
    sprite_add(1, t, 5, 6, v);
}
/* a picture from u = 0 at x0 to u = 1 at x1, which may be on its left */
static void picture(const RwTexture* t, float x0, float top, float x1, float b, float from, float to) {
    static const unsigned char plain[4] = {255, 255, 255, 255};
    float iu = 0.5f / t->raster->unk0C, iv = 0.5f / t->raster->unk10;
    quad(t, x0, top, x1, b, iu, from + iv, 1 - iu, to - iv, plain, plain);
}
void window_box(float l, float t, float r, float b, const unsigned char* c) {
    unsigned char solid[4] = {c[0], c[1], c[2], 255};
    quad(0, l, t, r, b, 0, 0, 0, 0, solid, solid);
}

void window_frame(float l, float t, float r, float b) {
    static const unsigned char edge[3] = {95, 120, 118}, ground[3] = {22, 16, 12}, plain[4] = {255, 255, 255, 255};
    const RwTexture *cloth = named("MC_FRAMEBG"), *leather = cloth ? 0 : named("FRAME6"), *emblem = cloth ? 0 : named("TITLE_PMLOGO4");
    const RwTexture *belt = named("MC_FRAMEBELT"), *dip = named("MC_FRAMEBELTMED"), *bar = named("MC_FRAMEBTM"), *side = named("MC_FRAMESIDE");
    const RwTexture *corner = named("MC_FRAMECORNER"), *roof = named("MC_FRAMEROOF"), *foot = named("MC_FRAMBTMETR"), *key = named("MC_FRAMEBTMETRMED");
    float middle = (l + r) / 2, top = t - 20, end = b + 7, belt_at = top + 53;
    if (!(cloth || leather) || !belt || !bar || !side || !corner || !roof || !foot || !key) {
        window_box(l - 5, t - 5, r + 5, b + 5, edge); window_box(l, t, r, b, ground);
        return;
    }
    if (cloth) picture(cloth, l - 3, top + 18, r + 3, end - 5, 0, 1);
    else quad(leather, l - 1, top + 21, r + 1, end, 0.004f, 0.004f, 0.796f, 0.386f, plain, plain);
    /* the line under the title keeps the shape of its dip and is straight from there to the sides */
    for (int s = -1; s <= 1; s += 2) {
        float out = s < 0 ? l : r, start = middle + s * 138, iu = 0.5f / belt->raster->unk0C, iv = 0.5f / belt->raster->unk10;
        if ((out - start) * s > 0) quad(belt, out, belt_at, start, belt_at + 16, iu, iv, iu, 1 - iv, plain, plain); else start = out;
        picture(belt, start, belt_at, middle + s * 10, belt_at + 16, 0, 1);
        if (dip) picture(dip, middle + s * 14, belt_at + 9, middle, belt_at + 17, 0, 1);
        else quad(belt, middle + s * 10, belt_at, middle, belt_at + 16, 1 - iu, iv, 1 - iu, 1 - iv, plain, plain);
    }
    for (int s = -1; s <= 1; s += 2) {
        float out = s < 0 ? l - 11 : r + 11;        /* where the side's picture begins */
        picture(bar, out - s * 20, end - 16, middle, end + 5, -0.29f, 1);
        picture(side, out, top + 29, out - s * 16, end - 16, 0, 1);
        picture(corner, out - s * 4, end - 16, out - s * 20, end, 0, 1);
        picture(bar, out - s * 112, top + 10, middle, top + 26, 0, 1);
        picture(roof, out - s * 112, top, out + s * 16, top + 32, 0, 1);
        picture(foot, out + s, end, middle + s * 9, end + 16, 0, 1);
    }
    picture(key, middle - 9, end, middle + 9, end + 16, 0, 1);
    if (emblem) quad(emblem, middle - 55, end - 42, middle + 55, end + 60, 0.004f, 0.004f, 0.857f, 0.795f, plain, plain);
}

void window_line(float l, float r, float y, int bright) {
    unsigned char out[4] = {180, 180, 180, 0}, in[4] = {180, 180, 180, bright};
    float middle = (l + r) / 2;
    if (bright > 100) in[0] = in[1] = in[2] = 255;
    quad(0, l, y, middle, y + 1.5f, 0, 0, 0, 0, out, in); quad(0, middle, y, r, y + 1.5f, 0, 0, 0, 0, in, out);
}
void window_row(float l, float r, float t, float b, int chosen) {
    static const unsigned char out[4] = {122, 134, 129, 0}, in[4] = {122, 134, 129, 58};
    if (chosen) {
        float fade = (r - l) * 0.29f;
        quad(0, l + fade / 2, t + 1.5f, l + fade * 1.5f, b, 0, 0, 0, 0, out, in); quad(0, l + fade * 1.5f, t + 1.5f, r - fade * 1.5f, b, 0, 0, 0, 0, in, in);
        quad(0, r - fade * 1.5f, t + 1.5f, r - fade / 2, b, 0, 0, 0, 0, in, out);
    }
    window_line(l, r, t, chosen ? 180 : 14); window_line(l, r, b, chosen ? 180 : 14);
}

#ifdef MKD_PS2
#define LINE_FONT "MINIONCOND_14"
#else
#define LINE_FONT "GC_MINIONCOND_14"
#endif
PfxFontSlot* window_font(int which) {
    static PfxFontSlot line;
    int size = 0;
    if (which == FONT_TITLE) return load_named_font("minionCond_18");        /* one of the game's own; the other comes with the menu */
    line.face = (FontFace*)named(LINE_FONT);
    line.metrics = line.face ? load_named_binary_block(get_pause_menu_ssh(), LINE_FONT "_MET", &size) : 0;
    if (!line.face || !line.metrics) return 0;
    line.face->filter_flags = (line.face->filter_flags & 0xFFFF0000) | 0x3301;      /* smooth, as the menus have them */
    return &line;
}
void window_words(PfxFontSlot* font, const char* text, float x, float y, int middle, const unsigned char* colour) {
    static PfxFontString s;
    if (font == 0 || font->face == 0) return;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    for (PfxFontInstance* i = &s.instance0; i; i = i->next) memcpy(i->rgba, colour, 3);
    pfxfont_begin_render(); pfxfont_string_render(&s, middle ? x - s.width / 2 : x, screen_height - y); pfxfont_end_render();
    pfxfont_string_cleanup(&s);
}
