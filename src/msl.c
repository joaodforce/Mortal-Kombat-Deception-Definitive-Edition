/* Midway's sound library again (libmsl in the GameCube source; its rules are the same in the PS2's msl.irx): a sound is a
   short list of commands, each some time after the last: play a wave, slide the volume, go back, stop. Its levels and
   sides are worked out as the PS2 does. The waves stay in the ADPCM of the console
   they come from and are unpacked while they play.
   Everything here is the program's own and not the game's state; the audio thread runs in sound_mix(). */
#include "host_data.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msl.h"

typedef struct Wave { uint32_t rate, channels, start, size; } Wave;                 /* size: bytes of one channel */
typedef struct Sound { uint32_t first, count; } Sound;
typedef struct Command { int32_t wave, type, flags, repeat, target, passes, delay, duration; int16_t volume, pan; int32_t pitch; } Command;
enum { PLAY = 1, SLIDE = 2, MARK = 5, GO_BACK = 6, END = 7, STOP_WAVE = 8, DUCKS = 1 };
typedef struct Bank {
    struct Bank* next;
    char name[40];
    uint32_t wave_count, sound_count, command_count, id_count;
    Wave* waves; Sound* sounds; Command* commands; int16_t* ids; const uint8_t* data;
    const int16_t (*factors)[2][16];                /* the GameCube's waves: what each side is unpacked by */
} Bank;

typedef struct Levels { float volume, pan, pitch; } Levels;
typedef struct Slide { int on; double from, to; Levels a, b; } Slide;
enum { COMMANDS = 24, SOUNDS = 96, TRACKS = 3 };
typedef struct Channel { const uint8_t* data; const int16_t* factors; uint32_t at, loop; int last, before, left; int16_t block[28]; } Channel;
typedef struct Voice {
    int on, fresh, ducked, repeat, over;
    const Wave* wave;
    Channel channel[2];
    float window[2][4], fraction, left[2], right[2];                                /* the levels reached so far */
    Levels level; Slide slide;
} Voice;
typedef struct Playing {
    unsigned int handle;                            /* 0: free */
    const Bank* bank; const Command* commands;
    int count, at, track, priority, paused, dying;
    int since, stopped, hushed, loose;              /* for online play, see below: ticks, and 1 + the tick */
    double next;                                    /* when the command at `at` is due, in ms */
    int passes[COMMANDS];
    Voice voice[COMMANDS];
    Levels asked, level; Slide slide;
    int setting, lent; float share;                       /* which of the volumes in the options, and how loud it is without it */
} Playing;

static Bank* banks;
static Playing playing[SOUNDS];
static Levels everything = {1, 0, 1}, duck = {1, 0, 1};
static Slide slide_everything, slide_duck;
static unsigned int handles;
static double now;                                  /* ms of sound made so far */
static SDL_Mutex* lock;
static int say = -1;

static void enter(void) { if (lock == 0) lock = SDL_CreateMutex(); SDL_LockMutex(lock); }
static void leave(void) { SDL_UnlockMutex(lock); }

/* Online play goes back a few ticks and plays them again, on two computers whose sound cards keep their own time. What the game
   learns about its sounds must then depend on nothing but the ticks. So there is a second account of them, by ticks, in the part of
   memory that goes back (rewind.c), and the game gets its answers from there. What is heard only follows it: a sound that is asked
   for again while ticks are repeated goes on as it is, one that is not asked for again ends, and one that should not have stopped
   comes back. */
enum { COUNTED = 64, FOREVER = 0x7FFFFFFF };
typedef struct Account { unsigned int handles; int tick, paused; float all, ducks; struct { unsigned int handle; int track, priority, ends; } sound[COUNTED]; } Account;
#ifdef _WIN32
__attribute__((section(".keep"))) static Account account = {1, 0};
#else
__attribute__((section("__KEEP,__data"))) static Account account = {1, 0};
#endif
static int by_ticks;
static float all_applied, ducks_applied;

static int counted(unsigned int handle) { for (int i = 0; handle && i < COUNTED; i++) if (account.sound[i].handle == handle) return i; return -1; }
/* A sound lasts until its END command; the waves do not matter. */
static int lasts(const Command* c, int count) {
    int passes[COMMANDS] = {0}, at = 0;
    double ms = 0;
    for (int guard = 0; guard < 20000 && at < count; guard++) {
        if (c[at].type == END) return (int)(ms * 60 / 1000) + 1;
        if (c[at].type == GO_BACK) {
            if (c[at].repeat == 0 || ++passes[at] < c[at].repeat) { for (int i = at - 1; i >= 0; i--) if (c[i].type == MARK && c[i].wave == c[at].wave) { at = i; break; } }
            else passes[at] = 0;
        }
        if (++at < count) { if (c[at].delay < 0) return FOREVER; ms += c[at].delay; }
    }
    return FOREVER;
}

/* --- waves --- */
static int gc_block(Channel* c, uint32_t size) {    /* 8 bytes to 14 samples */
    const uint8_t* b = c->data + c->at;
    const int16_t* f;
    if (c->at + 8 > size) return 0;
    f = c->factors + 2 * (b[0] >> 4 & 7);
    for (int i = 0; i < 14; i++) {
        int n = b[1 + i / 2] >> (i & 1 ? 0 : 4) & 15;
        int v = ((n > 7 ? n - 16 : n) * (1 << (b[0] & 15)) * 2048 + 1024 + f[0] * c->last + f[1] * c->before) >> 11;
        v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
        c->before = c->last; c->last = v; c->block[14 + i] = (int16_t)v;
    }
    c->left = 14; c->at += 8;
    return 1;
}

static int block(Channel* c, uint32_t size) {       /* 16 bytes to 28 samples; 0 at the end */
    static const int f[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    const uint8_t* b;
    int shift, flags;
    const int* p;
    if (c->factors) return gc_block(c, size);
    if (c->at + 16 > size) return 0;
    b = c->data + c->at; flags = b[1]; shift = b[0] & 15; p = f[(b[0] >> 4) > 4 ? 0 : b[0] >> 4];
    if (flags == 7) return 0;
    if (flags & 4) c->loop = c->at;
    for (int i = 0; i < 28; i++) {
        int n = b[2 + i / 2] >> (i & 1 ? 4 : 0) & 15;
        int v = ((int)((uint32_t)n << 28) >> 16 >> shift) + ((c->last * p[0] + c->before * p[1] + 32) >> 6);
        v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
        c->before = c->last; c->last = v; c->block[i] = (int16_t)v;
    }
    c->left = 28;
    if ((flags & 3) == 3) c->at = c->loop; else if (flags & 1) c->at = size; else c->at += 16;
    return 1;
}

static void step_voice(Voice* v) {                  /* one more sample of the wave's own rate */
    for (uint32_t c = 0; c < v->wave->channels; c++) {
        Channel* ch = &v->channel[c];
        float s = 0;
        if (ch->left == 0 && !v->over && !block(ch, v->wave->size)) {
            if (v->repeat == 0 || --v->repeat > 0) { ch->at = ch->loop = 0; if (c == 0 && v->wave->channels == 2) v->channel[1].at = v->channel[1].loop = 0; }
            if (v->repeat < 0 || ch->at != 0 || !block(ch, v->wave->size)) v->over = 1;
        }
        if (ch->left) s = ch->block[28 - ch->left--] / 32768.0f;
        memmove(v->window[c], v->window[c] + 1, 3 * sizeof(float)); v->window[c][3] = s;
    }
    if (v->over) v->over++;
}

static void sides(float volume, float pan, float* left, float* right) {     /* msl.irx 0x8ff0, set to stereo and to even steps, as this game does */
    volume = SDL_clamp(volume, 0, 1); pan = SDL_clamp(pan, -2, 2);
    if (pan > 1) pan = 2 - pan; else if (pan < -1) pan = -2 - pan;          /* behind the listener: the same side in stereo */
    *left = SDL_max(volume - SDL_max(pan, 0), 0); *right = SDL_max(volume - SDL_max(-pan, 0), 0);
}

static void mix_voice(Playing* p, Voice* v, float* out, int frames, int stop) {
    Levels s = {everything.volume * p->level.volume * v->level.volume, everything.pan + p->level.pan + v->level.pan, everything.pitch * p->level.pitch * v->level.pitch};
    float left[2], right[2], step, dl[2], dr[2];
    if (v->ducked) { s.volume *= duck.volume; s.pan += duck.pan; s.pitch *= duck.pitch; }
    if (stop) s.volume = 0;
    sides(s.volume, s.pan, &left[0], &right[0]);
    if (v->wave->channels == 2) { left[1] = 0; right[1] = right[0]; right[0] = 0; }
    step = v->wave->rate * SDL_clamp(s.pitch, 0.01f, 4) / SOUND_RATE;
    for (uint32_t c = 0; c < v->wave->channels; c++) {
        if (v->fresh) { v->left[c] = left[c]; v->right[c] = right[c]; }
        dl[c] = (left[c] - v->left[c]) / frames; dr[c] = (right[c] - v->right[c]) / frames;
    }
    v->fresh = 0;
    for (int i = 0; i < frames; i++) {
        float t = v->fraction;
        for (uint32_t c = 0; c < v->wave->channels; c++) {
            const float* w = v->window[c];
            float a = w[1] + 0.5f * t * (w[2] - w[0] + t * (2 * w[0] - 5 * w[1] + 4 * w[2] - w[3] + t * (3 * (w[1] - w[2]) + w[3] - w[0])));
            v->left[c] += dl[c]; v->right[c] += dr[c];
            out[2 * i] += a * v->left[c]; out[2 * i + 1] += a * v->right[c];
        }
        for (v->fraction += step; v->fraction >= 1; v->fraction -= 1) step_voice(v);
        if (v->over > 4) { v->on = 0; return; }
    }
}

/* --- commands --- */
static Levels levels_of(const Command* c) { return (Levels){SDL_min(c->volume / 16383.0f, 1), c->pan / 8192.0f, c->pitch / 4096.0f}; }

static void slide(Slide* s, Levels* what) {
    float t;
    if (!s->on) return;
    t = s->to <= s->from + 10 ? 1 : (float)SDL_clamp((now - s->from) / (s->to - s->from), 0, 1);
    what->volume = s->a.volume + (s->b.volume - s->a.volume) * t; what->pan = s->a.pan + (s->b.pan - s->a.pan) * t; what->pitch = s->a.pitch + (s->b.pitch - s->a.pitch) * t;
    if (now >= s->to) s->on = 0;
}

static void start_wave(Playing* p, int which) {
    const Command* c = &p->commands[which];
    Voice* v = &p->voice[which];
    if (c->wave < 0 || (uint32_t)c->wave >= p->bank->wave_count) return;
    memset(v, 0, sizeof *v);
    v->on = v->fresh = 1; v->ducked = c->flags & DUCKS; v->repeat = c->repeat; v->level = levels_of(c);
    v->wave = &p->bank->waves[c->wave];
    for (int i = 0; i < 2; i++) v->channel[i].data = p->bank->data + v->wave->start + (i < (int)v->wave->channels ? i * v->wave->size : 0);
    for (int i = 0; i < 2 && p->bank->factors; i++) v->channel[i].factors = p->bank->factors[c->wave][i];
    step_voice(v); step_voice(v);
}

static void run_commands(Playing* p) {
    for (int guard = 0; guard < 200 && p->at < p->count && now >= p->next; guard++) {
        const Command* c = &p->commands[p->at];
        switch (c->type) {
        case PLAY: start_wave(p, p->at); break;
        case SLIDE: {
            Slide* s = &p->slide; Levels* what = &p->level;
            if (c->flags & 2) { s = &slide_everything; what = &everything; }
            else if (c->flags & 1) { s = &slide_duck; what = &duck; }
            else if (c->target >= 0 && c->target < p->count && p->commands[c->target].type == PLAY) { s = &p->voice[c->target].slide; what = &p->voice[c->target].level; }
            *s = (Slide){1, now, now + c->duration, *what, levels_of(c)};
            break;
        }
        case GO_BACK:
            if (c->repeat == 0 || ++p->passes[p->at] < c->repeat) {
                for (int i = p->at - 1; i >= 0; i--) if (p->commands[i].type == MARK && p->commands[i].wave == c->wave) { p->at = i; break; }
            } else p->passes[p->at] = 0;
            break;
        case STOP_WAVE: if (c->target >= 0 && c->target < p->count) p->voice[c->target].repeat = -1, p->voice[c->target].over = 5; break;
        case END: p->dying = 1; return;
        }
        if (++p->at < p->count) { int d = p->commands[p->at].delay; p->next = d < 0 ? HUGE_VAL : p->next + d; }
    }
}

enum { FILM = SOUND_RATE };
static struct { short ring[FILM * 2]; int in, out; float volume; } film;
void sound_film_start(float volume) { enter(); film.in = film.out = 0; film.volume = volume; leave(); }
void sound_film(const short* pairs, int count) {
    enter();
    for (int i = 0; i < count && film.in - film.out < FILM; i++, film.in++) { film.ring[film.in % FILM * 2] = pairs[2 * i]; film.ring[film.in % FILM * 2 + 1] = pairs[2 * i + 1]; }
    leave();
}
int sound_film_waiting(void) { enter(); int n = film.in - film.out; leave(); return n; }
int sound_film_heard(void) { enter(); int n = film.out; leave(); return n; }

void sound_mix(float* out, int frames) {
    memset(out, 0, 2 * frames * sizeof *out);
    enter();
    while (frames > 0) {
        int n = SDL_min(frames, 240);               /* 5 ms: levels move in these steps, or less so that commands are on time */
        for (Playing* p = playing; p < playing + SOUNDS; p++) if (p->handle && !p->paused && !p->stopped && p->at < p->count) {
            double wait = (p->next - now) * SOUND_RATE / 1000;
            if (wait > 0.5 && wait < n) n = SDL_max((int)(wait + 0.999), 1);
        }
        slide(&slide_everything, &everything); slide(&slide_duck, &duck);
        for (Playing* p = playing; p < playing + SOUNDS; p++) {
            if (p->handle == 0) continue;
            if (p->stopped) {
                for (int i = 0; !p->hushed && i < p->count; i++) if (p->voice[i].on) mix_voice(p, &p->voice[i], out, n, 1);
                p->hushed = 1; p->next += n * 1000.0 / SOUND_RATE; continue;
            }
            if (p->paused) { p->next += n * 1000.0 / SOUND_RATE; continue; }
            if (!p->dying) run_commands(p);
            slide(&p->slide, &p->level);
            for (int i = 0; i < p->count; i++) if (p->voice[i].on) { slide(&p->voice[i].slide, &p->voice[i].level); mix_voice(p, &p->voice[i], out, n, p->dying); }
            if (p->dying) p->handle = 0;
        }
        for (int i = 0; i < n && film.out < film.in; i++, film.out++) for (int c = 0; c < 2; c++) out[2 * i + c] += film.ring[(film.out % FILM) * 2 + c] / 32768.0f * film.volume;
        for (int i = 0; i < 2 * n; i++) {           /* rather than cut off what is too loud, bend it */
            float a = fabsf(out[i]);
            if (a > 0.8f) out[i] = copysignf(1 - 0.2f * expf((0.8f - a) / 0.2f), out[i]);
        }
        now += n * 1000.0 / SOUND_RATE;
        out += 2 * n; frames -= n;
    }
    leave();
}

int sound_playing(void) { int n = 0; enter(); for (int i = 0; i < SOUNDS; i++) n += playing[i].handle != 0; leave(); return n; }

void sound_forget(void) {
    enter();
    for (int i = 0; i < SOUNDS; i++) playing[i].dying = 1, playing[i].paused = 0;
    everything = duck = (Levels){1, 0, 1}; slide_duck.on = slide_everything.on = 0;
    memset(account.sound, 0, sizeof account.sound); account.paused = 0; account.all = account.ducks = all_applied = ducks_applied = 1;
    leave();
}

/* --- banks --- */
static Bank* load(const char* name) {
    char path[128];
    size_t size;
    uint32_t* f;
    Bank* b;
    for (b = banks; b; b = b->next) if (!strcmp(b->name, name)) return b;
    snprintf(path, sizeof path, "data/sound/%s.bank", name);
    f = SDL_LoadFile(path, &size);
    b = calloc(1, sizeof *b);
    snprintf(b->name, sizeof b->name, "%s", name);
    if (f == 0 || size < 20 || memcmp(f, "BANK", 4) && memcmp(f, "BNKG", 4)) { fprintf(stderr, "no sounds in %s\n", path); SDL_free(f); }
    else {
        b->wave_count = f[1]; b->sound_count = f[2]; b->command_count = f[3]; b->id_count = f[4];
        b->waves = (Wave*)(f + 5); b->sounds = (Sound*)(b->waves + f[1]); b->commands = (Command*)(b->sounds + f[2]);
        b->ids = (int16_t*)(b->commands + f[3]); b->data = (uint8_t*)(b->ids + ((f[4] + 1) & ~1u));
        if (((char*)f)[3] == 'G') { b->factors = (const void*)b->data; b->data += f[1] * sizeof *b->factors; }
    }
    b->next = banks; banks = b;                     /* kept for good: a rematch wants the same address again */
    return b;
}

typedef struct Response { void (*callback)(struct Response*); int status; void* result; } Response;
void mslBankLoadAsync(void* system, unsigned int flags, char* file, Response* r) {
    char name[40];
    snprintf(name, sizeof name, "%.*s", (int)strcspn(file, "."), file);
    r->result = load(name); r->status = ((Bank*)r->result)->sound_count ? 0 : 1;
    if (getenv("MKD_SOUNDS")) printf("sound bank %s%s\n", name, r->status ? " is missing" : "");
    if (r->callback) r->callback(r);
}
int mslBankLoadAsyncCancelNamed(char* file) { return 1; }
void* mslBankUnLoad(Bank* b) {
    enter();
    for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && playing[i].bank == b) playing[i].dying = 1, playing[i].paused = 0;
    leave();
    return 0;
}

/* --- what the game asks for --- */
static struct { int which; float share; } next_sound;       /* which: 1 and up, 0 for none */
void sound_of_setting(int which, float share) { next_sound.which = which + 1; next_sound.share = share; }
static void belongs(Playing* p) { p->setting = next_sound.which; p->share = next_sound.share; next_sound.which = 0; }
/* The music and the surroundings go on while their volume is set in a paused game. */
void sound_through_pause(int on) {
    enter();
    for (Playing* p = playing; p < playing + SOUNDS; p++) if (p->handle && !p->dying && (p->setting == 1 || p->setting == 2)) {
        if (on && p->paused) { p->paused = 0; p->lent = 1; }
        else if (!on && p->lent) { p->paused = 1; p->lent = 0; }
    }
    leave();
}
/* The volume in the options changed: what is playing follows, also while it fades. */
void sound_setting(int which, float volume) {
    enter();
    for (Playing* p = playing; p < playing + SOUNDS; p++) if (p->handle && p->setting == which + 1) {
        float to = SDL_clamp(p->share * volume, 0, 1), by = p->asked.volume > 0 ? to / p->asked.volume : 0;
        if (p->asked.volume > 0) { p->level.volume *= by; p->slide.a.volume *= by; p->slide.b.volume *= by; } else p->level.volume = to;
        p->asked.volume = to;
        if (say > 0) printf("playing %s now at %.2f\n", p->bank->name, p->level.volume);
    }
    leave();
}
static void stop(Playing* p) { if (by_ticks) p->stopped = account.tick + 1, p->hushed = 0; else p->dying = 1, p->paused = 0; }
static Playing* find(unsigned int handle) { for (int i = 0; handle && i < SOUNDS; i++) if (playing[i].handle == handle && !playing[i].dying && !playing[i].loose && !playing[i].stopped) return &playing[i]; return 0; }

unsigned int mslBankPlayVolPanPitch(Bank* b, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags) {
    int which = b && id >= 0 && (uint32_t)id < b->id_count ? b->ids[id] - 1 : -1;
    Playing* p = 0;
    unsigned int handle = 0;
    if (say < 0) say = getenv("MKD_SOUNDS") != 0;
    if (which < 0 || (uint32_t)which >= b->sound_count || b->sounds[which].count > COMMANDS) { if (say) printf("sound %s %d is not there\n", b ? b->name : "?", id); return 0; }
    enter();
    if (by_ticks) {
        int free = -1;
        for (int i = 0; i < COUNTED; i++) if (account.sound[i].handle && track >= 0 && account.sound[i].track == track) {
            if (account.sound[i].priority > priority) goto done;
            if ((p = find(account.sound[i].handle))) stop(p);
            account.sound[i].handle = 0;
        }
        for (int i = 0; i < COUNTED && free < 0; i++) if (account.sound[i].handle == 0) free = i;
        p = 0;
        if (free < 0) goto done;
        const Sound* s = &b->sounds[which];
        int length = lasts(b->commands + s->first, s->count);
        if (++account.handles == 0) account.handles = 1;
        handle = account.handles;
        account.sound[free].handle = handle; account.sound[free].track = track; account.sound[free].priority = priority;
        account.sound[free].ends = length == FOREVER ? FOREVER : account.tick + length;
        for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && playing[i].loose && playing[i].bank == b && playing[i].commands == b->commands + s->first && (p == 0 || abs(playing[i].since - account.tick) < abs(p->since - account.tick))) p = &playing[i];
        if (p) { p->loose = p->stopped = p->hushed = 0; p->handle = handle; p->since = account.tick; p->track = track; p->priority = priority; if (memcmp(&p->asked, &(Levels){volume, pan, pitch}, sizeof p->asked)) p->asked = p->level = (Levels){volume, pan, pitch}; goto done; }
    } else if (track >= 0) for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && !playing[i].dying && playing[i].track == track) {     /* one at a time: music */
        if (playing[i].priority > priority) goto done;
        playing[i].dying = 1; playing[i].paused = 0;
    }
    for (int i = 0; i < SOUNDS; i++) if (playing[i].handle == 0) { p = &playing[i]; break; }
    if (p) {
        memset(p, 0, sizeof *p);
        if (handle == 0) { if (++handles == 0) handles = 1; handle = handles; }
        p->handle = handle; p->since = account.tick; p->bank = b; p->commands = b->commands + b->sounds[which].first; p->count = b->sounds[which].count;
        p->track = track; p->priority = priority; p->asked = p->level = (Levels){volume, pan, pitch}; p->next = now; belongs(p);
    }
done:
    leave();
    if (say) {
        printf("sound %s %d%s: volume %.2f pan %.2f pitch %.2f", b->name, id, handle ? "" : " has no room", volume, pan, pitch);
        if (everything.volume != 1 || duck.volume != 1) printf(", all %.2f, ducked %.2f", everything.volume, duck.volume);
        puts("");
    }
    return handle;
}
void sound_not_loaded(const char* bank, int id) { if (say < 0) say = getenv("MKD_SOUNDS") != 0; if (say) printf("sound %s %d: its bank is not loaded\n", bank, id); }
unsigned int mslBankPlayVol(Bank* b, int id, int track, int priority, float volume, unsigned int flags) { return mslBankPlayVolPanPitch(b, id, track, priority, volume, 0, 1, flags); }

int mslSoundIsValid(unsigned int handle) { int is; if (by_ticks) return counted(handle) >= 0; enter(); is = find(handle) != 0; leave(); return is; }
void mslSoundStop(unsigned int handle) { Playing* p; int i; enter(); if (by_ticks && (i = counted(handle)) >= 0) account.sound[i].handle = 0; if ((p = find(handle))) stop(p); leave(); }
void mslSoundSetVol(unsigned int handle, float volume) { Playing* p; enter(); if ((p = find(handle))) p->level.volume = volume; leave(); }
void mslSoundSetPitch(unsigned int handle, float pitch) { Playing* p; enter(); if ((p = find(handle))) p->level.pitch = pitch; leave(); }
void mslSoundSetPan(unsigned int handle, float pan) { Playing* p; enter(); if ((p = find(handle))) p->level.pan = pan; leave(); }
void mslStopAll(void* system) {
    enter();
    if (by_ticks) memset(account.sound, 0, sizeof account.sound);
    for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && !playing[i].stopped && !playing[i].loose) stop(&playing[i]);
    leave();
}
static void pause_all(int on) { for (int i = 0; i < SOUNDS; i++) playing[i].paused = on && playing[i].handle && !playing[i].dying; }
void mslPauseAll(void* system) { enter(); account.paused = 1; pause_all(1); leave(); }
void mslUnPauseAll(void* system) { enter(); account.paused = 0; pause_all(0); leave(); }
void mslSetVol(void* system, float volume) { enter(); account.all = all_applied = everything.volume = volume; leave(); }
float mslGetVol(void* system) { return by_ticks ? account.all : everything.volume; }
void mslSetDuckVol(void* system, float volume) { enter(); account.ducks = ducks_applied = duck.volume = volume; leave(); }
void mslUnDuckAll(void* system) { enter(); duck = (Levels){1, 0, 1}; account.ducks = ducks_applied = 1; leave(); }

/* --- by ticks --- */
void sound_by_ticks(int on) {
    enter();
    if (on && !by_ticks) { memset(&account, 0, sizeof account); account.all = all_applied = everything.volume; account.ducks = ducks_applied = duck.volume; }
    if (on != by_ticks) for (int i = 0; i < SOUNDS; i++) playing[i].dying = 1, playing[i].paused = playing[i].stopped = 0;      /* neither account knows the other's */
    by_ticks = on;
    leave();
}
void sound_ticked(void) {           /* after each tick */
    if (!by_ticks) return;
    enter();
    account.tick++;
    for (int i = 0; i < COUNTED; i++) if (account.sound[i].handle && account.sound[i].ends != FOREVER) {
        if (account.paused) account.sound[i].ends++; else if (account.sound[i].ends <= account.tick) account.sound[i].handle = 0;
    }
    for (int i = 0; i < SOUNDS; i++) if (playing[i].stopped && playing[i].stopped + 30 < account.tick) playing[i].stopped = playing[i].paused = 0, playing[i].dying = 1;     /* it will not come back */
    leave();
}
void sound_back(void) {             /* after the memory went back */
    enter();
    for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && !playing[i].dying) {
        if (playing[i].since >= account.tick) playing[i].loose = 1;
        if (playing[i].stopped > account.tick) playing[i].stopped = playing[i].hushed = 0;
    }
    leave();
}
void sound_settled(void) {          /* once the ticks were played again */
    enter();
    for (int i = 0; i < SOUNDS; i++) if (playing[i].handle && playing[i].loose) playing[i].loose = playing[i].stopped = playing[i].paused = 0, playing[i].dying = 1;
    if (account.all != all_applied) everything.volume = all_applied = account.all;
    if (account.ducks != ducks_applied) duck.volume = ducks_applied = account.ducks;
    pause_all(account.paused);
    leave();
}
void* mslInit(void* a, void* b) { enter(); leave(); return &banks; }
int mslSetWavePath(void* system, const char* path) { return 0; }
int mslTick(void) { return 0; }
