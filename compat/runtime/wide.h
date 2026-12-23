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
/* A reference in a table of the scripts, of which the type is still known: REF(char) name; then AT(row->name) is a char*, and
   POINT(row->name, p) sets it. */
#define REF(type) union __attribute__((packed, aligned(4))) { uint32_t ref; type* kind[0]; }
#define AT(r) ((__typeof__((r).kind[0]))WIDE((r).ref))
#define POINT(r, p) ((r).ref = (uint32_t)(uintptr_t)(p))
void* game_alloc(size_t size);          /* zeroed, inside the window */
void game_free(void* p);
void* game_realloc(void* p, size_t size);
#endif
