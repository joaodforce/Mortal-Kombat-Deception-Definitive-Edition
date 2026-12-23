#ifndef MKD_REWIND_H
#define MKD_REWIND_H
#include <stddef.h>
/* Goes back a few ticks, for online play. Only between ticks, as with snapshot.h. */
enum { REWIND_MOST = 9 };
void rewind_start(void);        /* forgets everything before now */
void rewind_mark(void);         /* before each tick */
int rewind_back(int marks);     /* 1: to where the last mark was made; 0 if that is too far */
int rewind_touched(const void* from, size_t size);      /* did the last way back change any of the game's memory here, or near it? */
/* What the game keeps from screen to screen (OUTLIVES), put aside and back as a whole */
void keep_aside(int which);
int keep_back(int which);
enum { KEEP_FRESH, KEEP_OWN, KEEPS };       /* as at the start, before any saves were read; and the player's while they play online */
#endif
