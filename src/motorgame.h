/* Motor Kombat inside the game (src/motorgame.c); the race itself is src/motor.c. */
#ifndef MKD_MOTORGAME_H
#define MKD_MOTORGAME_H
#include "platform/main_jump.h"
int motor_there(void);                              /* the player's Armageddon disc was read */
void motor_begin(void);                             /* chosen in the main menu */
MainProcEntryFn motor_instead(MainProcEntryFn next);
float p_motor_mode(void);
int motor_on(void);                                 /* a race is on the screen */
#endif
