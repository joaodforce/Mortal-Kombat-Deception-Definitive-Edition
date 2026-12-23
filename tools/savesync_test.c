/* Plays random games on several made-up devices that share their saves late, in any order or not at all for a while, and
   checks what src/savesync.c makes of it: nothing earned is lost or counted twice, and all devices end up the same.
   clang -Isrc $(pkg-config --cflags --libs sdl3) tools/savesync_test.c src/savesync.c -o tmp/savesync_test && tmp/savesync_test 2000 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "savesync.h"

enum { MOST = 4 };
typedef struct { Sync* s; unsigned char* image; void* passed; size_t size; void* kept; size_t kept_size; } Device;
static Device d[MOST];
static int devices, deleted_any;
static unsigned int seed;
static uint64_t now_;
static int dice(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; }
static unsigned char* prof(Device* v, int i) { return v->image + PROFILES_AT + i * PROFILE; }
static unsigned char* region(Device* v, int i, int r) { return v->image + REGIONS_AT + (size_t)(i * REGIONS + r) * REGION; }
static unsigned get(const unsigned char* p, int at) { unsigned v; memcpy(&v, p + at, 4); return v; }
static void put(unsigned char* p, int at, unsigned v) { memcpy(p + at, &v, 4); }
#define NEED(what, ...) do { if (!(what)) { printf("seed %d: ", round_); printf(__VA_ARGS__); printf(" [%s]\n", #what); exit(1); } } while (0)
static int round_;

static void pass_on(Device* v) { SDL_free(v->passed); v->passed = sync_pack(v->s, 1, &v->size); SDL_free(v->kept); v->kept = sync_pack(v->s, 0, &v->kept_size); }
static void saved(Device* v) { if (sync_seen(v->s, v->image, PLAYING, now_)) pass_on(v); }
static void hear(Device* v, Device* o) {
    if (o->passed == 0) return;
    int r = sync_merge(v->s, o->passed, o->size);
    NEED(r >= 0, "not understood");
}
static void show(Device* v) { sync_show(v->s, v->image); pass_on(v); }
static void restart(Device* v) {
    sync_free(v->s); v->s = sync_unpack(v->kept, v->kept_size);
    NEED(v->s, "own records unreadable");
    sync_seen(v->s, v->image, STARTING, now_); pass_on(v);
}
static int made;
static void create(Device* v, const char* name) {
    for (int i = 0; i < PROFILES; i++) if (!get(prof(v, i), AT_PRESENT)) {
        unsigned char* p = prof(v, i);
        memset(p, 0, PROFILE); p[0] = 1; strcpy((char*)p + AT_NAME, name); put(p, AT_PRESENT, 1); put(p, AT_ID, 1000 + 7919 * ++made);
        for (int r = 0; r < REGIONS; r++) memset(region(v, i, r), 0, REGION);
        saved(v); return;
    }
}
static int any_profile(Device* v) { int n = dice(PROFILES); for (int i = 0; i < PROFILES; i++) if (get(prof(v, (n + i) % PROFILES), AT_PRESENT)) return (n + i) % PROFILES; return -1; }
static unsigned koins_won, wins, stories;
static void play(Device* v) {
    int i = any_profile(v);
    if (i < 0) return;
    unsigned char* p = prof(v, i);
    now_ += dice(3);
    switch (dice(5)) {
    case 0: case 1: { unsigned k = dice(500); put(p, AT_KOINS, get(p, AT_KOINS) + k); put(p, AT_KOINS + 24, get(p, AT_KOINS + 24) + k); koins_won += k; put(p, AT_RECORD, get(p, AT_RECORD) + 1); wins++; saved(v); break; }
    case 2: { int c = dice(COFFINS * 8); unsigned cost = SDL_min(get(p, AT_KOINS), (unsigned)dice(300)); put(p, AT_KOINS, get(p, AT_KOINS) - cost); put(p, AT_KOINS + 48, get(p, AT_KOINS + 48) + cost); p[AT_COFFINS + c / 8] |= 1 << c % 8; saved(v); break; }
    case 3: { int r = dice(REGIONS); put(p, AT_KQ_VALID, 1); put(p, AT_KQ_SERIAL, 1); p[AT_KQ_DIRTY] |= 1 << r; p[AT_KQ_STATE] ^= 1 << r; put(p, AT_KONQUEST + 0x100, ++stories);
        saved(v);       /* the game saves the profile first */
        if (dice(9) == 0) { hear(v, &d[dice(devices)]); }
        unsigned char* g = region(v, i, r); g[0] = 1; g[1] = p[AT_KQ_STATE] >> r & 1; put(g, 4, r + 1); put(g, 100, stories); saved(v); break; }
    case 4: p[AT_NAME + NAME + PIN] = dice(20); saved(v); break;
    }
}
static int by_id(const void* a, const void* b) { unsigned x = get(*(unsigned char**)a, AT_ID), y = get(*(unsigned char**)b, AT_ID); return x < y ? -1 : x > y; }

int main(int argc, char** argv) {
    int rounds = argc > 1 ? atoi(argv[1]) : 200, first = argc > 2 ? atoi(argv[2]) : 1, forks = 0, full = 0;
    for (round_ = first; round_ < first + rounds; round_++) {
        seed = round_ * 7919; now_ = 1000; koins_won = wins = stories = 0; deleted_any = 0; made = 0;
        devices = 2 + dice(MOST - 1);
        int deleting = dice(3) == 0, telling = dice(3) == 0;
        for (int i = 0; i < devices; i++) {
            d[i] = (Device){.s = sync_new(100 + i), .image = calloc(1, SAVED)};
            d[i].passed = 0;
            if (dice(3) && !(telling && i == 1)) create(&d[i], dice(2) ? "JOAO" : "PLAYER ONE");
            pass_on(&d[i]);
        }
        if (telling) { memcpy(d[1].image, d[0].image, SAVED); saved(&d[1]); pass_on(&d[1]); }      /* someone copied the file by hand */
        for (int step = 0; step < 60; step++) {
            Device* v = &d[dice(devices)];
            switch (dice(9)) {
            case 0: if (dice(4) == 0) create(v, "JOAO"); break;
            case 1: hear(v, &d[dice(devices)]); show(v); break;
            case 2: for (int i = 0; i < devices; i++) hear(v, &d[i]); show(v); show(v); break;
            case 3: restart(v); show(v); break;
            case 4: if (deleting && dice(5) == 0) { int i = any_profile(v); if (i >= 0) { memset(prof(v, i), 0, PROFILE); for (int r = 0; r < REGIONS; r++) memset(region(v, i, r), 0, REGION); deleted_any = 1; saved(v); } } break;
            default: play(v);
            }
        }
        for (int k = 0; k < 4; k++) for (int i = 0; i < devices; i++) { for (int j = 0; j < devices; j++) hear(&d[i], &d[j]); show(&d[i]); }
        unsigned char* a[PROFILES]; int na = 0;
        for (int i = 0; i < PROFILES; i++) if (get(prof(&d[0], i), AT_PRESENT)) a[na++] = prof(&d[0], i);
        qsort(a, na, sizeof *a, by_id);
        unsigned lifetime = 0, won = 0;
        for (int i = 0; i < na; i++) { lifetime += get(a[i], AT_KOINS + 24); won += get(a[i], AT_RECORD); NEED((int)get(a[i], AT_KOINS) >= 0, "debt"); }
        forks += na > made;
        if (na == PROFILES) full++;
        else for (int j = 1; j < devices; j++) {
            unsigned char* b[PROFILES]; int nb = 0;
            for (int i = 0; i < PROFILES; i++) if (get(prof(&d[j], i), AT_PRESENT)) b[nb++] = prof(&d[j], i);
            qsort(b, nb, sizeof *b, by_id);
            NEED(na == nb, "device %d has %d profiles and the first %d", j, nb, na);
            for (int i = 0; i < na; i++) {
                for (int k = 0; k < PROFILE; k++) NEED(a[i][k] == b[i][k], "profile %d differs at %#x on device %d", i, k, j);
                int ia = (int)((a[i] - prof(&d[0], 0)) / PROFILE), ib = (int)((b[i] - prof(&d[j], 0)) / PROFILE);
                for (int r = 0; r < REGIONS; r++) if (a[i][AT_KQ_DIRTY] >> r & 1) {
                    NEED(memcmp(region(&d[0], ia, r), region(&d[j], ib, r), REGION) == 0, "region %d differs", r);
                    NEED(region(&d[0], ia, r)[1] == (a[i][AT_KQ_STATE] >> r & 1), "region %d does not fit its profile", r);
                }
            }
        }
        if (na < PROFILES && !deleted_any) {
            NEED(na >= made, "%d profiles of %d", na, made);
            if (na == made) { NEED(lifetime == koins_won, "%u koins instead of %u", lifetime, koins_won); NEED(won == wins, "%u wins instead of %u", won, wins); }
            else NEED(lifetime >= koins_won && won >= wins, "lost koins or wins");
            int last = stories == 0;
            for (int i = 0; i < na; i++) last |= get(a[i], AT_KONQUEST + 0x100) == stories;
            NEED(last, "the last story is nowhere");
        }
        for (int i = 0; i < na; i++) for (int k = 0; k < i; k++) NEED(strcmp((char*)a[i] + AT_NAME, (char*)a[k] + AT_NAME), "two are called %s", a[i] + AT_NAME);
        for (int i = 0; i < devices; i++) { sync_free(d[i].s); free(d[i].image); SDL_free(d[i].passed); SDL_free(d[i].kept); }
    }
    printf("%d rounds are right, %d with a story that became its own profile, %d with all places taken\n", rounds, forks, full);
    return 0;
}
