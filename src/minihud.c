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

extern int screen_width;

void hud_load(void) { load_font(7); load_font(5); load_font(4); load_font(1); }

void hud_clock(int seconds) {
    char text[8];
    del_string_obj_by_id(HUD_CLOCK);
    if (seconds < 0) return;
    sprintf(text, "%02d", seconds);
    string_center_xy(HUD_CLOCK, 4, text, screen_width / 2, (int)(0.88f * 480), 0x20);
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
void hud_hear_out(unsigned int sound) {
    extern int mslSoundIsValid(unsigned int handle);
    for (int left = 420; sound && left > 0 && mslSoundIsValid(sound); left--) {
        for (int i = 0; i < 2; i++) if (g_game_info.players[i].player_state != 0 && hud_pressed(&g_game_info.players[i]) & (PAD_1 | PAD_2 | PAD_3 | PAD_4)) return;
        _mkproc_sleep_ticks = 1; aproc->vtbl->sleep();
    }
}
