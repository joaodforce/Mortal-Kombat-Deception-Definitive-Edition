/* Straight into one part of the game: from the Apple TV's Top Shelf (mkdeception://chess) or the command line (--mode chess).
   Whatever is running gives way to the main menu, and that goes on to the part at once, as if the player had chosen it there.
   If the part cannot be entered, the menu stays and says why, in the same words as for a choice made by hand. */
#include "runtime/outlive.h"
#include "game/controller.h"
#include "game/game_info.h"
#include "game/konquest.h"
#include "game/konquest_save.h"
#include "game/memcard.h"
#include "game/menu.h"
#include "game/plyrprofile.h"
#include "mw/mwScreenEngineGlue.h"
#include "platform/main_jump.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "might.h"
#include "motorgame.h"
#include "scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int mode_of_play, target_game_mode, menu_player;
extern int native_menu_refuses(int mode), gamepad_here(void), get_save_progress_flag(void);
extern void fade_to_black(int ticks, int wait);

enum { KONQUEST = 2, ARCADE = 6, VERSUS = 7, CHESS = 8, PUZZLE = 9, KRYPT = 17, NONE = 24, MIGHT = 27, SIGHT = 28, MOTOR = 30 };       /* p_main_menu's numbers */
enum { PAD_WAIT = 120, MENU_WAIT = 110, KODE_ENTRY = 0x9026, LEAVING = 0x90FE };
static const struct { const char* name; int mode; } parts[] = {{"arcade", ARCADE}, {"versus", VERSUS}, {"konquest", KONQUEST}, {"chess", CHESS}, {"puzzle", PUZZLE}, {"krypt", KRYPT}, {"might", MIGHT}, {"sight", SIGHT}, {"motor", MOTOR}};
static OUTLIVES int asked;         /* the part to go to; 0: none */
static OUTLIVES int press;         /* ticks for which the button that opens the list of profiles is still held */

int shortcut_take(const char* name) {
    static const char scheme[] = "mkdeception:";
    if (!strncmp(name, scheme, sizeof scheme - 1)) { name += sizeof scheme - 1; while (*name == '/') name++; }
    size_t n = strcspn(name, "/?#");
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) if (strlen(parts[i].name) == n && !strncmp(parts[i].name, name, n)) { asked = parts[i].mode; return 1; }
    return 0;
}
unsigned int shortcut_buttons(void) { return press > 0 && press-- ? PAD_STYLE : 0; }

static int in_part(int part, int krypt) {
    switch (mode_of_play) {
    case 0: return part == ARCADE && !might_on() && !motor_on();
    case 1: return part == VERSUS;
    case 6: return part == PUZZLE;
    case 7: case 8: return part == KONQUEST;
    case 9: case 10: case 12: return part == CHESS;
    }
    return krypt && part == KRYPT;
}

/* Konquest saves when the player leaves it by its pause menu, so it does here too. */
static float p_leave_konquest(void) {
    if (get_save_progress_flag()) full_konquest_save_to_memcard(p1_profile_konquest->active_region, 1, KONQUEST_SAVE_MODE_EXIT);
    gamelogic_jump(6, p_main_menu);
    return -1.0f;
}

/* Between ticks. place is flow_place's; 1: go to the main menu now. */
int shortcut_step(int place, int at_menu) {
    static OUTLIVES int ticks;
    const char* later = getenv("MKD_MODE_AT");        /* for tests: tick:part, as if it were chosen while the game runs */
    if (later && ++ticks == atoi(later) && strchr(later, ':')) shortcut_take(strchr(later, ':') + 1);
    if (asked == 0 || at_menu) return 0;
    int playing = place != PLACE_TITLE && !g_game_info.feature_flags.powerbars_locked;      /* that flag: the game is showing itself off */
    if (playing && in_part(asked, place == PLACE_KRYPT)) { asked = 0; return 0; }      /* it is there already, or choosing fighters for it */
    if (playing && place == PLACE_KONQUEST) {
        if (find_mkproc_pid(LEAVING) == 0) {
            MkProc* p = _create_mkproc_generic_bigstack(LEAVING, 0x1F, (MkProcEntryFn)p_leave_konquest, 0, 0);
            if (p) p->flags_bits.skip_if_paused = 1;
        }
        return 0;
    }
    return 1;
}

static void wait_tick(void) { _mkproc_sleep_ticks = 1.0f; aproc->vtbl->sleep(); }
static int needs_pad(int mode) { return mode == ARCADE || mode == VERSUS || mode == KONQUEST || mode == CHESS || mode == MIGHT || mode == SIGHT || mode == MOTOR; }

/* In p_main_menu's process, before the menu is shown: 1 if the part begins at once. A gamepad may take a moment to be found after the program starts. */
int shortcut_before_menu(void) {
    if (asked == 0) return 0;
    for (int i = 0; needs_pad(asked) && !gamepad_here() && i < PAD_WAIT; i++) wait_tick();
    if ((needs_pad(asked) && !gamepad_here()) || (asked == KONQUEST && p1_profile_status != 1)) return 0;
    menu_player = 0;
    assign_player(0);     /* as at the first press in the menu */
    set_target_game_mode(0, asked);
    asked = 0;
    return 1;
}

/* The same process, in every tick with the menu on the screen. Konquest needs a profile: without a default one, the player chooses from the list, and Konquest begins. */
void shortcut_at_menu(void) {
    static int shown, entering;
    if (asked == 0) return;
    if (target_game_mode != NONE) { asked = 0; return; }      /* the player chose something else */
    if (++shown < MENU_WAIT) return;
    if (entering) {
        if (p1_profile_status == 1) gamelogic_jump(6, p_main_menu);
        else if (press == 0 && find_mkproc_pid(KODE_ENTRY) == 0) asked = entering = 0;      /* given up */
        return;
    }
    if (asked == KONQUEST && p1_profile_status != 1 && gamepad_here() && count_all_profiles()) { press = 6; entering = 1; return; }
    if (!native_menu_refuses(asked)) gamelogic_jump(6, p_main_menu);
    else asked = 0;
}
