/* The one file with the players' profiles and settings, in the place the system gives programs for such things.
   It is written anew each time and only then takes the old one's place, which is kept next to it.
   Next to it is also what savesync.c has to remember, if the profiles are shared with other devices. */
#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_TVOS
#include <CoreFoundation/CoreFoundation.h>
#include <compression.h>
#endif
#include <stdio.h>
#include <string.h>
#include "host_data.h"
#include "savefile.h"
#include "savesync.h"
#include "cloud.h"

enum { SAVE_VERSION = 1, HEAD = 16 };
static const char mark[8] = "MKDSAVE";
static unsigned char* all;      /* the head, then what the game keeps */
static size_t size;
static char path[1024];
static int broken, recovered;       /* the file was damaged; what is here is the one before it */

static int shut;
void save_shut(int on) { shut = on; }         /* online: what either player has saved must not matter to the other */
static Uint32 sum(const unsigned char* p, size_t n) { Uint32 h = 2166136261u; while (n--) h = (h ^ *p++) * 16777619u; return h; }

#ifdef SDL_PLATFORM_TVOS
/* An Apple TV may clear away an app's files at any time. Its settings stay, and have room for 500 KB. Konquest's places are
   mostly empty and would take that much with eight profiles, so what is large is packed. */
enum { LARGE = 32 << 10, MOST = 32 << 20 };
static const char packed_mark[8] = "MKDPACK";
static CFStringRef key(const char* file) {
    const char* end = SDL_strrchr(file, '.');
    static const char* const names[][3] = {{".controls", "controls", "test controls"}, {".old", "profiles before", "test profiles before"}, {".alone", "profiles alone", "test profiles alone"}, {".sync", "sync", "test sync"}, {".mkd", "profiles", "test profiles"}};
    int test = SDL_getenv("MKD_SAVES") != 0, i = 0;       /* there are no folders here, so a test has names of its own */
    while (i < 4 && SDL_strcmp(end, names[i][0])) i++;
    return CFStringCreateWithCStringNoCopy(0, names[i][1 + test], kCFStringEncodingASCII, kCFAllocatorNull);
}
static void* load(const char* file, size_t* n) {
    CFDataRef d = CFPreferencesCopyAppValue(key(file), kCFPreferencesCurrentApplication);
    unsigned char* to = 0;
    if (d && CFGetTypeID(d) == CFDataGetTypeID()) {
        const unsigned char* from = CFDataGetBytePtr(d);
        Uint64 full;
        *n = CFDataGetLength(d);
        if (*n > 16 && !memcmp(from, packed_mark, 8)) {
            memcpy(&full, from + 8, 8);
            if (full <= MOST && (to = SDL_malloc(full + 1)) && compression_decode_buffer(to, full, from + 16, *n - 16, 0, COMPRESSION_ZLIB) != full) { SDL_free(to); to = 0; }
            *n = full;
        } else if ((to = SDL_malloc(*n + 1))) memcpy(to, from, *n);
    }
    if (d) CFRelease(d);
    return to;
}
static int keep(const char* file, const void* what, size_t n) {
    unsigned char* packed = n > LARGE ? SDL_malloc(n + 16) : 0;
    size_t small = packed ? compression_encode_buffer(packed + 16, n, what, n, 0, COMPRESSION_ZLIB) : 0;
    if (small) { Uint64 full = n; memcpy(packed, packed_mark, 8); memcpy(packed + 8, &full, 8); }
    CFDataRef d = CFDataCreate(0, small ? packed : what, small ? small + 16 : n);
    SDL_free(packed);
    if (d == 0) return 0;
    CFPreferencesSetAppValue(key(file), d, kCFPreferencesCurrentApplication);
    CFRelease(d);
    return CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
}
static int store(const char* file) {
    CFPropertyListRef last = CFPreferencesCopyAppValue(key(file), kCFPreferencesCurrentApplication);
    if (last && !broken) CFPreferencesSetAppValue(key(".old"), last, kCFPreferencesCurrentApplication);
    if (last) CFRelease(last);
    broken = 0;
    return keep(file, all, size);
}
#else
static void* load(const char* file, size_t* n) { return SDL_LoadFile(file, n); }
static int keep(const char* file, const void* what, size_t n) {
    char fresh[1060];
    snprintf(fresh, sizeof fresh, "%s.new", file);
    return SDL_SaveFile(fresh, what, n) && SDL_RenamePath(fresh, file);
}
static int store(const char* file) {
    char fresh[1040], old[1040];
    snprintf(fresh, sizeof fresh, "%s.new", file); snprintf(old, sizeof old, "%s.old", file);
    if (!SDL_SaveFile(fresh, all, size)) return 0;
    if (broken) { char aside[1040]; snprintf(aside, sizeof aside, "%s.damaged", file); SDL_RenamePath(file, aside); broken = 0; }
    else if (SDL_GetPathInfo(file, 0)) SDL_RenamePath(file, old);
    return SDL_RenamePath(fresh, file);
}
#endif

static int read_all(const char* from) {
    size_t n;
    Uint32 told[2];
    unsigned char* data = load(from, &n);
    if (data == 0) return 0;
    if (n >= HEAD) memcpy(told, data + 8, 8);
    if (n < HEAD || memcmp(data, mark, 8) || told[0] != SAVE_VERSION || told[1] != sum(data + HEAD, n - HEAD)) { SDL_free(data); return -1; }
    SDL_free(all); all = data; size = n;
    return 1;
}

void save_open(int for_real) {
    const char* folder = SDL_getenv("MKD_SAVES");      /* for tests */
    char* own = 0;
    char old[1040];
    if (folder == 0 && for_real) folder = own = SDL_GetPrefPath(0, "Mortal Kombat Deception Definitive Edition");
    if (folder == 0) { if (for_real) fprintf(stderr, "nowhere to save: %s\n", SDL_GetError()); return; }
    snprintf(path, sizeof path, "%s%s%s", folder, *folder && strchr("/\\", folder[strlen(folder) - 1]) ? "" : "/", "profiles.mkd");
    SDL_free(own);
    int got = read_all(path);
    if (got > 0) return;
    snprintf(old, sizeof old, "%s.old", path);
    if (got < 0) { fprintf(stderr, "%s is damaged; taking the one before it\n", path); broken = 1; }
    recovered = read_all(old) > 0;
}

int save_read(size_t from, void* to, size_t n) {
    if (shut) return 0;
    if (all == 0) return 0;
    if (HEAD + from + n > size) {       /* save_news() leaves out the zeros at the end, which can be the last part of a Konquest region */
        if (from < REGIONS_AT) return 0;
        size_t there = HEAD + from < size ? size - HEAD - from : 0;
        memcpy(to, all + HEAD + from, there); memset((char*)to + there, 0, n - there);
        return 1;
    }
    memcpy(to, all + HEAD + from, n);
    return 1;
}

void* save_beside_read(const char* name, size_t* n) { char file[1060]; if (*path == 0) return 0; snprintf(file, sizeof file, "%s.%s", path, name); return load(file, n); }
int save_beside_write(const char* name, const void* what, size_t n) { char file[1040]; if (*path == 0) return 0; snprintf(file, sizeof file, "%s.%s", path, name); return keep(file, what, n); }

static void seal(void) {
    memcpy(all, mark, 8);
    Uint32 told[2] = {SAVE_VERSION, sum(all + HEAD, size - HEAD)};
    memcpy(all + 8, told, 8);
}

unsigned int save_new_number(void) { Uint64 n = ((Uint64)SDL_rand_bits() << 32 ^ SDL_rand_bits() ^ SDL_GetPerformanceCounter()) * 0x9E3779B97F4A7C15ull; return (unsigned int)(n >> 32); }

/* Sharing with other devices */
static Sync* shared;
static void* passed_on;         /* what the others were last given */
static size_t passed_size;

static unsigned char* image(void) {      /* with room for everything; the file ends where nothing more was ever saved */
    unsigned char* p = SDL_calloc(1, SAVED);
    if (p && all) memcpy(p, all + HEAD, SDL_min(size - HEAD, SAVED));
    return p;
}
static Uint64 clock_now(void) { SDL_Time t; return SDL_GetCurrentTime(&t) ? SDL_NS_TO_SECONDS(t) : 0; }
static int sync_keep(void) {
    char file[1040];
    size_t n;
    void* data = sync_pack(shared, 0, &n);
    snprintf(file, sizeof file, "%s.sync", path);
    int kept = data && keep(file, data, n);
    SDL_free(data);
    if (!kept) fprintf(stderr, "cannot keep what is needed to share saves: %s\n", SDL_GetError());
    return kept;
}
static void sync_pass_on(void) {
    size_t n;
    char name[32];
    void* data = sync_pack(shared, 1, &n);
    if (data == 0 || (passed_on && n == passed_size && memcmp(data, passed_on, n) == 0)) { SDL_free(data); return; }
    snprintf(name, sizeof name, "saves.%016llx", (unsigned long long)sync_device(shared));
    cloud_put(name, data, n);
    SDL_free(passed_on); passed_on = data; passed_size = n;
}
static int joined;
static void join_one(const void* data, size_t n) {
    int new = sync_merge(shared, data, n);
    if (new < 0) fprintf(stderr, "another device's saves are damaged or from a newer version of the game; leaving them alone\n");
    joined |= new > 0;
}

/* The game asks for this where a console would notice that a memory card was put in, when no profile is in use.
   1: other profiles are in the file now. EMPTY is what the game saves when there is nothing yet. */
int save_news(const void* empty, size_t n) {
    if (shut) return 0;
    static int asked;
    int started = 0;
    if (!asked) {
        char file[1040];
        size_t kept_size;
        asked = 1;
        if (path[0] == 0 || !cloud_start()) return 0;
        snprintf(file, sizeof file, "%s.sync", path);
        void* kept = load(file, &kept_size);
        shared = kept ? sync_unpack(kept, kept_size) : 0;
        SDL_free(kept);
        started = 1 + (shared == 0);
        if (shared == 0) {
            Uint64 device = (Uint64)SDL_rand_bits() << 32 ^ SDL_rand_bits() ^ SDL_GetPerformanceCounter() ^ clock_now() << 20;
            shared = sync_new(device | 2);
        }
    }
    if (shared == 0 || (!cloud_news() && !started)) return 0;
    unsigned char* now = image();
    if (now == 0) return 0;
    if (all == 0) memcpy(now, empty, SDL_min(n, SAVED));
    if (started == 1 && all && !recovered) sync_seen(shared, now, STARTING, clock_now());
    joined = 0;
    cloud_each(join_one);
    if (started == 2 && all) sync_seen(shared, now, STARTING, clock_now());      /* nothing is known here yet, but the others may know these profiles */
    int changed = sync_show(shared, now), done = 0;
    if (changed) {
        char file[1040];
        void* before;
        snprintf(file, sizeof file, "%s.alone", path);
        before = all ? load(file, &(size_t){0}) : 0;
        int safe = all == 0 || before || keep(file, all, size);        /* the first time, everything as it was stays next to it */
        SDL_free(before);
        size_t end = SAVED;
        while (end > n && now[end - 1] == 0) end--;
        end = SDL_max(end, all ? size - HEAD : 0);
        unsigned char* fresh = safe ? SDL_malloc(HEAD + end) : 0;
        if (fresh && sync_keep()) {         /* first this, then the profiles: sync_seen can tell when only one was done */
            memcpy(fresh + HEAD, now, end);
            SDL_free(all); all = fresh; size = HEAD + end;
            seal();
            done = store(path);
            if (!done) fprintf(stderr, "cannot save: %s\n", SDL_GetError());
        } else SDL_free(fresh);
        if (!done) { cloud_stop(); sync_free(shared); shared = 0; }        /* without a place to write, leave everything as it is until the next start */
    } else if (joined || started) sync_keep();
    SDL_free(now);
    recovered = 0;
    if (shared) sync_pass_on();
    return done;
}

int save_write(size_t at, const void* what, size_t n) {
    if (shut) return 1;
    if (HEAD + at + n > size) {
        unsigned char* more = SDL_realloc(all, HEAD + at + n);
        if (more == 0) return 0;
        memset(more + size, 0, HEAD + at + n - size);
        all = more; size = HEAD + at + n;
    }
    memcpy(all + HEAD + at, what, n);
    seal();
    if (path[0] == 0) return 1;     /* a test: remembered, not written */
    if (!store(path)) { fprintf(stderr, "cannot save: %s\n", SDL_GetError()); return 0; }
    unsigned char* now = shared ? image() : 0;
    if (now) {
        if (sync_seen(shared, now, PLAYING, clock_now()) && sync_keep()) sync_pass_on();
        SDL_free(now);
    }
    return 1;
}

long long debug_get_msec_timer(void) { return SDL_GetTicks(); }
