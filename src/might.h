/* Test Your Might (src/might.c) and Test Your Sight (src/sight.c) */
#ifndef MKD_MIGHT_H
#define MKD_MIGHT_H
#include "platform/main_jump.h"
int might_there(void);                              /* the player's Deadly Alliance disc was read */
void might_begin(void);                             /* chosen in the main menu */
MainProcEntryFn might_instead(MainProcEntryFn next);
float p_might_mode(void), p_gamelogic(void);
int might_on(void);                                 /* one of the two is played */
int sight_there(void);
void sight_begin(void);
float p_sight_mode(void);
int sight_on(void);
extern int sight_level;
void might_draw(void);
/* src/between.c: both of them between two fights */
MainProcEntryFn between_instead(MainProcEntryFn next);
int between_there(void);
int between_fights(void);                           /* one is played there, and pays koins */
int between_in(int player);
int between_level(int sight);
void between_keep(int sight, int level);
enum { KOIN_SILVER, KOIN_ONYX };                    /* the game's own numbers */
#endif
