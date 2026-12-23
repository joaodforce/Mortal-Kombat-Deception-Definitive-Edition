/* The one file with the players' profiles and settings, in the place the system gives programs for such things.
   It is written anew each time and only then takes the old one's place, which is kept next to it. */
#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_TVOS
#include <CoreFoundation/CoreFoundation.h>
#endif
#include <stdio.h>
#include <string.h>
#include "host_data.h"
#include "savefile.h"

enum { SAVE_VERSION = 1, HEAD = 16 };
static const char mark[8] = "MKDSAVE";
static unsigned char* all;      /* the head, then what the game keeps */
static size_t size;
static char path[1024];
static int broken;

static Uint32 sum(const unsigned char* p, size_t n) { Uint32 h = 2166136261u; while (n--) h = (h ^ *p++) * 16777619u; return h; }

#ifdef SDL_PLATFORM_TVOS
/* An Apple TV may clear away an app's files at any time. Its settings stay, and have room for 500 KB. */
static CFStringRef key(const char* file) { return SDL_strcmp(SDL_strrchr(file, '.'), ".old") ? CFSTR("profiles") : CFSTR("profiles before"); }
static void* load(const char* file, size_t* n) {
    CFDataRef d = CFPreferencesCopyAppValue(key(file), kCFPreferencesCurrentApplication);
    void* to = 0;
    if (d && CFGetTypeID(d) == CFDataGetTypeID() && (to = SDL_malloc((*n = CFDataGetLength(d)) + 1))) memcpy(to, CFDataGetBytePtr(d), *n);
    if (d) CFRelease(d);
    return to;
}
static int store(const char* file) {
    CFPropertyListRef last = CFPreferencesCopyAppValue(key(file), kCFPreferencesCurrentApplication);
    CFDataRef d = CFDataCreate(0, all, size);
    if (last && !broken) CFPreferencesSetAppValue(CFSTR("profiles before"), last, kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(key(file), d, kCFPreferencesCurrentApplication);
    if (last) CFRelease(last);
    CFRelease(d);
    broken = 0;
    return CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
}
#else
static void* load(const char* file, size_t* n) { return SDL_LoadFile(file, n); }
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
    read_all(old);
}

int save_read(size_t from, void* to, size_t n) {
    if (all == 0 || HEAD + from + n > size) return 0;
    memcpy(to, all + HEAD + from, n);
    return 1;
}

int save_write(size_t at, const void* what, size_t n) {
    if (HEAD + at + n > size) {
        unsigned char* more = SDL_realloc(all, HEAD + at + n);
        if (more == 0) return 0;
        memset(more + size, 0, HEAD + at + n - size);
        all = more; size = HEAD + at + n;
    }
    memcpy(all + HEAD + at, what, n);
    memcpy(all, mark, 8);
    Uint32 told[2] = {SAVE_VERSION, sum(all + HEAD, size - HEAD)};
    memcpy(all + 8, told, 8);
    if (path[0] == 0) return 1;     /* a test: remembered, not written */
    if (!store(path)) { fprintf(stderr, "cannot save: %s\n", SDL_GetError()); return 0; }
    return 1;
}

long long debug_get_msec_timer(void) { return SDL_GetTicks(); }
