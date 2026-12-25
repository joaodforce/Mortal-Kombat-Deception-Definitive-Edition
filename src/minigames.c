/* The page behind MINIGAMES in the main menu: Deadly Alliance's Test Your Might and Test Your Sight, and Armageddon's Motor Kombat, for those who have their discs.
   It is a page of the main menu's own lines, as MK ONLINE's is (OnlinePage in screens.cpp), and a line leads on as src/shortcut.c does. */
#include "game/game_info.h"
#include "game/plyr.h"
#include "platform/main_jump.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_pdata.h"
#include "might.h"
#include "motorgame.h"
#include "scene.h"

extern void online_page_line(int i, const char* text, const char* help, int lit), online_page_count(int n), online_page_light(int i);
extern int online_page_ready(void), *native_menu_mode(void);
extern void page_of_menu(void);

enum { BACK = 0x3FF, CHOSEN = 0x400 };
static int put, lit;

float p_minigames_page(void) { put = 0; page_of_menu(); return -1; }

/* Between ticks. 1: to the main menu, or through it to a game. */
int minigames_step(void) {
    enum { ALWAYS, DEADLY, MOTOR, KINDS };
    static const struct { const char *text, *help, *leads; int from; } known[] = {
        {"TEST YOUR MIGHT", "Break what is before you, as in Deadly Alliance", "might", DEADLY},
        {"TEST YOUR SIGHT", "Follow the koin among the jars, as in Deadly Alliance", "sight", DEADLY},
        {"MOTOR KOMBAT", "Race karts around the lava, as in Armageddon", "motor", MOTOR},
        {"MAIN MENU", "Back to the main menu", 0, ALWAYS}};
    enum { MOST = sizeof known / sizeof *known };
    int there[KINDS] = {1, might_there() && sight_there(), motor_there()}, all[MOST], lines = 0;
    for (int i = 0; i < MOST; i++) if (there[known[i].from]) all[lines++] = i;
    int *at = native_menu_mode(), chosen = -1;
    if (!online_page_ready()) return 0;
    if (*at >= 1 && *at <= lines) lit = *at;
    else if (*at >= BACK) { chosen = *at == BACK ? lines - 1 : *at - CHOSEN; *at = lit; }
    for (int i = 0; i < lines; i++) online_page_line(i, known[all[i]].text, known[all[i]].help, lit == i + 1);
    if (!put) { put = 1; online_page_count(lines); online_page_light(0); lit = *at = 1; }
    if (chosen < 0 || chosen >= lines) return 0;
    if (known[all[chosen]].leads) shortcut_take(known[all[chosen]].leads);
    else *at = 1;       /* what the main menu lights */
    return 1;
}
