#ifndef MKD_SAVEFILE_H
#define MKD_SAVEFILE_H
#include <stddef.h>
void save_open(int for_real);       /* once, at the start; otherwise nothing is written, unless MKD_SAVES names a folder */
int save_read(size_t from, void* to, size_t size);      /* 0: nothing was saved there yet */
int save_write(size_t at, const void* what, size_t size);
int save_news(const void* empty, size_t size);          /* 1: profiles from the player's other devices were added */
unsigned int save_new_number(void);     /* one that no other device comes up with */
/* A small file next to the profiles that stays on this device: SDL_free what is read. */
void* save_beside_read(const char* name, size_t* n);
int save_beside_write(const char* name, const void* what, size_t n);
#endif
