/* From one screen of the game to the next. The game does this in gamelogic_jump (platform/main.c): it takes everything
   down, and starts the next screen's process. Here the whole game goes back to a clean state it was once put in, which
   leaves nothing behind; what the console remembered across screens is copied over (Kept) or kept elsewhere (OUTLIVES). */
#include "runtime/outlive.h"
#include "game/attract.h"
#include "game/controller.h"
#include "game/game.h"
#include "game/game_info.h"
#include "game/ladder.h"
#include "game/menu.h"
#include "game/memcard.h"
#include "game/nis.h"
#include "game/plyrprofile.h"
#include "game/pselect.h"
#include "game/settings.h"
#include "platform/gcmcard.h"
#include "platform/io.h"
#include "platform/main_jump.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/mtRand2.h"
#include "scene.h"
#include "savefile.h"
#include "snapshot.h"
#include "msl.h"
#include "movies.h"
#include "might.h"
#include "motorgame.h"
#include "motormenu.h"
#include "online.h"
#include "rewind.h"
extern void online_page_wanted(int on);
extern int minigames_step(void);
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int mode_of_play, target_game_mode, display_off, exec_tick_ctr, game_tick_ctr;
extern void set_process_as_scriptable(MkProc* p), number_functions_as_ps2(void), scripts_start(void), native_fill_move_tables(void),
    init_screen_engine(void), init_sounds(void), init_switch_log(void), init_port_info_struct(void), init_bet_info_struct(void),
    init_player_switch_maps(void), reset_game_state(void), push_game_state(int state), open_everything(void), name_voices(void);
extern float p_online_page(void), p_minigames_page(void), p_credits_screen(void), p_champion_screen(void), p_atm_loop(void), p_konquest_mode(void), p_krypt_mode(void), p_kontent(void), p_puzzle_fighter(void), p_mk_chess(void), p_mk_chess_continue(void), p_bg_pselect(void), p_pz_pselect(void);
extern int init_memcard(void), screen_width, screen_height;
extern float p_soundtrack(void), p_bg_pselect(void), p_game_options(void), p_controller_config(void);

typedef struct Kept {
    struct { int pad, number, state, look, f40, wins, f48, fighter; float life, most; } player[2];
    GcPadSlot pads[4];
    GameInfoPselectTail bets;
    int assigned, f1FC, f200, f210, arena, arena_turn, seconds, all_seconds, mode, target, ticks, game_ticks;
    unsigned int features, seed;
} Kept;

static void keep(Kept* k) {
    GameInfo* g = &g_game_info;
    for (int i = 0; i < 2; i++) {
        PlyrInfo* p = &g->players[i];
        k->player[i].pad = p->pad_index; k->player[i].number = p->plyr_num; k->player[i].state = p->player_state; k->player[i].look = p->field_14;
        k->player[i].f40 = p->field_40; k->player[i].wins = p->field_44; k->player[i].f48 = p->field_48; k->player[i].fighter = p->player_index;
        k->player[i].life = p->life; k->player[i].most = p->max_life;
    }
    memcpy(k->pads, g->pads, sizeof k->pads); k->bets = g->pselect;
    k->assigned = g->assigned_player_count; k->f1FC = g->field_1FC; k->f200 = g->field_200; k->f210 = g->field_210; k->arena = g->bgnd_id;
    k->arena_turn = g->bgnd_cycle_index; k->seconds = g->elapsed_seconds; k->all_seconds = g->play_seconds; k->features = g->feature_flags_word;
    k->mode = mode_of_play; k->target = target_game_mode; k->ticks = exec_tick_ctr; k->game_ticks = game_tick_ctr; k->seed = genlrand();
}
static void give_back(const Kept* k) {
    GameInfo* g = &g_game_info;
    for (int i = 0; i < 2; i++) {
        PlyrInfo* p = &g->players[i];
        p->pad_index = k->player[i].pad; p->plyr_num = k->player[i].number; p->player_state = k->player[i].state; p->field_14 = k->player[i].look;
        p->field_40 = k->player[i].f40; p->field_44 = k->player[i].wins; p->field_48 = k->player[i].f48; p->player_index = k->player[i].fighter;
        p->life = k->player[i].life; p->max_life = k->player[i].most;
    }
    memcpy(g->pads, k->pads, sizeof k->pads); g->pselect = k->bets;
    g->assigned_player_count = k->assigned; g->field_1FC = k->f1FC; g->field_200 = k->f200; g->field_210 = k->f210; g->bgnd_id = k->arena;
    g->bgnd_cycle_index = k->arena_turn; g->elapsed_seconds = k->seconds; g->play_seconds = k->all_seconds; g->feature_flags_word = k->features;
    mode_of_play = k->mode; target_game_mode = k->target; exec_tick_ctr = k->ticks; game_tick_ctr = k->game_ticks;
    sgenrand(k->seed); reload_rnd_tbl();
}

static MainProcEntryFn next, running;
static int in_3d, puzzle, wide_screen, changed, rematch, only_fights = 1;
extern int screen_width, screen_height;
static OUTLIVES float wide;     /* the window's shape */

int flow_is_puzzle(void) { return puzzle; }
/* The game's own code asks how wide the picture is, and not only to draw: in Chess and in Puzzle's fatalities things wait until they are off
   it. Two players' windows can differ, a MacBook's from a television's, so online both get a 16:9 picture. */
static OUTLIVES int together;       /* two computers play this */
static float shape_now(void) { return together ? 16 / 9.0f : wide; }
float flow_shape(void) { return wide_screen && !together ? 0 : (float)screen_width / screen_height; }
int menu_running(void) { return !only_fights && !in_3d; }
/* 1: where one picks a driver for Motor Kombat, 2: the race. */
int motor_running(void) { return running == p_motor_select ? 1 : running == p_motor_mode ? 2 : 0; }
static int might_running(void) { return running == p_might_mode || running == p_sight_mode || running == p_motor_mode; }
int flow_place(void) {
    return running == p_attract_mode ? PLACE_TITLE : running == p_krypt_mode ? PLACE_KRYPT : running == p_mk_chess || running == p_mk_chess_continue ? PLACE_CHESS
        : running == p_konquest_mode ? PLACE_KONQUEST : running == p_gamelogic || might_running() || puzzle ? PLACE_FIGHT : PLACE_MENU;
}
int flow_changed(void) { int c = changed; changed = 0; return c; }

void native_wide_screen(int on) { wide_screen = on; screen_shape(on ? shape_now() : 4 / 3.0f); }

static float p_wait(void) { return 1000.0f; }
void gamelogic_jump(int mode, MainProcEntryFn entry) {
    if (only_fights) rematch = 1; else next = motor_instead(might_instead(entry));
    aproc->vtbl->jump_sleep(p_wait, 1000.0f);
}

/* The parts the port does not have yet lead back to the main menu. */
static MainProcEntryFn there_is(MainProcEntryFn entry) {
    static const struct { MainProcEntryFn entry; const char* name; } missing[] = {
        {0, ""}};
    for (size_t i = 0; i < sizeof missing / sizeof *missing; i++) if (missing[i].entry == entry) {
        printf("not ported yet: %s\n", missing[i].name);
        return g_game_info.feature_flags.powerbars_locked ? p_atm_loop : p_main_menu;       /* that flag: the game is showing itself off */
    }
    return entry;
}

/* The screens with a background that goes on to the sides (Places in screens.cpp). The others stay 4:3. */
static int fills_screen(MainProcEntryFn entry) {
    static const MainProcEntryFn all[] = {p_main_menu, p_online_page, p_minigames_page, p_motor_select, p_game_options, p_controller_config, p_create_profile, p_view_profile, p_delete_profile, p_pselect, p_bg_pselect, p_pz_pselect, p_soundtrack, p_kontent, p_credits_screen};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (all[i] == entry) return 1;
    return 0;
}

static void begin(MainProcEntryFn entry) {
    fight_new_screen();
    puzzle = entry == p_puzzle_fighter; running = entry;
    in_3d = entry == p_gamelogic || entry == p_ladder_select || entry == p_mk_chess || entry == p_mk_chess_continue || entry == p_krypt_mode || entry == p_konquest_mode || entry == p_might_mode || entry == p_sight_mode || entry == p_motor_mode || puzzle;
    wide_screen = in_3d || entry == p_champion_screen || entry == p_konquest_ending;
    if (renderer_height()) wide = (float)renderer_width() / renderer_height();      /* the window may have changed */
    int fills = fills_screen(entry);
    screen_shape(wide_screen ? shape_now() : fills ? fminf(shape_now(), 16 / 9.0f) : 4 / 3.0f);      /* before anything is placed on it */
    menus_fill(fills);
    online_page_wanted(entry == p_online_page || entry == p_minigames_page);
    init_screen_engine();
    init_sounds();
    reset_game_state(); push_game_state(1);
    if (!in_3d) arena_none(stage_lights(), 0.6f);
    if (entry == p_konquest_mode) arena_konquest(stage_lights());
    display_off = 1; changed = 1;
    set_process_as_scriptable(_create_mkproc_generic_bigstack(0x2001, 0x1F, (MkProcEntryFn)entry, 0, 0));
    turn_controllers_on();
}

/* The texture filter on or off, at once and from now on: the settings in the file get it too, but nothing else that may have changed since. */
void filter_turn(void) {
    enum { AT = offsetof(GameSettings, extras) };
    int on = !get_texture_filter(), saved;
    set_texture_filter(on);
    renderer_say(on ? "TEXTURE FILTER: ON" : "TEXTURE FILTER: OFF");
    if (save_read(AT, &saved, sizeof saved)) { saved = (saved & ~EXTRA_FILTER) | (game_settings.extras & EXTRA_FILTER); save_write(AT, &saved, sizeof saved); }
}

/* How this player's picture looks changes nothing in the game. */
enum { OWN_LOOK = EXTRA_DEEP_BLACKS | EXTRA_CRT | EXTRA_FILTER | EXTRA_HDR | EXTRA_HDR_SETUP | EXTRA_NO_SHELF };
void look_save(int rules) {
    int extras;
    if (!save_read(offsetof(GameSettings, extras), &extras, sizeof extras)) return;
    extras = (extras & ~OWN_LOOK) | (game_settings.extras & OWN_LOOK);
    if (rules) {
        save_write(offsetof(GameSettings, blood_level), &game_settings.blood_level, sizeof(int));
        save_write(offsetof(GameSettings, lit_finishers), &game_settings.lit_finishers, sizeof(int));
    }
    save_write(offsetof(GameSettings, volume), game_settings.volume, sizeof game_settings.volume);
    save_write(offsetof(GameSettings, extras), &extras, sizeof extras);
}

/* ---- online ---- */
static OUTLIVES int left, look_unsaved;

void flow_rules(OnlineRules* r) {
    const GameSettings* s = &game_settings;
    *r = (OnlineRules){s->rounds_to_win, s->puzzle_rounds_to_win, s->round_time, s->damage_level, s->blood_level, s->death_traps != 0, s->extras & EXTRA_SKIP_LOADING, s->lit_finishers == 0};
}
int flow_rules_good(const OnlineRules* r) {
    return r->rounds >= 1 && r->rounds <= 3 && r->puzzle_rounds >= 1 && r->puzzle_rounds <= 2 && r->seconds >= 20 && r->seconds <= 95 && r->damage <= 10 && r->blood <= 3 && r->traps <= 1
        && (r->extras & ~EXTRA_SKIP_LOADING) == 0 && r->dark <= 1;
}
/* Both players start from the same: what this one has saved is put aside, and the rules are the host's. Everybody and every place is open. */
extern OUTLIVES int p1_use_temp_switch_map, p2_use_temp_switch_map;
extern SwitchMapEntry p2_temp_switch_map[];
void flow_keys(unsigned char keys[ONLINE_KEYS]) {
    for (int i = 0; i < ONLINE_KEYS; i++) {
        unsigned int bit = default_switch_map[i].mask;      /* src/input.c has already turned them into the original controller's */
        keys[i] = 0; for (int k = 0; k < 16; k++) if (bit & 1u << k) { keys[i] = (unsigned char)(k + 1); break; }
    }
}
static void give_keys(SwitchMapEntry* map, const unsigned char keys[ONLINE_KEYS]) {
    for (int i = 0; i < ONLINE_KEYS; i++) { map[i] = default_switch_map[i]; map[i].mask = keys[i] ? 1u << (keys[i] - 1) : 0; }
}
void flow_online(int mode, const OnlineRules* r, unsigned int seed, const unsigned char keys[2][ONLINE_KEYS]) {
    GameSettings own = game_settings;
    keep_aside(KEEP_OWN); keep_back(KEEP_FRESH);
    snapshot_restore(SNAPSHOT_CLEAN);
    memcpy(game_settings.volume, own.volume, sizeof own.volume);
    game_settings.rounds_to_win = r->rounds; game_settings.puzzle_rounds_to_win = r->puzzle_rounds; game_settings.round_time = r->seconds;
    game_settings.damage_level = r->damage; game_settings.blood_level = r->blood; game_settings.death_traps = r->traps; game_settings.lit_finishers = !r->dark;
    game_settings.extras = r->extras | (own.extras & OWN_LOOK);
    gp_data.cat1.value = gp_data.cat2.value = gp_data.cat3.value = gp_data.pz_chars.value = gp_data.pz_bgnds.value = ~0ull;
    for (int i = 0; i <= 10; i++) { mark_as_unlocked(&p1_profile, 4, i); mark_as_unlocked(&p2_profile, 4, i); }      /* Shujinko's moves */
    give_keys(p1_temp_switch_map, keys[0]); give_keys(p2_temp_switch_map, keys[1]); p1_use_temp_switch_map = p2_use_temp_switch_map = 1;
    mode_of_play = mode == ONLINE_PUZZLE ? 6 : mode == ONLINE_CHESS ? 9 : 1;
    for (int i = 0; i < 2; i++) { bind_player_to_port(&g_game_info.players[i], i); g_game_info.players[i].player_state = 1; }
    g_game_info.assigned_player_count = 2;
    one_player_ladder_init();
    sgenrand(seed); reload_rnd_tbl();
    only_fights = 0; together = 1; left = 0;
    sound_forget(); films_stop();
    begin(mode == ONLINE_PUZZLE ? p_pz_pselect : mode == ONLINE_CHESS ? p_bg_pselect : p_pselect);
}
void flow_online_over(void) {
    GameSettings now = game_settings;       /* the look and the volumes can change while playing */
    if (!together) return;
    keep_back(KEEP_OWN);
    int look = (game_settings.extras & ~OWN_LOOK) | (now.extras & OWN_LOOK);
    look_unsaved = look != game_settings.extras || memcmp(now.volume, game_settings.volume, sizeof now.volume);
    game_settings.extras = look; memcpy(game_settings.volume, now.volume, sizeof now.volume);
    snapshot_restore(SNAPSHOT_CLEAN);
    sgenrand((unsigned int)time(0)); reload_rnd_tbl();
    only_fights = 0; together = 0;
    sound_forget(); films_stop();
    begin(p_online_page);
}
int flow_online_left(void) { return left; }
int flow_moving(void) { return next != 0 || rematch; }
int flow_can_guess(void) {
    const PlyrInfo* p = g_game_info.players;
    if (!in_3d || display_off || mode_of_play == 9) return 0;      /* 9: the chess board, with all its loading */
    return puzzle || (p[0].mirror_a && p[1].mirror_a && p[0].pdata && p[1].pdata);
}
int flow_together(void) { return together; }

/* Between ticks, when no process is running. */
void flow_step(void) {
    extern int deep_blacks, filter_asked, crt_asked;
    extern float hdr_asked;
    extern void set_top_shelf(int shown);
    Kept k;
    renderer_deep_blacks(deep_blacks || (game_settings.extras & EXTRA_DEEP_BLACKS));
    if (crt_asked < 0) renderer_crt(get_crt_look() / 10.0f);
    renderer_hdr(hdr_asked > 0 ? hdr_asked : hdr_glow());
    if (!filter_asked) renderer_filter(get_texture_filter());
    if (look_unsaved && !together) { look_unsaved = 0; look_save(0); }
    if (running) set_top_shelf(!(game_settings.extras & EXTRA_NO_SHELF));
    if (rematch) { if (match_again()) changed = 1; rematch = 0; return; }
    if (next == 0 && running && !together && shortcut_step(flow_place(), running == p_main_menu)) next = p_main_menu;
    if (next == 0 && running == p_online_page && !together) { lobby_step(); if (lobby_left()) next = p_main_menu; }
    if (next == 0 && running == p_minigames_page && minigames_step()) next = p_main_menu;
    if (next == 0 && running == p_main_menu && !together && renderer_height()) {      /* the window has another shape now: the main menu is placed again for it */
        float laid = fminf((float)renderer_width() / renderer_height(), 16 / 9.0f) / screen_laid_for();
        if (laid < 0.99f || laid > 1.01f) next = p_main_menu;
    }
    if (next == 0) return;
    if (together && next == p_main_menu && mode_of_play == 12) { mode_of_play = 9; next = p_bg_pselect; }      /* after a match of chess, which ends in the menu, comes the next */
    if (together && (next == p_main_menu || next == p_attract_mode)) { left = 1; return; }
    MainProcEntryFn entry = there_is(next);
    keep(&k);
    if (!snapshot_restore(SNAPSHOT_CLEAN)) return;
    give_back(&k);
    only_fights = 0;
    sound_forget(); films_stop();
    begin(entry);
}

extern void native_chess_match(int computer_0, int computer_1);
/* Which screen to start with: 0 the game's own beginning, 1 the main menu, 2 one player's select screen, 3 two players', 4 the credits,
   5 a chess match of two players, 6 of player 1 against the computer, 7 of the computer against itself as the game shows itself off,
   8 the same but to the end, 9 and 10 Puzzle Kombat's select screen for one and two players, 11 the Krypt, 12 Konquest, 13 the controls,
   14 and 15 Test Your Might for one and two players, 16 and 17 Test Your Sight, with the fighters in MKD_WHO. */
void flow_start(int with) {
    native_fill_move_tables();
    number_functions_as_ps2();
    scripts_start();
    init_switch_log();
    init_port_info_struct();
    reset_game_state();
    open_everything();
    name_voices();
    init_memcard();
    init_player_profiles();
    init_gsettings();
    init_player_switch_maps();
    init_bet_info_struct();
    for (int i = 0; i < 2; i++) {
        PlyrInfo* p = &g_game_info.players[i];
        p->plyr_num = i; p->pad_index = -1; p->max_life = p->life = 1.0f; p->player_index = 0x2C;
        g_game_info.pads[i].flag_bits.connected = 1;
    }
    mode_of_play = 0xD;
    only_fights = 0;
    wide = (float)screen_width / screen_height;
    snapshot_take(SNAPSHOT_CLEAN); keep_aside(KEEP_FRESH);
    update_storage_status(0);
    load_game_settings();
    summarize_unlocked_items();
    const char* number = getenv("MKD_PROFILE");        /* for tests: this one of the saved profiles is player one's from the start */
    if (number && storage_status[0].profiles[atoi(number) & 7].active) {
        p1_profile_status = 1; p1_profile_device = 0; p1_profile_slot = atoi(number) & 7;
        memory_load_profile(0, &storage_status[0].profiles[p1_profile_slot]);
        mark_profile_as_in_use(0, p1_profile_slot);
        profile_code_state[0] = 7;      /* its kode was right */
    }
    if (with == 2 || with == 3 || with == 9 || with == 10) {
        int people = with < 4 ? with - 1 : with - 8;
        mode_of_play = with < 4 ? with - 2 : 6;
        for (int i = 0; i < people; i++) { bind_player_to_port(&g_game_info.players[i], i); g_game_info.players[i].player_state = 1; g_game_info.assigned_player_count++; }
        one_player_ladder_init();
    }
    if (with == 11 || with == 12) { bind_player_to_port(&g_game_info.players[0], 0); g_game_info.players[0].player_state = 1; }
    if (with >= 14 && with <= 17) {
        const char* who = getenv("MKD_WHO");
        mode_of_play = 0;
        for (int i = 0; i < (with & 1) + 1; i++) {
            PlyrInfo* p = &g_game_info.players[i];
            bind_player_to_port(p, i); p->player_state = 2; g_game_info.assigned_player_count++;
            p->player_index = who ? atoi(who) : i; if (who && strchr(who, ',')) who = strchr(who, ',') + 1;
        }
        begin(with < 16 ? p_might_mode : p_sight_mode);
        return;
    }
    if (with >= 5 && with <= 8) {
        mode_of_play = 9;
        for (int i = 0; i < 7 - with; i++) { bind_player_to_port(&g_game_info.players[i], i); g_game_info.players[i].player_state = 1; g_game_info.assigned_player_count++; }
        g_game_info.feature_flags.powerbars_locked = with == 7;
        if (with != 7) native_chess_match(with == 8, with != 5);
        begin(p_mk_chess);
        return;
    }
    begin(with == 0 ? p_attract_mode : with == 1 ? p_main_menu : with == 4 ? p_credits_screen : with == 11 ? p_krypt_mode : with == 12 ? p_konquest_mode : with == 13 ? p_controller_config : with >= 9 ? p_pz_pselect : p_pselect);
}

extern int ok_to_join_in(void), pause_player;
int flow_second(void) {
    const PlyrInfo* two = &g_game_info.players[1];
    if (!together && motor_second() >= 0) return motor_second();
    if (together || might_running() || g_game_info.feature_flags.powerbars_locked) return SECOND_NONE;
    if (two->player_state == 1 || two->player_state == 2) return g_game_info.pads[1].player ? SECOND_HERE : SECOND_WAITS;
    if (two->player_state == 0 && flow_place() == PLACE_FIGHT && !fight_paused() && ok_to_join_in()) return SECOND_MAY;
    return g_game_info.pads[1].player && flow_place() == PLACE_FIGHT ? SECOND_HERE : SECOND_NONE;
}
/* The original shook only if the game's own page said so. A match online plays some ticks again, and those are not felt twice. */
void native_rumble(int player, int strength, int ticks) {
    extern void input_rumble(int player, int strength, int ticks);
    if (together ? player == online_me() && !online_replays() : 1) input_rumble(together ? 0 : player, strength, ticks);
}
int flow_signs_for(void) { return !together && fight_paused() && pause_player == 1; }
