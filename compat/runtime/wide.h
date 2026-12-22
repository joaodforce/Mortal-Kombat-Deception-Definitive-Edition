#ifndef MKD_WIDE_H
#define MKD_WIDE_H
/* The scripts hold addresses in 32 bits. The program and all game memory sit in
   one 4 GB window, so the missing upper half is always the same. */
#include <stdint.h>
#include <stddef.h>
#ifdef _WIN32
#define NATIVE_WINDOW 0ull              /* linked and allocated below 4 GB there */
#else
#define NATIVE_WINDOW 0x100000000ull
#endif
#define WIDE(x) ((void*)((uint32_t)(x) ? NATIVE_WINDOW | (uint32_t)(x) : 0))
void* game_alloc(size_t size);          /* zeroed, inside the window */
void game_free(void* p);
void* game_realloc(void* p, size_t size);
#endif
