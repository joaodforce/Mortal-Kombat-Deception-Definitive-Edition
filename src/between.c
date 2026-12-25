/* Test Your Might and Test Your Sight between the fights of Arcade and Versus, as in Deadly Alliance: after so many fights the next one waits
   for one of the two, in turns, with the players' own fighters. Only there do they pay koins, silver or onyx ones. How far a player has come
   is kept in the profile, in two bytes that the game leaves alone. Both need Deadly Alliance's disc. */
#include "game/game_info.h"
#include "game/plyr.h"
#include "game/plyrprofile.h"
#include "game/settings.h"
#include "runtime/outlive.h"
#include "might.h"
#include <stdio.h>
#include <stdlib.h>

extern int mode_of_play, flow_together(void);
extern float p_gamelogic(void);
enum { ARCADE, VERSUS };
static OUTLIVES int fights, turn, here;     /* since the last one; whose turn it is; one is played between two fights */

int between_fights(void) { return here; }
int between_there(void) { return might_there() && sight_there(); }
static int counts(void) { return (mode_of_play == ARCADE || mode_of_play == VERSUS) && !g_game_info.feature_flags.powerbars_locked && !g_game_info.feature_flags.online_game && !flow_together(); }
static OUTLIVES int asked = -1;     /* for tests: MKD_BETWEEN=fights already over, and what happens is printed */
void between_fight_over(void) {
    if (counts()) fights++;
    if (asked > 0) printf("fight over, %d now\n", fights);
}

/* The next screen, or one of the two before it. They lead to the fight themselves. */
MainProcEntryFn between_instead(MainProcEntryFn next) {
    int every = get_minigame_every();
    if (asked < 0) { asked = getenv("MKD_BETWEEN") != 0; if (asked) fights = atoi(getenv("MKD_BETWEEN")); }
    if (asked && next == p_gamelogic) printf("a fight: %d over, every %d, mode %d, silver %u and %u, onyx %u and %u\n", fights, every, mode_of_play, p1_profile.common.koins[KOIN_SILVER], p2_profile.common.koins[KOIN_SILVER], p1_profile.common.koins[KOIN_ONYX], p2_profile.common.koins[KOIN_ONYX]);
    here = 0;
    if (next != p_gamelogic || !counts() || every > MINIGAME_MOST || fights < every || !between_there()) return next;
    if (g_game_info.players[0].player_state != 2 && g_game_info.players[1].player_state != 2) return next;
    fights = 0; here = 1; turn = !turn;
    if (asked) printf("  first %s, level %d\n", turn ? "might" : "sight", between_level(!turn));
    return turn ? p_might_mode : p_sight_mode;
}
int between_in(int player) { return g_game_info.players[player].player_state == 2; }

static PlayerProfile* profile(int player) { return player ? &p2_profile : &p1_profile; }
int between_level(int sight) {      /* of two players, the one who has come further */
    int best = 0;
    for (int i = 0; i < 2; i++) if (between_in(i) && (profile(i)->common.pad30[sight] & 7) > best) best = profile(i)->common.pad30[sight] & 7;
    return best;
}
void between_keep(int sight, int level) { for (int i = 0; i < 2; i++) if (between_in(i)) profile(i)->common.pad30[sight] = level; }
