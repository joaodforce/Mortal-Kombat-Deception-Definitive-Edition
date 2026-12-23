/* Brings the profiles of several devices together. No device ever waits for another or overwrites what another wrote:
   each keeps a record of every profile, passes its records on, and joins the others' records with its own. Joining gives
   the same result in any order and any number of times.
   - Numbers that count (wins, koins) are kept apart by the device that added to them, and the profile has the sum.
   - Opened koffins and unlocked things are open if they are open anywhere.
   - Everything else a player sets (icon, buttons) is taken from where it was changed last.
   - Konquest is one story and cannot be added up. If one side has seen the other's story, the newer one stays. If both
     went on without knowing of each other, the later one stays and the other becomes a profile of its own.
   A "dot" is a device and the number of its change. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include "host_data.h"
#include "savesync.h"

enum { DEVICES = 16, MOST_RECORDS = 200, SYNC_VERSION = 1 };
static const char mark[8] = "MKDSYNC";
typedef struct { uint64_t device; uint32_t n, unused; } Dot;       /* n 0: none */
typedef struct { uint64_t device; uint32_t n, by[COUNTS]; } Added;  /* device 0: what the profile had when syncing began */

typedef struct {
    uint32_t id;
    unsigned char pin[PIN], unused[2];
    Dot seen[DEVICES], gone[DEVICES];       /* the changes in here; those that were in it when it was deleted */
    Added added[DEVICES];
    uint64_t set_at, set_by;
    unsigned char now[PROFILE];             /* all but the counts and Konquest */
    Dot story, story_seen[DEVICES];
    uint64_t story_at;
    unsigned char story_profile[PROFILE];   /* the whole profile as it was then, should it have to stand on its own */
    uint32_t story_regions;                 /* bits; the regions follow */
    uint32_t shown;                         /* from here on only for this device: it is in the game's list, */
    unsigned char local[PROFILE];           /* and looked like this */
    uint32_t local_regions;
} Fixed;
typedef struct { Fixed f; unsigned char region[REGIONS][REGION]; } Record;
typedef struct { char mark[8]; uint32_t version, sum; uint64_t device; uint32_t count, fixed, before, unused; } Head;
_Static_assert(sizeof(Head) == 40 && sizeof(Fixed) % 8 == 0 && offsetof(Fixed, now) == 16 + 32 * 16 + 16 * sizeof(Added) + 16, "the same on every device");

struct Sync { uint64_t device; uint32_t before; int count; Record** all; };

static uint32_t sum(uint32_t from, const void* what, size_t n) {
    const unsigned char* p = what;
    uint64_t h = from, v;
    for (; n >= 8; n -= 8, p += 8) { memcpy(&v, p, 8); h = (h ^ v) * 0x9E3779B97F4A7C15u; h ^= h >> 32; }
    while (n--) h = (h ^ *p++) * 0x9E3779B97F4A7C15u, h ^= h >> 32;
    return (uint32_t)h;
}
enum { SUM = 2166136261u };
static uint64_t sum64(const void* a, size_t n) { uint64_t h = sum(SUM, a, n); return h << 32 | sum((uint32_t)h ^ 0x5BD1E995u, a, n) | 1; }

/* What each byte of a profile is */
enum { SETTING, COUNT, OPENED, BEST, STORY };
static int kind(int at) {
#define IN(from, size) (at >= (from) && at < (from) + (size))
    if (IN(AT_RECORD, RECORDS * 4) || IN(AT_KOINS, KOIN_COUNTS * 4) || IN(AT_CHESS, CHESS * 4) || IN(AT_PUZZLE, PUZZLE * 4)) return COUNT;
    if (IN(AT_COFFINS, COFFINS) || IN(AT_UNLOCKED, UNLOCKED)) return OPENED;
    if (IN(AT_CHAIN, 4) || IN(AT_DROP, 4)) return BEST;
    return IN(AT_KONQUEST, KONQUEST) ? STORY : SETTING;
#undef IN
}
static int count_at(int i) {
    if (i < RECORDS) return AT_RECORD + 4 * i;
    if ((i -= RECORDS) < KOIN_COUNTS) return AT_KOINS + 4 * i;
    if ((i -= KOIN_COUNTS) < CHESS) return AT_CHESS + 4 * i;
    return AT_PUZZLE + 4 * (i - CHESS);
}
static int is_balance(int i) { return i >= RECORDS && i < RECORDS + KOINS; }      /* the only count that can go down */
static uint32_t get(const unsigned char* p, int at) { uint32_t v; memcpy(&v, p + at, 4); return v; }
static void put(unsigned char* p, int at, uint32_t v) { memcpy(p + at, &v, 4); }

static int has(const Dot* in, Dot d) {
    if (d.n == 0) return 1;
    for (int i = 0; i < DEVICES; i++) if (in[i].n && in[i].device == d.device) return in[i].n >= d.n;
    return 0;
}
static int note(Dot* in, Dot d) {
    if (has(in, d)) return 0;
    int at = -1;
    for (int i = DEVICES - 1; i >= 0; i--) if (in[i].n == 0) at = i;
    for (int i = 0; i < DEVICES; i++) if (in[i].n && in[i].device == d.device) at = i;
    if (at < 0) { fprintf(stderr, "saves of too many devices\n"); return 0; }
    in[at] = d; in[at].unused = 0;
    return 1;
}
static int note_all(Dot* in, const Dot* more) { int any = 0; for (int i = 0; i < DEVICES; i++) any |= note(in, more[i]); return any; }
static int dead(const Record* r) {
    int any = 0;
    for (int i = 0; i < DEVICES; i++) { if (!has(r->f.gone, r->f.seen[i])) return 0; any |= r->f.gone[i].n; }
    return any != 0;
}
static Added* added_by(Record* r, uint64_t device) {
    Added* empty = 0;
    for (int i = DEVICES - 1; i >= 0; i--) {
        if (r->f.added[i].n && r->f.added[i].device == device) return &r->f.added[i];
        if (r->f.added[i].n == 0) empty = &r->f.added[i];
    }
    if (empty) empty->device = device;
    return empty;
}

Sync* sync_new(uint64_t device) { Sync* s = SDL_calloc(1, sizeof *s); if (s) s->device = device; return s; }
void sync_free(Sync* s) { if (s) { for (int i = 0; i < s->count; i++) SDL_free(s->all[i]); SDL_free(s->all); SDL_free(s); } }
uint64_t sync_device(const Sync* s) { return s->device; }
static Record* find(const Sync* s, uint32_t id, const unsigned char* pin) {
    for (int i = 0; i < s->count; i++) if (s->all[i]->f.id == id && memcmp(s->all[i]->f.pin, pin, PIN) == 0) return s->all[i];
    return 0;
}
static Record* add(Sync* s) {
    Record** more = s->count < MOST_RECORDS ? SDL_realloc(s->all, (s->count + 1) * sizeof *more) : 0;
    if (more) s->all = more;
    Record* r = more ? SDL_calloc(1, sizeof *r) : 0;
    if (r) s->all[s->count++] = r;
    return r;
}

/* The regions that a profile says it has. The game saves a profile first and then the region; between the two they do not fit. */
static int whole(const unsigned char* p, const unsigned char* regions) {
    for (int i = 0; i < REGIONS; i++) {
        const unsigned char* r = regions + i * REGION;
        if (p[AT_KQ_DIRTY] >> i & 1 && (r[0] == 0 || r[1] != (p[AT_KQ_STATE] >> i & 1) || get(r, 4) != (uint32_t)i + 1)) return 0;
    }
    return 1;
}
static uint32_t regions_sum(const unsigned char* p, const unsigned char* regions) {
    uint32_t h = SUM;
    for (int i = 0; i < REGIONS; i++) if (p[AT_KQ_DIRTY] >> i & 1) h = sum(h, regions + i * REGION, REGION);
    return h;
}
static int begun(const unsigned char* p) { return get(p, AT_KQ_VALID) || get(p, AT_KQ_SERIAL) || p[AT_KQ_DIRTY]; }
static void take_story(Record* r, const unsigned char* p, const unsigned char* regions, Dot dot, uint64_t at) {
    r->f.story = dot; r->f.story_at = at; note(r->f.story_seen, dot);
    memcpy(r->f.story_profile, p, PROFILE);
    memcpy(r->f.story_profile + AT_NAME, r->f.now + AT_NAME, NAME);     /* without the number we may have added */
    r->f.story_regions = p[AT_KQ_DIRTY];
    memset(r->region, 0, sizeof r->region);
    for (int i = 0; i < REGIONS; i++) if (r->f.story_regions >> i & 1) memcpy(r->region[i], regions + i * REGION, REGION);
}

/* The first record of a profile. Two devices that begin with the same profile must come to the same one. */
static void begin(Record* r, const unsigned char* p, const unsigned char* regions) {
    r->f.id = get(p, AT_ID); memcpy(r->f.pin, p + AT_PIN, PIN);
    Dot first = {0, 1, 0};
    note(r->f.seen, first);
    r->f.added[0].n = 1;
    for (int i = 0; i < COUNTS; i++) r->f.added[0].by[i] = get(p, count_at(i));
    memcpy(r->f.now, p, PROFILE);
    r->f.set_by = sum64(p, PROFILE);
    if (begun(p) && whole(p, regions)) {
        Dot dot = {sum64(p + AT_KONQUEST, KONQUEST) ^ (uint64_t)regions_sum(p, regions) << 8, 1, 0};
        take_story(r, p, regions, dot, 0);
    }
}

static int older(const unsigned char* p, const unsigned char* than) {
    for (int i = 0; i < COUNTS; i++) if (!is_balance(i) && (int32_t)(get(p, count_at(i)) - get(than, count_at(i))) < 0) return 1;
    return 0;
}

static int join(Sync* s, Record* r, const Record* o);

static void fill(const Record* r, unsigned char* p) {      /* the profile that a record stands for, but for its name */
    memcpy(p, r->f.now, PROFILE);
    for (int i = 0; i < COUNTS; i++) {
        uint32_t v = 0;
        for (int d = 0; d < DEVICES; d++) if (r->f.added[d].n) v += r->f.added[d].by[i];
        put(p, count_at(i), v);
    }
    if (r->f.story.n) memcpy(p + AT_KONQUEST, r->f.story_profile + AT_KONQUEST, KONQUEST);
}

static Dot next(const Sync* s, Record* r) {        /* a change made here */
    Dot dot = {s->device, 1, 0};
    for (int i = 0; i < DEVICES; i++) if (r->f.seen[i].n && r->f.seen[i].device == s->device) dot.n = r->f.seen[i].n + 1;
    note(r->f.seen, dot);
    return dot;
}

/* The same koins were spent on two devices. That is forgiven, or the next ones won would go into a debt nobody sees. */
static void forgive(const Sync* s, Record* r) {
    unsigned char p[PROFILE];
    fill(r, p);
    for (int i = 0; i < COUNTS; i++) if (is_balance(i) && (int32_t)get(p, count_at(i)) < 0) {
        Added* mine = added_by(r, s->device);
        if (mine) { mine->n = next(s, r).n; mine->by[i] -= get(p, count_at(i)); }
    }
}

static int seen_one(Sync* s, Record* r, const unsigned char* p, const unsigned char* regions, uint64_t now) {
    int counts = 0, settings = 0, others = 0, story;
    if (older(p, r->f.local)) return 0;       /* an old copy was put back */
    for (int i = 0; i < COUNTS; i++) counts |= get(p, count_at(i)) != get(r->f.local, count_at(i));
    for (int i = 0; i < PROFILE; i++) if (p[i] != r->f.local[i]) { int k = kind(i); settings |= k == SETTING; others |= k == OPENED || k == BEST; }
    int fits = whole(p, regions);
    uint32_t have = regions_sum(p, regions);
    story = fits && (memcmp(p + AT_KONQUEST, r->f.local + AT_KONQUEST, KONQUEST) || have != r->f.local_regions);
    if (!counts && !settings && !others && !story) return 0;

    Dot dot = next(s, r);
    Added* mine = counts ? added_by(r, s->device) : 0;
    if (mine) { mine->n = dot.n; for (int i = 0; i < COUNTS; i++) mine->by[i] += get(p, count_at(i)) - get(r->f.local, count_at(i)); }
    for (int i = 0; i < PROFILE; i++) {
        int k = kind(i);
        if (k == OPENED) r->f.now[i] |= p[i];
        if (k == SETTING && p[i] != r->f.local[i]) r->f.now[i] = p[i];
    }
    for (int i = 0; i < 2; i++) { int at = i ? AT_DROP : AT_CHAIN; put(r->f.now, at, SDL_max(get(r->f.now, at), get(p, at))); }
    if (settings) { r->f.set_at = SDL_max(now, r->f.set_at + 1); r->f.set_by = s->device; }
    if (story) take_story(r, p, regions, dot, now);
    unsigned char before[KONQUEST];
    memcpy(before, r->f.local + AT_KONQUEST, KONQUEST);
    memcpy(r->f.local, p, PROFILE);
    if (fits) r->f.local_regions = have; else memcpy(r->f.local + AT_KONQUEST, before, KONQUEST);
    return 1;
}

int sync_seen(Sync* s, const unsigned char* image, int when, uint64_t now) {
    int any = 0;
    if (when == STARTING && s->before && s->before == sum(SUM, image, SAVED)) return 0;       /* it stopped before the joined profiles were written */
    if (when == PLAYING) s->before = 0;
    Record* here[PROFILES] = {0};
    for (int i = 0; i < PROFILES; i++) {
        const unsigned char* p = image + PROFILES_AT + i * PROFILE;
        const unsigned char* regions = image + REGIONS_AT + (size_t)i * REGIONS * REGION;
        if (get(p, AT_PRESENT) == 0) continue;
        Record* r = find(s, get(p, AT_ID), p + AT_PIN);
        for (int k = 0; k < i; k++) if (r && here[k] == r) r = 0, p = 0;       /* the same one twice: leave the second alone */
        if (p == 0) continue;
        if (r == 0) {
            if ((r = add(s)) == 0) continue;
            begin(r, p, regions);
            memcpy(r->f.local, p, PROFILE); r->f.local_regions = regions_sum(p, regions);
            if (!whole(p, regions)) memset(r->f.local + AT_KONQUEST, 0, KONQUEST);
            any = 1;
        } else if (!r->f.shown) {       /* known from the others only. What is here may be older or newer, or both */
            Record* here_before = SDL_calloc(1, sizeof *here_before);
            if (here_before) {
                begin(here_before, p, regions);
                fill(r, r->f.local);
                memcpy(here_before->f.added, r->f.added, sizeof r->f.added);        /* the counts are compared below */
                any |= join(s, r, here_before);
                SDL_free(here_before);
                for (int k = 0; k < PROFILE; k++) if (kind(k) == SETTING || kind(k) == STORY) r->f.local[k] = p[k];      /* join() has settled these */
                r->f.local_regions = regions_sum(p, regions);
                for (int k = 0; k < KOINS; k++) if (get(p, AT_KOINS + 4 * k) < get(r->f.local, AT_KOINS + 4 * k) && get(p, AT_SPENT + 4 * k) <= get(r->f.local, AT_SPENT + 4 * k))
                    put(r->f.local, AT_KOINS + 4 * k, get(p, AT_KOINS + 4 * k));       /* fewer koins, but none spent: only an older copy */
                any |= seen_one(s, r, p, regions, now);
            }
        } else any |= seen_one(s, r, p, regions, now);
        r->f.shown = 1; here[i] = r;
    }
    for (int i = 0; when == PLAYING && i < s->count; i++) {
        Record* r = s->all[i];
        int found = 0;
        for (int k = 0; k < PROFILES; k++) found |= here[k] == r;
        if (r->f.shown && !found) { note_all(r->f.gone, r->f.seen); r->f.shown = 0; any = 1; }
    }
    return any;
}

/* The story that lost against a later one, as a profile of its own. Every device makes the same one of it. */
static void stand_alone(Sync* s, const Record* o) {
    Record* made = SDL_calloc(1, sizeof *made);
    if (made == 0) return;
    unsigned char p[PROFILE];
    memcpy(p, o->f.story_profile, PROFILE);
    uint32_t id = sum(sum(sum(SUM, &o->f.id, 4), &o->f.story.device, 8), &o->f.story.n, 4);
    put(p, AT_ID, id); put(p, AT_PRESENT, 1);
    begin(made, p, o->region[0]);
    Record* r = find(s, id, made->f.pin);
    if (r) join(s, r, made); else if ((r = add(s))) *r = *made;
    SDL_free(made);
}

static int join_story(Sync* s, Record* r, const Record* o) {
    int any = 0;
    if (o->f.story.n && !has(r->f.story_seen, o->f.story)) {
        int same = memcmp(r->f.story_profile + AT_KONQUEST, o->f.story_profile + AT_KONQUEST, KONQUEST) == 0 && memcmp(r->region, o->region, sizeof r->region) == 0;
        int apart = r->f.story.n && !has(o->f.story_seen, r->f.story), later;
        if (r->f.story_at != o->f.story_at) later = o->f.story_at > r->f.story_at;
        else if (r->f.story.device != o->f.story.device) later = o->f.story.device > r->f.story.device;
        else later = o->f.story.n > r->f.story.n;
        if (apart && !same) stand_alone(s, later ? r : o);
        if (!apart || later) {
            r->f.story = o->f.story; r->f.story_at = o->f.story_at; r->f.story_regions = o->f.story_regions;
            memcpy(r->f.story_profile, o->f.story_profile, PROFILE); memcpy(r->region, o->region, sizeof r->region);
        }
        any = 1;
    }
    return any | note_all(r->f.story_seen, o->f.story_seen);
}

static int join(Sync* s, Record* r, const Record* o) {
    int any = join_story(s, r, o);
    any |= note_all(r->f.seen, o->f.seen) | note_all(r->f.gone, o->f.gone);
    for (int i = 0; i < DEVICES; i++) {
        const Added* theirs = &o->f.added[i];
        Added* mine = theirs->n ? added_by(r, theirs->device) : 0;
        if (mine == 0) continue;
        if (theirs->n > mine->n) { *mine = *theirs; any = 1; }
        else if (theirs->device == 0) for (int k = 0; k < COUNTS; k++) if (theirs->by[k] > mine->by[k]) { mine->by[k] = theirs->by[k]; any = 1; }
    }
    int newer = o->f.set_at != r->f.set_at ? o->f.set_at > r->f.set_at : o->f.set_by > r->f.set_by;
    for (int i = 0; i < PROFILE; i++) {
        int k = kind(i);
        unsigned char v = k == OPENED ? r->f.now[i] | o->f.now[i] : newer && (k == SETTING || k == STORY) ? o->f.now[i] : r->f.now[i];
        if (v != r->f.now[i]) { r->f.now[i] = v; any = 1; }
    }
    for (int i = 0; i < 2; i++) { int at = i ? AT_DROP : AT_CHAIN; if (get(o->f.now, at) > get(r->f.now, at)) { put(r->f.now, at, get(o->f.now, at)); any = 1; } }
    if (newer) { r->f.set_at = o->f.set_at; r->f.set_by = o->f.set_by; any = 1; }
    return any;
}

int sync_merge(Sync* s, const void* data, size_t size) {
    Sync* theirs = sync_unpack(data, size);
    int any = 0;
    if (theirs == 0) return -1;
    for (int i = 0; i < theirs->count; i++) {
        Record *o = theirs->all[i], *r = find(s, o->f.id, o->f.pin);
        if (r) any |= join(s, r, o);
        else if ((r = add(s))) { *r = *o; any = 1; }
    }
    sync_free(theirs);
    return any;
}

/* Two profiles may have the same name, most likely one from each device. The later ones get a number. */
static void name(const Sync* s, const Record* r, unsigned char* to) {
    char plain[NAME + 1] = {0}, number[8];
    int before = 0;
    memcpy(plain, r->f.now + AT_NAME, NAME);
    for (int i = 0; i < s->count; i++) {
        const Record* o = s->all[i];
        if (o == r || dead(o) || strncmp((const char*)o->f.now + AT_NAME, plain, NAME)) continue;
        before += o->f.id != r->f.id ? o->f.id < r->f.id : memcmp(o->f.pin, r->f.pin, PIN) < 0;
    }
    if (before == 0) return;
    snprintf(number, sizeof number, " %d", before + 1);
    size_t room = NAME - 1 - strlen(number), length = strlen(plain);
    memset(to, 0, NAME);
    memcpy(to, plain, SDL_min(length, room));
    memcpy(to + SDL_min(length, room), number, strlen(number));
}

int sync_show(Sync* s, unsigned char* image) {
    uint32_t before = sum(SUM, image, SAVED);
    Record* in[PROFILES] = {0};
    for (int i = 0; i < PROFILES; i++) {
        unsigned char* p = image + PROFILES_AT + i * PROFILE;
        if (get(p, AT_PRESENT) == 0) continue;
        Record* r = find(s, get(p, AT_ID), p + AT_PIN);
        if (r == 0) continue;       /* cannot be, but then it is not ours to touch */
        int twice = 0;
        for (int k = 0; k < i; k++) twice |= in[k] == r;
        if (twice) continue;
        if (dead(r)) { memset(p, 0, PROFILE); p[0] = 1; memset(image + REGIONS_AT + (size_t)i * REGIONS * REGION, 0, REGIONS * REGION); }
        else in[i] = r;
    }
    for (int n = 0; n < s->count; n++) {
        Record* r = s->all[n];
        int at = -1, fresh = 0;
        for (int i = 0; i < PROFILES; i++) if (in[i] == r) at = i;
        if (dead(r)) { r->f.shown = 0; continue; }
        for (int i = 0; i < PROFILES && at < 0; i++) if (in[i] == 0 && get(image + PROFILES_AT + i * PROFILE, AT_PRESENT) == 0) at = i, fresh = 1;
        if (at < 0) { r->f.shown = 0; continue; }       /* all eight places are taken; it waits for one */
        in[at] = r;
        unsigned char *p = image + PROFILES_AT + at * PROFILE, *regions = image + REGIONS_AT + (size_t)at * REGIONS * REGION;
        forgive(s, r);
        fill(r, p);
        name(s, r, p + AT_NAME);
        if (fresh) memset(regions, 0, REGIONS * REGION);
        if (r->f.story.n) for (int i = 0; i < REGIONS; i++) if (r->f.story_regions >> i & 1) memcpy(regions + i * REGION, r->region[i], REGION);
        r->f.shown = 1;
        memcpy(r->f.local, p, PROFILE); r->f.local_regions = regions_sum(p, regions);
    }
    s->before = before;
    return sum(SUM, image, SAVED) != before;
}

void* sync_pack(const Sync* s, int for_others, size_t* size) {
    *size = sizeof(Head);
    for (int i = 0; i < s->count; i++) { *size += sizeof(Fixed); for (int k = 0; k < REGIONS; k++) if (s->all[i]->f.story_regions >> k & 1) *size += REGION; }
    unsigned char *data = SDL_calloc(1, *size), *p = data + sizeof(Head);
    if (data == 0) return 0;
    for (int i = 0; i < s->count; i++) {
        const Record* r = s->all[i];
        memcpy(p, &r->f, for_others ? offsetof(Fixed, shown) : sizeof(Fixed)); p += sizeof(Fixed);
        for (int k = 0; k < REGIONS; k++) if (r->f.story_regions >> k & 1) { memcpy(p, r->region[k], REGION); p += REGION; }
    }
    Head h = {.version = SYNC_VERSION, .device = s->device, .count = s->count, .fixed = sizeof(Fixed), .before = for_others ? 0 : s->before};
    memcpy(h.mark, mark, 8);
    h.sum = sum(sum(SUM, &h.device, sizeof h - offsetof(Head, device)), data + sizeof h, *size - sizeof h);
    memcpy(data, &h, sizeof h);
    return data;
}

Sync* sync_unpack(const void* data, size_t size) {
    Head h;
    const unsigned char *p = data, *end = p + size;
    if (size < sizeof h) return 0;
    memcpy(&h, p, sizeof h); p += sizeof h;
    if (memcmp(h.mark, mark, 8) || h.version != SYNC_VERSION || h.fixed != sizeof(Fixed) || h.count > MOST_RECORDS
        || h.sum != sum(sum(SUM, &h.device, sizeof h - offsetof(Head, device)), p, size - sizeof h)) return 0;
    Sync* s = sync_new(h.device);
    if (s) s->before = h.before;
    for (uint32_t i = 0; s && i < h.count; i++) {
        Record* r = (size_t)(end - p) >= sizeof(Fixed) ? add(s) : 0;
        if (r == 0) { sync_free(s); return 0; }
        memcpy(&r->f, p, sizeof(Fixed)); p += sizeof(Fixed);
        for (int k = 0; k < REGIONS; k++) if (r->f.story_regions >> k & 1) {
            if (end - p < REGION) { sync_free(s); return 0; }
            memcpy(r->region[k], p, REGION); p += REGION;
        }
    }
    return s;
}
