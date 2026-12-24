/* window.c: the windows of our own pages, put together like the pause menu's from the same pictures */
#ifndef WINDOW_H
#define WINDOW_H
#include "runtime/fonts.h"
enum { WINDOW_TITLE = 25, WINDOW_TOP = 50 };       /* from the inside's top: where the title is written, and where the page may begin */
enum { FONT_TITLE, FONT_LINE };
/* the inside of the frame, on the game's 640 by 480; the roof reaches 25 further out and 20 up, the foot 23 down (43 with the emblem) */
void window_frame(float l, float t, float r, float b);
void window_line(float l, float r, float y, int bright);       /* one that fades out to both sides, as between the menu's lines */
void window_row(float l, float r, float t, float b, int chosen);
void window_box(float l, float t, float r, float b, const unsigned char* colour);
PfxFontSlot* window_font(int which);        /* the pause menu's own letters */
void window_words(PfxFontSlot* font, const char* text, float x, float y, int middle, const unsigned char* colour);
#endif
