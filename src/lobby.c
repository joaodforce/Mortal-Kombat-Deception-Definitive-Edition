/* The page behind MK ONLINE in the main menu: host a match, or join one. It is the main menu's own screen with other lines
   (OnlinePage in screens.cpp). The game's process only shows it; what happens is decided between ticks, by lobby_step. */
#include "game/game_info.h"
#include "game/menu.h"
#include "game/plyrprofile.h"
#include "platform/main_jump.h"
#include "runtime/mk_proc.h"
#include "runtime/outlive.h"
#include "game/attract.h"
#include "game/ending.h"
#include "game/controller.h"
#include "game/switch.h"
#include "game/plyr.h"
#include "game/konquest_save.h"
#include "game/pselect.h"
#include "game/settings.h"
#include "mw/mwScreenEngineGlue.h"
#include "platform/io.h"
#include "platform/gcio.h"
#include "platform/display_metrics.h"
#include "platform/display.h"
#include "game/game.h"
#include "game/ladder.h"
#include "platform/main.h"
#include "platform/gcutils.h"
#include "runtime/asset.h"
#include "runtime/cam.h"
#include "runtime/fonts.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_cmdscript.h"
#include "runtime/section.h"
#include "runtime/sound.h"
#include "game/minigames.h"
#include "platform/disc_error.h"
#include "game/krypt.h"
#include "game/konquest.h"
#include "saves.h"
#include "online.h"
#include "tailnet.h"
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#ifndef TARGET_OS_TV
#define TARGET_OS_TV 0
#endif

extern void online_page_line(int i, const char* text, const char* help, int lit), online_page_count(int n), online_page_light(int i);
extern int online_page_ready(void), *native_menu_mode(void), gamepad_here(void);
extern void set_mode_of_play(int mode), push_game_state(int state), load_main_menu(void), unload_section_slot(int slot), setup_sound_banks(int which), wait_for_sound_banks_to_load(void);

enum { BACK = 0x3FF, CHOSEN = 0x400, SLOT = 0x90046, MOST = 10 };
enum { HOST, INVITED = HOST + ONLINE_MODES, NEAR, LEAVE = 100, COPY, CANCEL, TAILNET };
static int does[MOST], lines, was_busy, leaving, begun;
static OUTLIVES int connecting;
static char copied;
static OUTLIVES const char* note;       /* why the last match ended, or did not begin */

/* The main menu's screen for a page of its own lines, here and in src/minigames.c */
void page_of_menu(void) {
    set_section_memory_scheme(4);
    set_mode_of_play(0xD);
    push_game_state(9);
    for (int i = 0; i < 2; i++) { unassign_player(&g_game_info.players[i]); set_player_state(&g_game_info.players[i], 0); init_plyr_info_struct(&g_game_info.players[i]); }
    setup_sound_banks(1); wait_for_sound_banks_to_load();
    unload_section_slot(SLOT);
    *native_menu_mode() = 1;
    load_main_menu();
    turn_camera_on(); turn_controllers_on();
    for (;;) { _mkproc_sleep_ticks = 1.0f; aproc->vtbl->sleep(); }
}
float p_online_page(void) { page_of_menu(); return -1; }

static const char* own_name(void) { return p1_profile_status == 1 && p1_profile.common.name[0] ? p1_profile.common.name : "PLAYER"; }
static void line(int what, const char* text, const char* help) {
    int lit = *native_menu_mode() == lines + 1;
    if (lines == MOST) return;
    does[lines] = what; online_page_line(lines++, text, note && lit ? note : help, lit);
}
static void put_lines(void) {
    static const char* const names[] = {"HOST KOMBAT", "HOST PUZZLE", "HOST CHESS"};
    static const char* const helps[] = {"Host a match of Mortal Kombat fighting", "Host a match of Puzzle Kombat", "Host a match of Chess Kombat"};
    int before = lines;
    lines = 0;
    if (online_busy()) {
        int reach = online_reach(), joining = online_waits_for_answer();
        if (!joining && !TARGET_OS_TV && reach != REACH_ASKING && !copied) copied = (char)online_copy_invite();
        const char* waiting = joining ? "Connecting to the other player" : reach == REACH_ASKING ? "Asking the router to let the other player in" : !copied ? "Waiting for a player on your network"
            : reach == REACH_ALL ? "Invite copied. Send it to the other player and wait here" : reach == REACH_TAILNET ? "Invite copied. It works for players on your Tailscale network" : reach == REACH_NEAR ? "Invite copied. It works only on your own network"
            : "Invite copied. Over the internet, forward UDP port 26004 first";
        if (copied) line(COPY, "COPY INVITE", waiting);
        line(CANCEL, "CANCEL", copied ? "Stop waiting" : waiting);
    } else {
        for (int i = 0; i < ONLINE_MODES; i++) line(HOST + i, names[i], helps[i]);
        if (!TARGET_OS_TV) line(INVITED, "JOIN WITH INVITE", "Copy the invite you were sent, then choose this line");
        char who[16], text[24];
        for (int i = 0, n = 0; i < ONLINE_FOUND && n < 4; i++) if (online_found(i, who)) { n++; snprintf(text, sizeof text, "JOIN %s", who[0] ? who : "PLAYER"); line(NEAR + i, text, "Join this player on your network"); }
        int t = tailnet_state();
        if (t != TAILNET_NONE) line(TAILNET, t == TAILNET_ON ? "TAILSCALE SIGN OUT" : "TAILSCALE SIGN IN",
            t == TAILNET_ON ? "Connected. Players on your Tailscale network can join you" : t == TAILNET_STARTING ? "Connecting to Tailscale" : t == TAILNET_ASKING ? "Sign in in your browser. Choose this line to open it again"
            : t == TAILNET_FAILED ? "Tailscale did not work. Choose this line to try again" : "Play over the internet without opening a port. Opens your browser");
        line(LEAVE, "MAIN MENU", "Back to the main menu");
    }
    if (lines != before) online_page_count(lines);
}
static void choose(int what) {
    note = 0; online_quiet();
    if (what == LEAVE) { leaving = 1; return; }
    if (what == TAILNET) { int t = tailnet_state(); if (t == TAILNET_ON) tailnet_sign_out(); else if (t == TAILNET_ASKING) tailnet_page(); else if (t != TAILNET_STARTING) tailnet_start(1); return; }
    if (what == CANCEL) { online_leave(); online_quiet(); return; }
    if (what == COPY) { online_copy_invite(); return; }
    if (!gamepad_here()) { note = "A gamepad is required"; return; }
    copied = 0;
    if (what < HOST + ONLINE_MODES) online_host(what - HOST, own_name());
    else if (what == INVITED) online_join_copied(own_name());
    else online_join_found(what - NEAR, own_name());
}

int lobby_left(void) { int l = leaving; leaving = 0; if (l) { connecting = 0; online_leave(); online_quiet(); tailnet_end(); note = 0; *native_menu_mode() = 5; } return l; }
void lobby_step(void) {
    int* at = native_menu_mode();
    static int lit;
    if (!online_page_ready()) return;
    if (!begun) { begun = 1; lines = 0; lit = *at; }
    if (!connecting) { connecting = 1; tailnet_start(0); }      /* if this computer has signed in before */
    tailnet_step();
    if (*at >= 1 && *at <= MOST && *at != lit) { lit = *at; note = 0; online_quiet(); }        /* read, once another line is lit */
    if (*at >= BACK) {
        int chosen = *at;
        *at = lit;
        if (chosen == BACK) choose(online_busy() ? CANCEL : LEAVE); else if (chosen - CHOSEN < lines) choose(does[chosen - CHOSEN]);
        if (leaving) return;
    }
    if (online_said()) note = online_said();
    if (!online_busy()) online_look();
    int had = lines, on = lit >= 1 && lit <= lines ? does[lit - 1] : -1, to = 1;
    put_lines();
    if (online_busy() == was_busy && had && !(was_busy && lines != had)) {         /* players come and go in the list: what was lit stays lit, or else the line above it */
        if (on < 0 || (lit <= lines && does[lit - 1] == on)) return;
        to = lit - 1 > lines ? lines : lit > 1 ? lit - 1 : 1;
        for (int i = 0; i < lines; i++) if (does[i] == on) to = i + 1;
    }
    was_busy = online_busy();
    const char* n = note; online_page_light(to - 1); lit = *at = to; note = n; put_lines();
}
