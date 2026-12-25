/* Motor Kombat inside the game (src/motorgame.c); the race itself is src/motor.c. */
#ifndef MKD_MOTORGAME_H
#define MKD_MOTORGAME_H
#include "platform/main_jump.h"
int motor_there(void);                              /* the player's Armageddon disc was read */
void motor_begin(void);                             /* chosen in the main menu */
MainProcEntryFn motor_instead(MainProcEntryFn next);
float p_motor_mode(void);
int motor_on(void);                                 /* a race is on the screen */
/* src/motorhud.c */
struct MotorWorld; struct Race;
void motorhud_load(unsigned char* file);
int motorhud_count(unsigned int tick);
typedef enum { HUD_NOTHING, HUD_GO, HUD_END } MotorSays;     /* the race is to go off; all is told */
MotorSays motorhud_step(const struct MotorWorld* w, const struct Race* r, const char* const* names, const char* const* heads);
void motorfx_load(void);     /* src/motorfx.c */
#endif
