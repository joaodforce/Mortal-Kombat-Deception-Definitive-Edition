#ifndef MKD_SAVESYNC_H
#define MKD_SAVESYNC_H
#include <stddef.h>
#include <stdint.h>
/* Where things are in what the game saves; saves.c checks these against the game's own declarations. */
enum {
    PROFILES = 8, PROFILE = 0x5C0, REGIONS = 8, REGION = 0x1F54,
    PROFILES_AT = 0x70, REGIONS_AT = 0x2E78, SAVED = REGIONS_AT + PROFILES * REGIONS * REGION,
    AT_NAME = 8, NAME = 0xB, AT_PIN = 0x13, PIN = 6,
    AT_RECORD = 0x1C, RECORDS = 7,                  /* arcade wins to towers finished */
    AT_KOINS = 0x40, KOINS = 6, KOIN_COUNTS = 30, AT_SPENT = 0x70,   /* what there is now, then what was ever won, spent and wagered */
    AT_COFFINS = 0xB8, COFFINS = 0x4B,
    AT_UNLOCKED = 0x148, UNLOCKED = 0x48,
    AT_KONQUEST = 0x190, KONQUEST = 0x36C, AT_KQ_VALID = 0x190, AT_KQ_SERIAL = 0x194,
    AT_KQ_DIRTY = 0x1EF, AT_KQ_STATE = 0x1F0,       /* which regions were ever saved, and which of its two states each has: bits */
    AT_CHESS = 0x4FC, CHESS = 6, AT_PUZZLE = 0x52C, PUZZLE = 6, AT_CHAIN = 0x544, AT_DROP = 0x54C,
    AT_PRESENT = 0x5B4, AT_ID = 0x5B8,
    COUNTS = RECORDS + KOIN_COUNTS + CHESS + PUZZLE
};
typedef struct Sync Sync;
Sync* sync_new(uint64_t device);
void sync_free(Sync* s);
uint64_t sync_device(const Sync* s);
/* What changed in the image since it was last seen here. PLAYING: the game saved it, so a profile that is missing was deleted. */
enum { STARTING, PLAYING };
int sync_seen(Sync* s, const unsigned char* image, int when, uint64_t now);
int sync_merge(Sync* s, const void* theirs, size_t size);       /* 1: something new, 0: nothing, -1: not understood */
int sync_show(Sync* s, unsigned char* image);                   /* puts the profiles into the image; 1 if that changed it */
/* As one piece of data. For others, what only matters on this device is left out. SDL_free it. */
void* sync_pack(const Sync* s, int for_others, size_t* size);
Sync* sync_unpack(const void* data, size_t size);
#endif
