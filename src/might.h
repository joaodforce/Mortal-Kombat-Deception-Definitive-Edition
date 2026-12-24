/* Test Your Might (src/might.c) and Test Your Sight (src/sight.c) */
#ifndef MKD_MIGHT_H
#define MKD_MIGHT_H
#include "platform/main_jump.h"
int might_there(void);                              /* the player's Deadly Alliance disc was read */
void might_begin(void);                             /* chosen in the main menu */
MainProcEntryFn might_instead(MainProcEntryFn next);
float p_might_mode(void);
int might_on(void);                                 /* one of the two is played */
int sight_there(void);
void sight_begin(void);
float p_sight_mode(void);
int sight_on(void);
extern int sight_level;
void might_draw(void);
#endif
