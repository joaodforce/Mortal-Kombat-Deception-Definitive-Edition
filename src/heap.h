/* Built into every game-side file: what they allocate lives in the game's own memory, so snapshot.c can put it all back. */
#ifndef MKD_HEAP_H
#define MKD_HEAP_H
#include <stdlib.h>
void* game_alloc(size_t size);
void game_free(void* p);
void* game_realloc(void* p, size_t size);
#define malloc(n) game_alloc(n)
#define calloc(a, b) game_alloc((size_t)(a) * (b))
#define realloc(p, n) game_realloc(p, n)
#define free(p) game_free(p)
#endif
