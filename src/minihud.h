/* What Test Your Might and Test Your Sight share: the clock, the pictures of the buttons, and what is pressed. */
#ifndef MKD_MINIHUD_H
#define MKD_MINIHUD_H
#include "game/game_info.h"
#include "runtime/fonts.h"
enum { HUD_CLOCK = 0x7202, HUD_JARS = 0x7220 };
void hud_load(void);
void hud_clock(int seconds);        /* below 0: away */
void hud_fade(int oid, int from, int to, int ticks);        /* waits */
/* The button a player presses for something in play, as text whose letter is drawn as that button (src/sprites.c). */
void hud_button(int oid, int player, unsigned int bit, int x, int y);
int hud_button_of(const PfxFontString* s);      /* whose button that text shows, or -1 */
unsigned int hud_pressed(const PlyrInfo* p);    /* in the original controller's bits, whatever the profile made of them */
int hud_paused(void);
void hud_hear_out(unsigned int sound);          /* waits until it has ended or somebody presses a button */
void native_pause_menu(PlyrInfo* plyr);         /* game/src/game/menu.c */
#endif
