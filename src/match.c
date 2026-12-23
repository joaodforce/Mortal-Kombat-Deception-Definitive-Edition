/* A match from the first round to a rematch: the game's own round loop (game.c), with what its menus would have set up
   and with the menus' place taken by starting over. */
#include "rw/gcspecular.h"
#include "runtime/mk_plugins.h"
#include "rw/rpworld_types.h"
#include "game/game.h"
#include "game/game_info.h"
#include "game/controller.h"
#include "game/fx.h"
#include "game/plyr.h"
#include "game/switch.h"
#include "platform/io.h"
#include "game/pwrbar.h"
#include "game/settings.h"
#include "platform/main_jump.h"
#include "runtime/cam.h"
#include "runtime/fonts.h"
#include "runtime/image.h"
#include "runtime/mk_cmdscript.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/section.h"
#include "runtime/sound.h"
#include "runtime/utils.h"
#include "runtime/mtRand2.h"
#include "scene.h"
#include "snapshot.h"
#include "msl.h"
#include <stdio.h>

extern int f_fatality_was_done, round_winner, winner, exec_tick_ctr;
extern MkFileInfo cmo_permanent_strings_eng;
extern const MkFileEntry gameart_file_table[], permanent_strings_file_table[];
extern float p_game_loop(void);
extern void init_bet_info_struct(void), game_init(void), reset_fight(int death_trap), set_process_as_scriptable(MkProc* p);

#ifdef MKD_PS2
float game_volume = 1.0f;
#endif

/* The pictures and letters of the fight screen; before the fighters load, as in p_gamelogic. */
void match_art(void) {
    static const int fonts[] = {5, 4, 0, 1, 3, 0x11, 7};
    init_font_system();
    init_2d_obj_lists();
#ifdef MKD_PS2
    load_ssf(permanent_strings_file_table);
#else
    load_ssf(gameart_file_table);       /* the GameCube has the texts in there too */
#endif
    cmdscript_loadfile(0, &cmo_permanent_strings_eng);      /* bank 1 of the texts */
    load_ssf(gameart_file_table);
    load_art_section(0, &sec_sysart);
    load_art_section(0x10005, &sec_fightingart);
    for (int i = 0; i < 7; i++) load_font(fonts[i]);
}

/* Between ticks, when no process is running: the fight from its first round again. What outlives it is put aside on the host's stack. */
int match_again(void) {
    int wins[2] = {g_game_info.plyr0.field_44, g_game_info.plyr1.field_44};
    unsigned int seed = genlrand();
    if (!snapshot_restore(SNAPSHOT_MATCH)) { fprintf(stderr, "no rematch\n"); return 0; }
    g_game_info.plyr0.field_44 = wins[0]; g_game_info.plyr1.field_44 = wins[1];
    sgenrand(seed); reload_rnd_tbl();
    sound_forget();
    return 1;
}

/* For a fight without the menus: how good the computer is, 0 to 4. */
void computer_skill(int difficulty) { init_gsettings(); game_settings.kombat_difficulty = difficulty < 0 ? 0 : difficulty > 4 ? 4 : difficulty; }

/* The screen stays dark until the game turns its camera on. */
int display_off;
void turn_display_on(void) { display_off = 0; }
void turn_display_off(void) { display_off = 1; }

void match_start(void) {
    MkProc* p;
    display_off = 1;
    exec_tick_ctr += 100;       /* the game has been running a while by now; the cliff ignores a start within 30 ticks */
    init_bet_info_struct();
    turn_controllers_off();
    init_sounds();
    setup_sound_banks(2);       /* what a fight uses: this arena, these two fighters */
    p = _create_mkproc_generic_bigstack(0x2001, 0x1F, p_game_loop, 0, 0);
    set_process_as_scriptable(p);
    game_init();
}

/* A model can borrow a reflection picture: ice while it is frozen, a shine of their own for some weapons.
   refresh_material hands it to the renderer. */
RpAtomic* force_specular_texture_atomic_callback(RpAtomic* a, void* picture) {
    for (int i = 0; i < a->geometry->matList.numMaterials; i++) mk_get_specular_material_plugin(a->geometry->matList.materials[i])->texture = picture;
    return a;
}
RpAtomic* swap_specular_texture_atomic_callback(RpAtomic* a, void* picture) {
    for (int i = 0; i < a->geometry->matList.numMaterials; i++) mk_get_specular_material_plugin(a->geometry->matList.materials[i])->saved_texture = picture;
    return a;
}
RpAtomic* restore_specular_texture_atomic_callback(RpAtomic* a, void* data) { return swap_specular_texture_atomic_callback(a, 0); }
