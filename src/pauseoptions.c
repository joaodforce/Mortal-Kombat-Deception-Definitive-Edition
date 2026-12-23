/* OPTIONS in the pause menu: what can change while playing and leaves the game itself as it is. The page lies at the side, over the
   paused picture without the menu's dimming, so that each change shows at once. It is saved when the page closes.
   Everything here but the drawing is part of the game and goes by the buttons alone. So online it runs on both computers alike and
   can be gone back over; only the one of the player who paused shows the page and changes anything. */
#include "game/settings.h"
#include "game/game_info.h"
#include "platform/display_metrics.h"
#include "runtime/fonts.h"
#include "runtime/mk_proc.h"
#include "online.h"
#include "scene.h"
#include "look.h"
#include <stdio.h>
#include <string.h>

extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);
extern void menu_sound(int sound), sound_setting(int which, float volume), sound_through_pause(int on);
extern PfxFontSlot* pause_font(int which);
extern int pause_player;

enum { STEPS, SWITCH, BLOOD, VOLUME, RULE, PAGE };        /* RULE: a switch that online both players share; PAGE: opens a page of its own */
enum { ROWS = 12, HDR = 2, ROW = 23, TOP = 122, WIDE = 330 };
static const struct { const char* name; int kind, id; } rows[ROWS] = {
    {"CRT LOOK", STEPS}, {"TEXTURE FILTER", SWITCH}, {"HDR", SWITCH}, {"DEEP BLACKS", SWITCH}, {"BLOOD LEVEL", BLOOD}, {"DARK FATALITIES", RULE},
    {"GAME MUSIC", VOLUME, 0}, {"ENVIRONMENT", VOLUME, 1}, {"ANNOUNCER", VOLUME, 2}, {"EFFECTS", VOLUME, 3}, {"SPEECH", VOLUME, 4}, {"CONTROLS", PAGE}};
static int open, row, closing, changed, repeat;
static unsigned int before;

/* Without blood there are no fatalities: that is for the menu before the fight. */
static int there(int r) { return rows[r].kind == RULE || rows[r].kind == PAGE ? !online_on() : rows[r].kind == BLOOD ? !online_on() && game_settings.blood_level > 0 : 1; }
static int mine(void) { return !online_on() || online_me() == pause_player; }
int pause_options_up(void) { return open; }
int pause_options_drawn(void) { return open && mine(); }
void pause_options_open(void) { open = 1; row = 0; before = ~0u; changed = 0; repeat = 0; if (!online_on()) sound_through_pause(1); }

static int value(int r) {
    if (rows[r].kind == PAGE) return 0;
    if (rows[r].kind == VOLUME) return (get_volume(rows[r].id) + 5) / 10;
    switch (r) {
    case 0: return get_crt_look();
    case 1: return get_texture_filter();
    case HDR: return (game_settings.extras & EXTRA_HDR) != 0;
    case 3: return (game_settings.extras & EXTRA_DEEP_BLACKS) != 0;
    case 4: return game_settings.blood_level;
    default: return !game_settings.lit_finishers;
    }
}
static int least(int r) { return rows[r].kind == BLOOD; }
static int most(int r) { int k = rows[r].kind; return k == STEPS || k == VOLUME ? 10 : k == BLOOD ? 3 : 1; }
static void set(int r, int v) {
    if (!mine() || v < least(r) || v > most(r) || v == value(r)) return;
    changed = 1;
    if (rows[r].kind == VOLUME) { set_volume(rows[r].id, v * 10); sound_setting(rows[r].id, game_settings.volume[rows[r].id]); return; }
    switch (r) {
    case 0: set_crt_look(v); break;
    case 1: set_texture_filter(v); break;
    case HDR:
        if (v && !online_on()) hdr_setup_open();        /* its pages would stop one of the two games only */
        game_settings.extras = v ? game_settings.extras | EXTRA_HDR : game_settings.extras & ~EXTRA_HDR;
        break;
    case 3: game_settings.extras = v ? game_settings.extras | EXTRA_DEEP_BLACKS : game_settings.extras & ~EXTRA_DEEP_BLACKS; break;
    case 4: game_settings.blood_level = v; break;
    default: game_settings.lit_finishers = !v; break;
    }
}
static void heard(void) { menu_sound(0); }

/* Every tick: takes the buttons of both while the page is up. */
void pause_options(unsigned int held[2]) {
    int owner = 0;
    if (closing && !(held[0] | held[1])) closing = 0;
    if (!open && !closing) return;
    for (int i = 0; i < 2; i++) if (g_game_info.pads[i].player && g_game_info.pads[i].player->plyr_num == pause_player) owner = i;
    unsigned int now = online_on() ? held[owner] : held[0] | held[1], pressed = now & ~before;
    before = now;
    held[0] = held[1] = 0;
    if (!open) return;
    if (find_mkproc_pid(0x208B) == 0 && find_mkproc_pid(0x902B) == 0) { open = 0; sound_through_pause(0); return; }
    int along = now & (PAD_LEFT | PAD_RIGHT), way = (pressed & PAD_RIGHT) ? 1 : (pressed & PAD_LEFT) ? -1 : 0, go = (pressed & PAD_DOWN) ? 1 : (pressed & PAD_UP) ? -1 : 0;
    repeat = along ? repeat + 1 : 0;
    if (repeat > 24 && repeat % 6 == 0 && most(row) == 10) way = along & PAD_RIGHT ? 1 : -1;
    if (go) { do row = (row + go + ROWS) % ROWS; while (!there(row)); heard(); }
    else if (rows[row].kind == PAGE && pressed & PAD_3) { heard(); controls_open(1); }
    else if (rows[row].kind == PAGE && way) {}
    else if (way || (pressed & PAD_3 && most(row) < 10)) {
        if (most(row) == 1) set(row, !value(row));
        else if (way) set(row, value(row) + way);
        else set(row, value(row) == most(row) ? least(row) : value(row) + 1);
        heard();
    } else if (pressed & (PAD_1 | PAD_2 | PAD_4 | PAD_START)) {
        open = 0; closing = 1; heard(); sound_through_pause(0);
        if (changed && !online_on()) look_save(1);      /* online it is saved after the match: flow.c */
    }
}

static float left(void) { return -(screen_width - 640) / 2 + 24; }
static float top_of(int r) { int n = 0; for (int i = 0; i < r; i++) n += there(i); return TOP + n * ROW; }

/* The mouse: never online, where only buttons count. */
unsigned int pause_options_point(const Pointer* p) {
    static int on = -1;
    float x = p->x * screen_width - (screen_width - 640) / 2 - left(), y = p->y * 480;
    int r = -1;
    for (int i = 0; i < ROWS; i++) if (there(i) && x >= 0 && x < WIDE && y >= top_of(i) && y < top_of(i) + ROW) r = i;
    if (p->back & 2) return PAD_2;
    if (!(p->choose & 1)) on = -1;
    if (p->moved && r >= 0 && on < 0 && r != row) { row = r; heard(); }
    if (p->choose & 2 && r >= 0) { row = r; if (most(r) < 10) return PAD_3; on = r; }
    if (on >= 0) {
        int v = (int)((x - 192) / 12 + 1);
        v = v < 0 ? 0 : v > 10 ? 10 : v;
        if (v != value(on)) { set(on, v); heard(); }
    }
    return 0;
}

static void box(float l, float t, float r, float b, int red, int green, int blue, int alpha) {
    SpriteVertex v[4];
    memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) {
        v[i].pos[0] = ((i < 2 ? l : r) + (screen_width - 640) / 2) / screen_width; v[i].pos[1] = (i == 0 || i == 3 ? b : t) / screen_height;
        v[i].color[0] = red; v[i].color[1] = green; v[i].color[2] = blue; v[i].color[3] = alpha;
    }
    sprite_add(1, 0, 5, 6, v);
}
static void words(PfxFontSlot* font, const char* text, float x, float y, int middle, const unsigned char* colour) {
    static PfxFontString s;
    if (font == 0) return;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    for (PfxFontInstance* i = &s.instance0; i; i = i->next) memcpy(i->rgba, colour, 3);
    pfxfont_begin_render(); pfxfont_string_render(&s, middle ? x - s.width / 2 : x, screen_height - y); pfxfont_end_render();
    pfxfont_string_cleanup(&s);
}

void pause_options_draw(void) {
    static const unsigned char gold[3] = {190, 140, 30}, white[3] = {255, 255, 255}, grey[3] = {110, 125, 120};
    static const char* const bloods[] = {"NONE", "LOW", "MEDIUM", "MAX"};
    if (!pause_options_drawn() || controls_shown()) return;
    float l = left(), end = top_of(ROWS);
    native_menu_layer(1);
    box(l - 5, TOP - 45, l + WIDE + 5, end + 11, 95, 120, 118, 255); box(l - 3, TOP - 43, l + WIDE + 3, end + 9, 15, 18, 18, 255);
    box(l - 1, TOP - 41, l + WIDE + 1, end + 7, 60, 78, 77, 255); box(l, TOP - 40, l + WIDE, end + 6, 22, 16, 12, 255);
    box(l, TOP - 9, l + WIDE, TOP - 7, 80, 102, 100, 255);
    words(pause_font(0), "OPTIONS", l + WIDE / 2, TOP - 18, 1, gold);
    for (int r = 0; r < ROWS; r++) if (there(r)) {
        float y = top_of(r);
        const unsigned char* c = r == row ? white : grey;
        PfxFontSlot* font = pause_font(3);
        if (r == row) { box(l + 6, y, l + WIDE - 6, y + 1, 170, 170, 160, 255); box(l + 6, y + ROW - 1, l + WIDE - 6, y + ROW, 170, 170, 160, 255); }
        words(font, rows[r].name, l + 12, y + 16, 0, c);
        if (most(r) == 10) for (int i = 0; i < 10; i++) {
            int full = i < value(r);
            box(l + 192 + i * 12, y + 6, l + 202 + i * 12, y + ROW - 6, full ? r == row ? 235 : 130 : 45, full ? r == row ? 150 : 82 : 40, full ? r == row ? 30 : 18 : 36, 255);
        }
        else if (rows[r].kind != PAGE) words(font, rows[r].kind == BLOOD ? bloods[value(r)] : value(r) ? "ON" : "OFF", l + 251, y + 16, 1, c);
    }
    native_menu_layer(0);
}
