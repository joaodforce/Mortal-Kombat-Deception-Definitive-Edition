/* The game's own select screen (pselect.c, drawn by its menu engine), and the way from it into a fight.
   What a player chose is all that leaves it: the game then goes back to the clean state it was started in. */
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
extern ProfileUnlockBits64 default_char_bits, default_alt_char_bits, default_bgnd_bits;
extern void set_process_as_scriptable(MkProc* p), set_game_speed(float speed);

/* ---- what the port has so far ---- */

/* The disc's file for each arena, by the game's own number. */
static const char* const arenas[] = {
    "data/beetlelair.ssf", "data/courtyard.ssf", "data/darkprison.ssf", "data/deadpool.ssf",
    "data/dka.ssf", "data/dragonmountain.ssf", "data/fallingcliff.ssf", "data/fortress.ssf",
    "data/hellsfoundry.ssf", "data/kangtomb.ssf", "data/kuatanpalace.ssf", "data/livingforest.ssf",
    "data/lostwarriors.ssf", "data/lower_mines.ssf", "data/netherbelly.ssf", "data/nexus_arena.ssf",
    "data/portal.ssf", "data/reddragon.ssf", "data/skytemple.ssf", "data/slaughterhouse.ssf",
    "data/thepit.ssf", "data/yinyang.ssf",
};
enum { ARENAS = sizeof arenas / sizeof *arenas };

/* The PS2's 24 fighters in its own order (the source has the GameCube's 27), and the number of the voice that says each name. */
#ifdef MKD_PS2
static const struct { signed char number; unsigned char voice; } roster[] = {
    {21, 142}, {12, 144}, {0, 153}, {4, 149}, {1, 135}, {3, 157}, {8, 155}, {14, 140},
    {23, 152}, {9, 147}, {19, 143}, {6, 139}, {5, 150}, {10, 136}, {27, 160}, {15, 158},
    {25, 154}, {11, 141}, {7, 134}, {22, 137}, {20, 146}, {24, 138}, {18, 145}, {16, 148}};
#else       /* the GameCube has its own order in the source */
static const struct { signed char number; } roster[] = {{12}, {21}, {0}, {4}, {30}, {1}, {3}, {14}, {8}, {23}, {11}, {19}, {6}, {5}, {10}, {27}, {15}, {25}, {9}, {7}, {22}, {31}, {20}, {24}, {18}, {16}};
#endif
enum { ROSTER = sizeof roster / sizeof *roster, SOURCE_ROSTER = 27 };
typedef struct Entry { int number, voice; const char* texts[8]; } Entry;
extern Entry pselect_char_tbl[SOURCE_ROSTER];

static void order_roster(void) {
#ifdef MKD_PS2
    Entry old[SOURCE_ROSTER];
    memcpy(old, pselect_char_tbl, sizeof old);
    if (old[0].number == roster[0].number) return;
    for (int i = 0; i < ROSTER; i++) for (int k = 0; k < SOURCE_ROSTER; k++) if (old[k].number == roster[i].number) {
        pselect_char_tbl[i] = old[k];
        pselect_char_tbl[i].voice = 0x10000 | roster[i].voice;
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

static int choosing;        /* the select screen is running */
static MenuChoice made;

int menu_running(void) { return choosing; }

void menu_start(int against_computer) {
    PlyrInfo* players[2] = {&g_game_info.plyr0, &g_game_info.plyr1};
    native_fill_move_tables();
    number_functions_as_ps2();
    scripts_start();
    init_switch_log();
    init_port_info_struct();
    init_player_switch_maps();
    reset_game_state();
    memset(&gp_data, 0, sizeof gp_data);
    default_char_bits.value = default_alt_char_bits.value = default_bgnd_bits.value = 0;
    for (int i = 0; i < ROSTER; i++) default_char_bits.value |= 1ull << roster[i].number;     /* the console has some to be won in Konquest */
    default_alt_char_bits = default_char_bits;
    default_bgnd_bits.value = (1ull << ARENAS) - 1;
    mode_of_play = against_computer ? 0 : 1;
    menu_player = 0;
    set_game_speed(1.0f);
    for (int i = 0; i < 2; i++) {
        PlyrInfo* p = players[i];
        p->plyr_num = i;
        p->player_state = i && against_computer ? 0 : 1;        /* 1 is choosing */
        p->max_life = p->life = 1.0f;
        p->pad_index = -1;
        g_game_info.pads[i].flag_bits.connected = 1;
        bind_player_to_port(p, i);
    }
    order_roster();
    init_screen_engine();
    init_bet_info_struct();
    init_sounds();
    choosing = 1; made.ready = 0; display_off = 1;
    set_process_as_scriptable(_create_mkproc_generic_bigstack(0x2001, 0x1F, p_pselect, 0, 0));
}

/* The game leaves the select screen: note what was chosen. */
static int another_fighter(int than) { int f; do f = roster[randu0(ROSTER) % ROSTER].number; while (f == than); return f; }

void menu_next_opponent(MenuChoice* now) {
    for (int i = 0; i < 2; i++) if (now->computer[i]) { now->fighter[i] = another_fighter(now->fighter[!i]); now->look[i] = 0; }
    now->arena = arenas[randu0(ARENAS) % ARENAS];
}

void menu_done(int chosen) {
    PlyrInfo* players[2] = {&g_game_info.plyr0, &g_game_info.plyr1};
    choosing = 0;
    if (!chosen) { made.ready = 2; return; }
    for (int i = 0; i < 2; i++) {
        made.fighter[i] = players[i]->player_index;
        made.look[i] = players[i]->flags_14_bits.alternate_costume << 1 | players[i]->flags_14_bits.alternate_palette;
        made.computer[i] = players[i]->player_state == 0;
    }
    made.arena = arenas[force_bgnd_num >= 0 && force_bgnd_num < ARENAS ? force_bgnd_num : randu0(ARENAS) % ARENAS];
    for (int i = 0; i < 2; i++) if (made.computer[i]) { made.fighter[i] = another_fighter(made.fighter[!i]); made.look[i] = 0; }
    made.ready = 1;
}
int menu_choice(MenuChoice* to) { *to = made; return made.ready; }

/* ---- small services for the menu engine ---- */

RwTexture* load_named_alpha_texture_from_slot(int handle, const char* name) { return 0; }     /* the PS2's pictures hold their own */
char* strupr(char* s) { for (char* c = s; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; return s; }
int get_num_controllers(void) { return 2; }
int get_save_progress_flag(void) { return 0; }
int get_current_section_memory_scheme(void) { return choosing ? 10 : 1; }
void init_current_ladder_char(void) {}
void mkMovieTexInit(int which, void* where, int width, int height) {}
void mkMovieTexPlayerIdleUpdate(void) {}
void mkMovieTexStop(int which) {}
int disc_error_occurred;
void set_section_memory_scheme(int scheme) {}
struct LightDef; struct MkPtr;
void load_lights(struct LightDef** lights, struct MkPtr** list) {}      /* nothing on these screens is lit */

/* No player profiles yet. */
int ppl_get_multi_profile_count(int player) { return 0; }
int ppl_get_multi_profile_names_p1(char** to) { return 0; }
int ppl_get_multi_profile_names_p2(char** to) { return 0; }
void ppl_get_multi_profile_icon_p1(void* to, int count) {}
void ppl_get_multi_profile_icon_p2(void* to, int count) {}
int is_widescreen_mode(void) { return 0; }      /* the renderer centres these screens itself */
void movie_player_reset(void) {}
void* scan_storage_for_code(void) { return 0; }
void update_storage_status(void) {}
void turn_rumble_off(void) {}       /* nor any rumble */
/* Shujinko learns his special moves in Konquest. While the port lacks that mode, he knows them all. */
struct PlayerProfile;
int is_mark_as_unlocked(struct PlayerProfile* profile, int category, int character) { return 1; }
int get_kombat_difficulty(void) { return game_settings.kombat_difficulty; }
