/* The screen where one picks the track and the driver for Motor Kombat (src/motormenu.cpp). */
#ifndef MKD_MOTORMENU_H
#define MKD_MOTORMENU_H
#include "platform/main_jump.h"
float p_motor_select(void);
/* In src/motorgame.c. The track, in the original's order: the ice, the volcano, the jungle, the desert, the town. Less than 0 only asks. */
int motor_track(int which);
void motor_picks(int seat, int which);       /* who drives for each of four players; -1: nobody plays there */
int motor_pick(int seat);
#endif
