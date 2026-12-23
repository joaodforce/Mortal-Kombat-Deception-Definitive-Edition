/* Remembers the whole state of the game, its variables and its memory, and puts it back: a rematch starts from the same
   untouched arena without loading anything. The window, the renderer and SDL keep their own variables in another segment
   (host_data.h) and in the system's memory. */
#include <stdint.h>
#include <stdio.h>
#ifdef _WIN32
#include <stdlib.h>
#include "windows_host.h"
#else
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <sys/mman.h>
#endif
#include "host_data.h"
#include "snapshot.h"
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif

enum { PARTS = 3 };         /* the game's variables, on Windows in two pieces, and its memory */
static struct { uint64_t* kept; size_t size[PARTS], room; } all[SNAPSHOTS];
static struct { uint64_t* from; size_t size; } part[PARTS];

__attribute__((no_sanitize("address", "undefined"), noinline)) static void copy(uint64_t* to, const uint64_t* from, size_t bytes) {
    for (volatile const uint64_t* f = from; (const uint64_t*)f < from + bytes / 8; f++) *to++ = *f;
}

static uint64_t* host_room(size_t size) {
#ifdef _WIN32
    return calloc(1, size);
#else
    void* p = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return p == MAP_FAILED ? 0 : p;
#endif
}
static void no_host_room(void* p, size_t size) {
#ifdef _WIN32
    free(p);
#else
    munmap(p, size);
#endif
}

static void find_parts(void) {
    void game_heap(void** from, size_t* size);
    void* at; size_t size;
#ifdef _WIN32
    part[0].from = windows_section(".data", &part[0].size); part[1].from = windows_section(".bss", &part[1].size);     /* some linkers make one of the two */
#else
    unsigned long data;
    part[0].from = (uint64_t*)getsegmentdata(&_mh_execute_header, "__DATA", &data); part[0].size = data;
#endif
    game_heap(&at, &size); part[2].from = at; part[2].size = size;
}

#ifndef _WIN32
void* snapshot_variables(size_t* size) { unsigned long n; void* at = getsegmentdata(&_mh_execute_header, "__DATA", &n); *size = n; return at; }       /* for rewind.c */
#endif

void snapshot_take(int which) {
    uint64_t* kept = all[which].kept;
    size_t need = 0, room = all[which].room;
    find_parts();
    for (int i = 0; i < PARTS; i++) need += part[i].size;
    if (need > room) {
        if (kept) no_host_room(kept, room);
        room = need; kept = host_room(room);
        if (kept == 0) { fprintf(stderr, "no room to remember the match\n"); all[which].kept = 0; all[which].room = 0; return; }
    }
    all[which].kept = kept; all[which].room = room;
    for (int i = 0; i < PARTS; kept += part[i].size / 8, i++) { all[which].size[i] = part[i].size; copy(kept, part[i].from, part[i].size); }
}

int snapshot_restore(int which) {
    uint64_t* kept = all[which].kept;
    if (kept == 0) return 0;
#if __has_feature(address_sanitizer)
    { void game_heap(void** from, size_t* size); void* at; size_t size; game_heap(&at, &size); __asan_unpoison_memory_region(at, size); }       /* less is caught from here on, but nothing falsely */
#endif
    for (int i = 0; i < PARTS; kept += all[which].size[i] / 8, i++) copy(part[i].from, kept, all[which].size[i]);
    return 1;
}
