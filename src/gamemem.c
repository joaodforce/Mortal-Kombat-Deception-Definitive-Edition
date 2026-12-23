/* The game's memory: one block inside the 4 GB window that scripts can address. */
#include <stddef.h>
#include "runtime/wide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
void* __stdcall VirtualAlloc(void* at, size_t size, unsigned long how, unsigned long access);      /* windows.h and the game's headers do not mix */
#else
#include <sys/mman.h>
#endif
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#else
#define __asan_poison_memory_region(p, n) ((void)0)
#define __asan_unpoison_memory_region(p, n) ((void)0)
#endif

enum { HEAD = 32, GUARD = 32, CLASSES = 128, POOLS = 16 };
typedef struct Block { size_t size; short kind, pool; struct Block* next; } Block;

static unsigned char *base, *top, *end;
static Block* spare[POOLS][CLASSES];

/* Sizes step by a quarter of a power of two, so at most a fifth is wasted. */
static size_t rounded(size_t n, int* kind) {
    size_t s = 32; int k = 0;
    n = n + GUARD < 32 ? 32 : n + GUARD;
    while (s * 2 < n) { s *= 2; k += 4; }
    for (int q = 1; q <= 4; q++) if (s + s / 4 * q >= n) { *kind = k + q; return s + s / 4 * q; }
    *kind = k + 4; return s * 2;
}

/* Before main, so nothing else has settled there yet. The console had 32 MB, but
   pictures and models are unpacked here. */
__attribute__((constructor)) static void open_heap(void) {
    size_t room;
    for (room = (size_t)768 << 20; base == 0 && room >= (size_t)192 << 20; room -= (size_t)64 << 20)
#ifdef _WIN32
    for (uintptr_t at = 0x20000000; at + room <= 0x80000000 && base == 0; at += 0x1000000) base = VirtualAlloc((void*)at, room, 0x203000 /* reserve, commit, and note what is written to, for rewind.c */, 4 /* read and write */);     /* the top bit stays free: some numbers are signed */
#else
    for (uintptr_t at = 0x104000000; at + room <= 0x180000000 && base == 0; at += 0x1000000) {
        void* p = mmap((void*)at, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED) continue;
        if (((uintptr_t)p >> 32) == NATIVE_WINDOW >> 32 && (((uintptr_t)p + room - 1) >> 32) == NATIVE_WINDOW >> 32) base = p;
        else munmap(p, room);
    }
#endif
    if (base == 0) { fprintf(stderr, "no room for the game's memory\n"); abort(); }
    top = base; end = base + room + ((size_t)64 << 20);     /* the loop took one step more */
}

/* The part in use, in whole words. */
void game_heap(void** from, size_t* size) { *from = base; *size = top - base; }
size_t game_heap_room(void) { return end - base; }

/* The game looks at things it has destroyed to see whether their number still matches, so space from one of its fixed
   pools (1 and up) is only used again by that pool. */
void* game_alloc_in(int pool, size_t size) {
    int kind;
    size_t whole = (rounded(size, &kind) + 15) & ~(size_t)15;      /* some of the game's types want 16, and Intel processors insist */
    Block* b;
    if (kind < CLASSES && spare[pool][kind]) { b = spare[pool][kind]; spare[pool][kind] = b->next; }
    else {
        if (kind >= CLASSES || top + HEAD + whole > end) { fprintf(stderr, "out of game memory (%zu bytes)\n", size); abort(); }
        b = (Block*)top; top += HEAD + whole;
    }
    b->size = size; b->kind = kind; b->pool = pool;
    __asan_poison_memory_region((char*)b + HEAD, whole);
    __asan_unpoison_memory_region((char*)b + HEAD, size);
    return memset((char*)b + HEAD, 0, size);
}

void* game_alloc(size_t size) { return game_alloc_in(0, size); }

extern void native_effects_let_go(const char* from, size_t size);
void game_free(void* p) {
    Block* b;
    if (p == 0) return;
    b = (Block*)((char*)p - HEAD);
    native_effects_let_go(p, b->size);
    if (b->pool == 0 && b->size > 32) __asan_poison_memory_region((char*)p + 32, b->size - 32);     /* the game looks at a dead object's head to see that it is dead */
    b->next = spare[b->pool][b->kind]; spare[b->pool][b->kind] = b;
}

void* game_realloc(void* p, size_t size) {
    void* n = game_alloc(size);
    if (p) { size_t had = ((Block*)((char*)p - HEAD))->size; memcpy(n, p, had < size ? had : size); game_free(p); }
    return n;
}
