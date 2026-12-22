/* Remembers the whole state of the game, its variables and its memory, and puts it back: a rematch starts from the same
   untouched arena without loading anything. The window, the renderer and SDL keep their own variables in another segment
   (host_data.h) and in the system's memory. */
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include "host_data.h"
#include "snapshot.h"
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif

static uint64_t *kept, *data_from, *heap_from;
static size_t data_size, heap_size, room;

__attribute__((no_sanitize("address", "undefined"), noinline)) static void copy(uint64_t* to, const uint64_t* from, size_t bytes) {
    for (volatile const uint64_t* f = from; (const uint64_t*)f < from + bytes / 8; f++) *to++ = *f;
}

void snapshot_take(void) {
    void game_heap(void** from, size_t* size);
    unsigned long size;
    void* at;
    data_from = (uint64_t*)getsegmentdata(&_mh_execute_header, "__DATA", &size); data_size = size;
    game_heap(&at, &heap_size); heap_from = at;
    if (data_size + heap_size > room) {
        if (kept) munmap(kept, room);
        room = data_size + heap_size;
        kept = mmap(0, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (kept == MAP_FAILED) { fprintf(stderr, "no room to remember the match\n"); kept = 0; room = 0; return; }
    }
    copy(kept, data_from, data_size); copy(kept + data_size / 8, heap_from, heap_size);
}

int snapshot_restore(void) {
    if (kept == 0) return 0;
#if __has_feature(address_sanitizer)
    { void game_heap(void** from, size_t* size); void* at; size_t size; game_heap(&at, &size); __asan_unpoison_memory_region(at, size); }       /* less is caught from here on, but nothing falsely */
#endif
    copy(data_from, kept, data_size); copy(heap_from, kept + data_size / 8, heap_size);
    return 1;
}
