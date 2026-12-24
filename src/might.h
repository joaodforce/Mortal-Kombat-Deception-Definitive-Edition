/* Test Your Might (src/might.c) */
#ifndef MKD_MIGHT_H
#define MKD_MIGHT_H
#include "platform/main_jump.h"
int might_there(void);                              /* the player's Deadly Alliance disc was read */
void might_begin(void);                             /* chosen in the main menu */
MainProcEntryFn might_instead(MainProcEntryFn next);
float p_might_mode(void);
int might_paused(void);
void might_draw(void);
#endif
