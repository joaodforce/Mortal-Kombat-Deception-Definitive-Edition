/* OPTIONS in the pause menu: what can change while playing and leaves the game itself as it is, under the same topics as in Game
   Options (OptionsMenu in screens.cpp): first the list of them, then a page for each. It lies at the side, over the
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
#include "window.h"
#include <stdio.h>
#include <string.h>

extern void menu_sound(int sound), sound_setting(int which, float volume), sound_through_pause(int on);
extern int pause_player;

enum { STEPS, SWITCH, BLOOD, VOLUME, RULE, PAGE, TOPIC };        /* RULE: a switch that online both players share; PAGE: opens a page of its own; TOPIC: the lines whose `in` is its id */
enum { LIST = -1, KOMBAT, AUDIO, VIDEO };
enum { BLACKS = 11, CRT, FILTER, HDR, ROWS, ROW = 22, TOP = 121, WIDE = 330 };
static const struct { const char* name; int in, kind, id; } rows[ROWS] = {
    {"KOMBAT", LIST, TOPIC, KOMBAT}, {"AUDIO", LIST, TOPIC, AUDIO}, {"VIDEO", LIST, TOPIC, VIDEO}, {"CONTROLS", LIST, PAGE},
    {"BLOOD LEVEL", KOMBAT, BLOOD}, {"DARK FATALITIES", KOMBAT, RULE},
    {"GAME MUSIC", AUDIO, VOLUME, 0}, {"ENVIRONMENT", AUDIO, VOLUME, 1}, {"ANNOUNCER", AUDIO, VOLUME, 2}, {"EFFECTS", AUDIO, VOLUME, 3}, {"SPEECH", AUDIO, VOLUME, 4},
    [BLACKS] = {"DEEP BLACKS", VIDEO, SWITCH}, [CRT] = {"CRT LOOK", VIDEO, STEPS}, [FILTER] = {"TEXTURE FILTER", VIDEO, SWITCH}, [HDR] = {"HDR", VIDEO, SWITCH}};
static int open, topic, row, closing, changed, repeat;
static unsigned int before;

/* Without blood there are no fatalities: that is for the menu before the fight. */
static int offered(int r) { return rows[r].kind == RULE || rows[r].kind == PAGE ? !online_on() : rows[r].kind == BLOOD ? !online_on() && game_settings.blood_level > 0 : 1; }
static int there(int r) {
    if (rows[r].in != topic || rows[r].kind != TOPIC) return rows[r].in == topic && offered(r);
    for (int i = 0; i < ROWS; i++) if (rows[i].in == rows[r].id && offered(i)) return 1;
    return 0;
}
static void show(int which, int from) { topic = which; row = from; while (!there(row)) row = (row + 1) % ROWS; }
static int mine(void) { return !online_on() || online_me() == pause_player; }
int pause_options_up(void) { return open; }
int pause_options_drawn(void) { return open && mine(); }
void pause_options_open(void) { open = 1; show(LIST, 0); before = ~0u; changed = 0; repeat = 0; if (!online_on()) sound_through_pause(1); }

static int value(int r) {
    if (rows[r].kind == PAGE || rows[r].kind == TOPIC) return 0;
    if (rows[r].kind == BLOOD) return game_settings.blood_level;
    if (rows[r].kind == VOLUME) return (get_volume(rows[r].id) + 5) / 10;
    switch (r) {
    case CRT: return get_crt_look();
    case FILTER: return get_texture_filter();
    case HDR: return (game_settings.extras & EXTRA_HDR) != 0;
    case BLACKS: return (game_settings.extras & EXTRA_DEEP_BLACKS) != 0;
    default: return !game_settings.lit_finishers;
    }
}
static int least(int r) { return rows[r].kind == BLOOD; }
static int most(int r) { int k = rows[r].kind; return k == STEPS || k == VOLUME ? 10 : k == BLOOD ? 3 : 1; }
static void set(int r, int v) {
    if (!mine() || v < least(r) || v > most(r) || v == value(r)) return;
    changed = 1;
    if (rows[r].kind == VOLUME) { set_volume(rows[r].id, v * 10); sound_setting(rows[r].id, game_settings.volume[rows[r].id]); return; }
    if (rows[r].kind == BLOOD) { game_settings.blood_level = v; return; }
    switch (r) {
    case CRT: set_crt_look(v); break;
    case FILTER: set_texture_filter(v); break;
    case HDR:
        if (v && !online_on()) hdr_setup_open();        /* its pages would stop one of the two games only */
        game_settings.extras = v ? game_settings.extras | EXTRA_HDR : game_settings.extras & ~EXTRA_HDR;
        break;
    case BLACKS: game_settings.extras = v ? game_settings.extras | EXTRA_DEEP_BLACKS : game_settings.extras & ~EXTRA_DEEP_BLACKS; break;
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
    else if (rows[row].kind == TOPIC && pressed & PAD_3) { heard(); show(rows[row].id, 0); }
    else if (rows[row].in == LIST && way) {}
    else if (way || (pressed & PAD_3 && most(row) < 10)) {
        if (most(row) == 1) set(row, !value(row));
        else if (way) set(row, value(row) + way);
        else set(row, value(row) == most(row) ? least(row) : value(row) + 1);
        heard();
    } else if (topic != LIST && pressed & (PAD_1 | PAD_2 | PAD_4)) { heard(); show(LIST, topic); }      /* the topics' own lines come first, in their order */
    else if (pressed & (PAD_1 | PAD_2 | PAD_4 | PAD_START)) {
        open = 0; closing = 1; heard(); sound_through_pause(0);
        if (changed && !online_on()) look_save(1);      /* online it is saved after the match: flow.c */
    }
}

static float left(void) { return -(screen_width - 640) / 2 + 36; }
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

void pause_options_draw(void) {
    static const unsigned char gold[3] = {190, 140, 30}, white[3] = {255, 255, 255}, grey[3] = {110, 125, 120};
    static const char* const bloods[] = {"NONE", "LOW", "MEDIUM", "MAX"};
    if (!pause_options_drawn() || controls_shown()) return;
    float l = left(), end = top_of(ROWS);
    native_menu_layer(1);
    window_frame(l, TOP - WINDOW_TOP - 4, l + WIDE, end + 18);
    window_words(window_font(FONT_TITLE), topic == LIST ? "OPTIONS" : rows[topic].name, l + WIDE / 2, TOP - WINDOW_TOP - 4 + WINDOW_TITLE, 1, gold);
    for (int r = 0; r < ROWS; r++) if (there(r)) {
        float y = top_of(r);
        const unsigned char* c = r == row ? white : grey;
        PfxFontSlot* font = window_font(FONT_LINE);
        window_row(l + 4, l + WIDE - 4, y - 1, y + ROW - 1, r == row);
        window_words(font, rows[r].name, l + 12, y + 16, 0, c);
        if (most(r) == 10) for (int i = 0; i < 10; i++) {
            int full = i < value(r);
            static const unsigned char lit[3] = {235, 150, 30}, set[3] = {130, 82, 18}, off[3] = {45, 40, 36};
            window_box(l + 192 + i * 12, y + 6, l + 202 + i * 12, y + ROW - 6, !full ? off : r == row ? lit : set);
        }
        else if (rows[r].in != LIST) window_words(font, rows[r].kind == BLOOD ? bloods[value(r)] : value(r) ? "ON" : "OFF", l + 251, y + 16, 1, c);
    }
    native_menu_layer(0);
}
