/* The screen where one picks the track and the driver for Motor Kombat (src/motormenu.cpp). */
#ifndef MKD_MOTORMENU_H
#define MKD_MOTORMENU_H
#include "platform/main_jump.h"
float p_motor_select(void);
/* In src/motorgame.c. The track, in the original's order: the ice, the volcano, the jungle, the desert, the town. Less than 0 only asks. */
int motor_track(int which);
int motor_driver(int which);         /* the same */
#endif
