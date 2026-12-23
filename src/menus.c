/* What the game's own menus (menu.c, pselect.c and others, drawn by its menu engine) find in this port. */
#include "runtime/outlive.h"
#include "game/game_info.h"
#include "game/controller.h"
#include "game/settings.h"
#include "game/profile_unlock.h"
#include "game/game.h"
#include "game/pselect.h"
#include "platform/io.h"
#include "runtime/asset.h"
#include "runtime/image.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/plyr_pdata.h"
#include "runtime/section.h"
#include "runtime/mtRand2.h"
#include "scene.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

extern void init_screen_engine(void), number_functions_as_ps2(void), scripts_start(void), init_switch_log(void), init_port_info_struct(void), init_player_switch_maps(void),
    reset_game_state(void), push_game_state(int state), init_bet_info_struct(void), init_sounds(void), native_fill_move_tables(void), init_2d_obj_lists(void);
extern float p_pselect(void);
extern int mode_of_play, native_missing_ok, menu_player, force_bgnd_num, display_off;
extern ProfileUnlockBits64 default_char_bits, default_alt_char_bits, default_bgnd_bits, default_pz_char_bits, default_pz_bgnd_bits;
extern void set_process_as_scriptable(MkProc* p), set_game_speed(float speed);

/* ---- what the port has so far ---- */

enum { ARENAS = 22 };

/* The fighters to choose from, in the order of the source's own table, which ends with a random one's place. */
static const signed char roster[] = {12, 21, 0, 4, 30, 1, 3, 14, 8, 23, 11, 19, 6, 5, 10, 27, 15, 25, 9, 7, 22, 31, 20, 24, 18, 16};
enum { ROSTER = sizeof roster, SOURCE_ROSTER = 27 };
typedef struct Entry { int number, voice; const char* texts[8]; } Entry;
extern Entry pselect_char_tbl[SOURCE_ROSTER], pselect_pz_char_tbl[12];

/* The console has some of them to be won in Konquest, which the port lacks so far, and in the Krypt with keys from there. */
void open_everything(void) {
    default_char_bits.value = default_alt_char_bits.value = 0;
    for (int i = 0; i < ROSTER; i++) default_char_bits.value |= 1ull << roster[i];
    default_alt_char_bits = default_char_bits;
    default_bgnd_bits.value = (1ull << ARENAS) - 1;
    for (int i = 0; i < 12; i++) default_pz_char_bits.value |= 1ull << pselect_pz_char_tbl[i].number;
    default_pz_bgnd_bits.value |= 1ull << 9 | 1ull << 21;       /* Liu Kang's Tomb and Yin Yang; the other four are open already */
}

/* The PS2 says the names from a bank of its own. */
void name_voices(void) {
#ifdef MKD_PS2
    static const unsigned char voices[] = {[0] = 153, [1] = 135, [3] = 157, [4] = 149, [5] = 150, [6] = 139, [7] = 134, [8] = 155, [9] = 147, [10] = 136, [11] = 141, [12] = 144,
        [14] = 140, [15] = 158, [16] = 148, [18] = 145, [19] = 143, [20] = 146, [21] = 142, [22] = 137, [23] = 152, [24] = 138, [25] = 154, [27] = 160};
    for (int i = 0; i < SOURCE_ROSTER + 12; i++) {
        Entry* e = i < SOURCE_ROSTER ? &pselect_char_tbl[i] : &pselect_pz_char_tbl[i - SOURCE_ROSTER];
        if (e->number >= 0 && e->number < (int)sizeof voices && voices[e->number]) e->voice = 0x10000 | voices[e->number];
    }
#endif
}

/* Fighters who are open from the start have no dark picture. While the port lacks them, their own is shown darkened. */
RwTexture* native_locked_head(int slot, const char* locked, const char* open) {
    int own = strcmp(locked, "HEAD_SCORPION") && strcmp(locked, open);
    RwTexture* t = own ? load_named_tga_from_slot(slot, locked) : 0;
    if (t || (t = load_named_tga_from_slot(slot, open)) == 0 || t->raster == 0 || t->name[31]) return t;
    unsigned char* p = t->raster->unk04;
    for (int i = 0; i < t->raster->unk0C * t->raster->unk10; i++, p += 4) p[0] = p[1] = p[2] = (p[0] * 3 + p[1] * 6 + p[2]) / 38;
    t->name[31] = 1;
    return t;
}

/* ---- small services for the menu engine ---- */

RwTexture* load_named_alpha_texture_from_slot(int handle, const char* name) { return 0; }     /* the PS2's pictures hold their own */
char* strupr(char* s) { for (char* c = s; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; return s; }
char* strlwr(char* s) { for (char* c = s; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32; return s; }
int get_num_controllers(void) { return 2; }
int get_save_progress_flag(void) { return 0; }
int disc_error_occurred;

int is_widescreen_mode(void) { return 0; }      /* the renderer centres these screens itself */
void scan_switches(void) {}         /* fight_step does, every tick */
void turn_rumble_off(void) {}       /* nor any rumble */

static OUTLIVES int scheme;      /* how the console shared out its memory; the game also asks which kind of screen this is by it */
void set_section_memory_scheme(int to) { scheme = to; }
int get_current_section_memory_scheme(void) { return scheme; }
