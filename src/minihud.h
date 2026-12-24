/* What Test Your Might and Test Your Sight show over the picture: Deception's own fight bars, ring, letters and pause menu. */
#ifndef MKD_MINIHUD_H
#define MKD_MINIHUD_H
#include "game/game_info.h"
#include "runtime/fonts.h"
enum { HUD = 0x7200, HUD_PRIZE, HUD_CLOCK, HUD_WORDS = 0x7210 };      /* HUD_WORDS + 0 to 7: one id for each line of large letters */
enum { HUD_JARS = 0x7220 };
enum { HUD_SILVER, HUD_GREEN, HUD_RED, HUD_GOLD };
void hud_load(void);
void hud_player(int i, const PlyrInfo* plyr, int bar);      /* the name on that side, with a bar or only the name */
void hud_ring(void);
void hud_fill(int i, float share);
void hud_mark(int i, float share);
void hud_prize(const char* name, int points, int people);   /* what is won: beside the ring, or under it between two players */
void hud_clock(int seconds);        /* below 0: away */
void hud_words(int line, const char* text, int x, int y, int color, float size);
void hud_fade(int oid, int from, int to, int ticks);        /* waits */
/* The button a player presses for something in play, as text whose letter is drawn as that button (src/sprites.c). */
void hud_button(int oid, int player, unsigned int bit, int x, int y);
int hud_button_of(const PfxFontString* s);      /* whose button that text shows, or -1 */
unsigned int hud_pressed(const PlyrInfo* p);    /* in the original controller's bits, whatever the profile made of them */
int hud_paused(void);
void native_pause_menu(PlyrInfo* plyr);         /* game/src/game/menu.c */
#endif
