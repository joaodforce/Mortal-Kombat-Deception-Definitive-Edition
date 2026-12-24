/* The places and sizes of the bars are those of a fight (game/src/game/pwrbar.c), so that everything sits where one knows it from there. */
#include "runtime/outlive.h"
#include "game/controller.h"
#include "game/controller_types.h"
#include "game/game_info.h"
#include "game/pselect.h"
#include "game/plyr_globals.h"
#include "runtime/image.h"
#include "runtime/mk_proc.h"
#include "runtime/section.h"
#define random game_random
#include "runtime/utils.h"
#undef random
#include "might.h"
#include "minihud.h"
#include "scene.h"
#include <stdio.h>
#include <string.h>

extern int BAR_BACK_X, native_bar_extra, screen_width;
enum { GAMEART = 0x10005, LINE = 0x20012, BACK, BACK_END, SKULL = 0x20018, RING = 0x20016, KOIN = 0x2002D, WHITE = 0x10018, TITLES = 17 };
static ScreenObj* fill[2];
static float length(void) { return 262.0f + native_bar_extra; }
static float inner(void) { return BAR_BACK_X + 24.0f + length(); }     /* where a bar meets the ring */

void hud_load(void) { load_font(TITLES); load_font(7); load_font(5); load_font(4); load_font(1); memset(fill, 0, sizeof fill); }

static ScreenObj* turned(int id, int i, int priority) {
    union { int word; ScreenObjFlags bits; } f = {0};
    f.bits.flip_u = i;
    return load_2d_pfxobj(GAMEART, HUD, id, f.word, priority);
}
/* A piece of a bar's own shape, from `from` to `to`, counted from the ring outwards. */
static void piece(ScreenObj* o, int i, float from, float to) {
    float slant = to > from ? 7 : 0, a = inner() - to * length(), b = inner() - from * length();
    float x[4] = {a, a - slant, b, b}, y[4] = {417, 431, 431, 417};
    for (int k = 0; k < 4; k++) {
        int n = i ? (int[]){3, 2, 1, 0}[k] : k;
        o->pfx2d->verts[n].x = i ? screen_width - x[k] : x[k]; o->pfx2d->verts[n].y = y[k];
    }
    o->flag_bits.on = 0; o->pfx2d->mirror = 1;
}
void hud_player(int i, const PlyrInfo* plyr, int bar) {
    const char* name = global_player_data[plyr->player_index].name;
    if (bar) {
        int wide = 256 + native_bar_extra, x = i ? screen_width - (BAR_BACK_X + wide) : BAR_BACK_X;
        ScreenObj *back = turned(BACK, i, 0x28), *end = load_2d_pfxobj(GAMEART, HUD, BACK_END, 0, 0x28);
        if (back) {
            back->x = x; back->y = 0x189; back->pfx2d->native_keep = 40;
            back->pfx2d->verts[2].x = back->pfx2d->verts[3].x = wide;
        }
        if (end) {
            end->x = i ? screen_width / 2 : x + wide; end->y = 0x189;
            end->pfx2d->verts[2].x = end->pfx2d->verts[3].x = i ? x - end->x : screen_width / 2 - end->x;
            end->pfx2d->verts[2].u = end->pfx2d->verts[3].u = 26 / 31.0f;
        }
        if ((fill[i] = turned(LINE, i, 0x29))) hud_fill(i, 0);
    }
    if (i) string_right_xy(HUD, 5, name, screen_width - (BAR_BACK_X + 0x23), 0x1A3, 0x26);
    else string_left_xy(HUD, 5, name, BAR_BACK_X + 0x23, 0x1A3, 0x26);
}
void hud_ring(void) { load_2d_pfxobj_xy(GAMEART, HUD, RING, 0, screen_width / 2 - 64, 0x165, 0x27); }
void hud_fill(int i, float share) { if (fill[i]) piece(fill[i], i, 0, share); }
void hud_mark(int i, float share) {
    ScreenObj *line = load_2d_pfxobj(0, HUD, WHITE, 0, 0x28), *skull = load_2d_pfxobj(GAMEART, HUD, SKULL, 0, 0x27);
    float at = inner() - share * length(), half = 1.5f / length();
    if (line) { piece(line, i, share - half, share + half); }
    if (skull) { skull->x = (i ? screen_width - at + 3 : at - 3) - skull->pfx2d->tex_w / 2; skull->y = 417 - 20; }
}
void hud_prize(const char* name, int points, int people) {
    char text[12];
    sprintf(text, "%d", points);
    if (people == 1) {
        int right = screen_width - (BAR_BACK_X + 0x23);
        string_right_xy(HUD_PRIZE, 5, name, right, 0x1A3, 0x26);
        load_2d_pfxobj_xy(GAMEART, HUD_PRIZE, KOIN + 5, 0, right - 32, 0x1A3 - 36, 0x26);
        string_right_xy(HUD_PRIZE, 1, text, right - 36, 0x1A3 - 30, 0x26);
    } else {
        int half = get_string_width_by_font_num(1, text) / 2;
        string_center_xy(HUD_PRIZE, 5, name, screen_width / 2, 0x158, 0x26);
        string_center_xy(HUD_PRIZE, 1, text, screen_width / 2, 0x13A, 0x26);
        load_2d_pfxobj_xy(GAMEART, HUD_PRIZE, KOIN + 5, 0, screen_width / 2 - half - 36, 0x13A - 6, 0x26);
        load_2d_pfxobj_xy(GAMEART, HUD_PRIZE, KOIN + 2, 0, screen_width / 2 + half + 4, 0x13A - 6, 0x26);
    }
}
void hud_clock(int seconds) {
    char text[8];
    del_string_obj_by_id(HUD_CLOCK);
    if (seconds < 0) return;
    sprintf(text, "%02d", seconds);
    string_center_xy(HUD_CLOCK, 4, text, screen_width / 2, 0x196, 0x20);
}
void hud_words(int line, const char* text, int x, int y, int color, float size) {
    static const unsigned char colors[4][3] = {{255, 255, 255}, {90, 255, 70}, {255, 60, 40}, {255, 190, 60}};
    StringObj* s = string_center_xy(HUD_WORDS + line, TITLES, text, x, y, 0x1C);
    if (s == 0) return;
    for (PfxFontInstance* p = &s->pfx.instance0; p; p = p->next) memcpy(p->rgba, colors[color], 3);
    float m[16] = {size, 0, 0, 0, 0, size, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    pfxfont_set_transform(&s->pfx, m);
    s->render_x -= (size - 1) * s->text_w / 2; s->render_y += (size - 1) * s->text_h / 2;
}
void hud_fade(int oid, int from, int to, int ticks) {
    for (int i = 0; i <= ticks; i++) { pfx_2d_obj_set_alpha_by_id(oid, from + (to - from) * i / ticks); _mkproc_sleep_ticks = 1; aproc->vtbl->sleep(); }
}

static OUTLIVES const PfxFontString* second[8];         /* player two's */
void hud_button(int oid, int player, unsigned int bit, int x, int y) {
    extern char native_button_letter(unsigned int bit);
    char text[2] = {native_button_letter(bit), 0};
    StringObj* s = string_center_xy(oid, 7, text, x, y, 0x1C);
    for (int i = 0; s && i < 8; i++) if (second[i] == &s->pfx) second[i] = 0;
    if (s && player) for (int i = 0; i < 8; i++) if (second[i] == 0) { second[i] = &s->pfx; break; }
}
int hud_button_of(const PfxFontString* s) {
    if (!might_on()) { memset(second, 0, sizeof second); return -1; }
    for (int i = 0; i < 8; i++) if (second[i] == s) return 1;
    return 0;
}
unsigned int hud_pressed(const PlyrInfo* p) {
    unsigned int does = 0;
    if (p->pad_index < 0 || p->pad_index >= 4) return 0;
    const GcPadSlot* pad = &g_game_info.pads[p->pad_index];
    const SwitchMapEntry* map = pad->switch_map;
    if (map == 0) return pad->edge;
    for (int i = 0; i < 16; i++) if (map[i].mask & pad->edge) does |= default_switch_map[i].mask;
    return does | (pad->edge & (PAD_START | PAD_UP | PAD_DOWN));
}
int hud_paused(void) { return find_mkproc_pid(0x208B) != 0; }
