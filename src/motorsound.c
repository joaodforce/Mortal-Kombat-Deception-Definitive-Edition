/* Motor Kombat's sounds: the engine that follows the kart's revs, the tyres on the road and along a wall, what the drivers shout, the
   signs and the music. The sounds and how loud each is come from the disc (tools/armageddon.py); which one is heard when is the original
   program's. They only listen to the race, so a race that is played again after a correction online stays the same without them. */
#include "game/settings.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Response { void (*callback)(void*); int status; void* result; } Response;
extern void mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
extern int mslSoundIsValid(unsigned int handle);
extern void mslSoundStop(unsigned int handle), mslSoundSetVol(unsigned int handle, float volume), mslSoundSetPitch(unsigned int handle, float pitch), sound_of_setting(int which, float share);
extern void* arena_block(const char* name, int* size);

enum { HOVERS = 2 };                /* of a kind's flags: no tyres */
enum { START_DRY = 0xF92427, START = 0xF92428, HOVER_START = 0xF92417, HOVER_SKID = 0xF92418, BUMP = 0xF92419, CRASH = 0xF9241E, SKID = 0xF92429, SLIDE = 0xF9243A, COUNT = 0xF92431, GO = 0xF92432,
       FIRST = 0xF9243B, AHEAD = 0xF9243C, RAM = 0xF9243E, RACE_OVER = 0xF9243F, LAST_LAP = 0x800AB, SPLASH = 0xFF2485, RUMBLE = 0xFF2486, LAVA_WARNS = 0xFF2487, LAVA_STANDS = 0xFF2488, LAVA_ERUPTS = 0xFF2489,
       KOINS = 0x2510, READY = 0xF92436, BOOST = 0xF92439, BOOST_HOVER = 0xFA2456, FANS_TURN = 0xFA2473, GOO_LANDS = 0xFA246F, GOO_WALL = 0xFA2470, BOMB_LANDS = 0xFA2475, SPEAR_BACK = 0xFA2469, SPEAR_HITS = 0xFA2468, SPEAR_DRAGS = 0xFA2466,
       FROZEN = 0xFA2453, STRUCK = 0xFA2472, SHOCKED = 0xFA246C, THROWN_UP_ON = 0xFA245F, TUMBLES = 0xF9241A, TUMBLES_ON = 0xF9241D, FATALITY = 0x80017 };
enum { VOICE_LUNGE = 0, VOICE_HIT = 5, VOICE_FALLS = 7, VOICE_DIES = 10, VOICE_SHOCK = 12 };      /* counted from the driver's first */
/* One of several, by chance. */
static const int scratches[] = {0xF92419, 0xF9241A}, knocks[] = {0xF9241B, 0xF9241C, 0xF9241D}, nudges[] = {0xF9241F, 0xF92420, 0xF92421}, landings[] = {0xF9242E, 0xF9242F}, hard_landings[] = {0xF9242B, 0xF9242C, 0xF9242D},
    bones[] = {0xF92449, 0xF9244A, 0xF9244B}, bubbles[] = {0xF9244C, 0xF9244D}, pieces[] = {0xF92444, 0xF92445, 0xF92446, 0xF92447}, thunder[] = {0xFF248A, 0xFF248B, 0xFF248C, 0xFF248D};
#define ANY(list) (list)[chance(sizeof(list) / sizeof *(list))]

typedef struct Row { int32_t id, bank, number; float volume; uint32_t setting; } Row;
typedef struct Loop { unsigned int handle; int id; } Loop;
static struct {
    const Row* row; int rows; const int32_t* noises; int roads; const int32_t* tunes;       /* the race's, its last lap's, the winner's, the loser's */
    void* bank[2];
    struct { Loop engine, road, skid, wall; unsigned int voice; uint32_t first_again, ahead_again; int place; } view[MOTOR_VIEWS];
    Loop rumble, warns, stands; uint32_t next_thunder, seed; int over;
    struct { uint32_t at; int id; float volume; } later[8]; unsigned int fans[MOTOR_KARTS]; int hums;
} s;

static unsigned int chance(unsigned int of) { s.seed = s.seed * 1103515245u + 12345u; return (s.seed >> 16) % of; }        /* not the race's own dice */
static float within(float v, float low, float high) { return v < low ? low : v > high ? high : v; }
static const Row* row_of(int id) { for (int i = 0; i < s.rows; i++) if (s.row[i].id == id) return &s.row[i]; return 0; }
static unsigned int play(int id, float volume, float pitch) {
    const Row* w = row_of(id);
    if (w == 0 || s.bank[w->bank] == 0) { if (id > 0) fprintf(stderr, "motor: no sound %x\n", id); return 0; }
    volume = within(volume, 0, 1) * w->volume; int music = w->setting == 0;
    sound_of_setting((int)w->setting, volume);
    return mslBankPlayVolPanPitch(s.bank[w->bank], w->number, music ? 0 : -1, 0x40, volume * game_settings.volume[w->setting], 0, within(pitch, 0.5f, 3), 0);
}
static unsigned int say(int id) { return play(id, 1, 1); }
static void quiet(Loop* l) { if (l->handle) mslSoundStop(l->handle); l->handle = 0; l->id = -1; }
static void keep(Loop* l, int id, float volume, float pitch) {      /* it sounds on, as loud as this */
    if (l->id != id) quiet(l);
    if (id <= 0) return;
    if (l->handle == 0 || !mslSoundIsValid(l->handle)) { l->handle = play(id, volume, pitch); l->id = id; return; }
    const Row* w = row_of(id);
    mslSoundSetVol(l->handle, within(volume, 0, 1) * w->volume * game_settings.volume[w->setting]); mslSoundSetPitch(l->handle, within(pitch, 0.5f, 3));
}

static void bank_here(void* r) {}
void motorsound_load(const char* track) {
    static Response response; char file[32]; int size = 0;
    memset(&s, 0, sizeof s); s.seed = 0x4D4B4441;
    s.row = arena_block("MOTOR_SOUNDS", &size); s.rows = s.row ? size / (int)sizeof(Row) : 0;
    s.tunes = arena_block("MOTOR_TUNES", &size); s.noises = arena_block("MOTOR_NOISES", &size);
    for (int i = 0; s.noises && i * 12 < size && s.noises[i * 3] != -1; i++) s.roads++;
    response.callback = bank_here;
    for (int i = 0; i < 2; i++) { snprintf(file, sizeof file, i ? "motor_%s.msb" : "motor.msb", track); mslBankLoadAsync(0, 0, file, &response); s.bank[i] = response.result; }
}
void motorsound_tune(int which) { if (s.tunes) say(s.tunes[which]); }
void motorsound_sign(int which) { if (which >= 1 && which <= 3) say(COUNT); else if (which == 4) say(GO); else if (which >= 7 && which <= 13) say(FIRST); }

static int view_of(const Race* r, int kart) { for (int v = 0; v < r->views; v++) if (r->eye[v].kart == kart) return v; return -1; }
/* A driver has one voice: what he shouts next cuts off what he was shouting. which: -1 for nothing more. Only the players' are heard. */
void motorsound_voice(const MotorWorld* w, const Race* r, int kart, int which) {
    int v = view_of(r, kart); if (v < 0 || !r->kart[kart].here) return;
    if (s.view[v].voice) mslSoundStop(s.view[v].voice);
    s.view[v].voice = which < 0 ? 0 : say(w->kinds[kart]->voice + which);
}

static int surface_row(const Kart* k, int column) { return k->surface >= 1 && k->surface <= s.roads ? s.noises[(k->surface - 1) * 3 + column] : -1; }
void motorsound_dropped(void) { say(ANY(landings)); }
void motorsound_piece(void) { if (chance(3) == 1) say(ANY(pieces)); }
static void afterwards(uint32_t at, int id, float volume) { for (int i = 0; i < 8; i++) if (s.later[i].id == 0) { s.later[i].at = at; s.later[i].id = id; s.later[i].volume = volume; return; } }
/* A weapon fired: as loud as it is near. What a hit sounds like is for whoever is hit, and for some also for who fired. */
static void fired(const MotorWorld* w, const Race* r, const MotorSaid* m, int v) {
    const MotorWeapon* g = &w->weapons[m->other];
    if (g->sound > 0 && m->how > 0) { if (m->other == WEAPON_VOMIT) afterwards(r->tick + (uint32_t)w->rules->u218[(0x244 - 0x218) / 4], g->sound, m->how); else play(g->sound, m->how, 1); }
    if (v < 0) return;
    if (m->other == WEAPON_BOOST || m->other == WEAPON_SHADOWS) say(w->kinds[m->kart]->flags & HOVERS ? BOOST_HOVER : BOOST);
    if (m->other == WEAPON_LEAP) motorsound_voice(w, r, m->kart, VOICE_LUNGE + (int)chance(2));
    if (m->other == WEAPON_FANS) s.fans[m->kart] = say(FANS_TURN);
}
static void struck(const MotorWorld* w, const Race* r, const MotorSaid* m, int v) {
    if (m->other == 0xFF) { if (v >= 0) motorsound_voice(w, r, m->kart, VOICE_DIES + (int)chance(2)); return; }
    int does = w->weapons[(int)m->how].does; if (v < 0 && view_of(r, m->other) < 0) return;
    if (does == HIT_ICE) say(FROZEN);
    else if (does == HIT_BLADE) say(STRUCK);
    else if (does == HIT_SPEAR) { say(SPEAR_HITS); afterwards(r->tick + 30, SPEAR_DRAGS, 1); }
    else if (v < 0) return;
    else if (does == HIT_VOMIT) say(THROWN_UP_ON);
    else if (does == HIT_SHOCK) { motorsound_voice(w, r, m->kart, VOICE_SHOCK); say(SHOCKED); }
}
static void hear(const MotorWorld* w, const Race* r, const MotorSaid* m) {
    const Kart* k = &r->kart[m->kart]; int v = view_of(r, m->kart), hover = w->kinds[m->kart]->flags & HOVERS;
    if (m->what == SAY_LAST_LAP) { motorsound_tune(1); return; }
    if (m->what == SAY_KNOCK) { say(m->how < -0.666f ? ANY(knocks) : m->how < -0.333f ? ANY(scratches) : ANY(nudges)); return; }       /* told only when a player is one of the two */
    if (m->what == SAY_RAM && m->how == 0) { say(RAM); return; }
    if (m->what == SAY_FIRE) { fired(w, r, m, v); return; }
    if (m->what == SAY_HIT) { struck(w, r, m, v); return; }
    if (m->what == SAY_BOUNCE && m->how > 0) { play(m->other == WEAPON_GOO ? GOO_LANDS : BOMB_LANDS, m->how, 1); return; }
    if (v < 0) return;
    switch (m->what) {
    case SAY_CRASH: say(CRASH); break;
    case SAY_BUMP: say(BUMP); break;
    case SAY_SCRAPE: say(ANY(scratches)); break;
    case SAY_RAM: motorsound_voice(w, r, m->kart, VOICE_LUNGE + (int)chance(2)); break;
    case SAY_LAND: say(ANY(landings)); break;
    case SAY_LAND_HARD: say(ANY(hard_landings)); break;
    case SAY_START: say(hover ? HOVER_START : surface_row(k, 1) == SKID ? START_DRY : START); break;
    case SAY_SCREAM: motorsound_voice(w, r, m->kart, VOICE_FALLS); break;
    case SAY_LAVA:
        if (m->how == 1) { motorsound_voice(w, r, m->kart, VOICE_DIES + (int)chance(2)); say(SPLASH); }
        else if (m->how == 2) { say(ANY(bones)); say(ANY(bubbles)); afterwards(r->tick + 40, FATALITY, 1); }
        break;
    case SAY_BURST: say(ANY(bones)); say(ANY(bubbles)); afterwards(r->tick + 40, FATALITY, 1); break;
    case SAY_LANDS: say(m->how == 1 ? TUMBLES : TUMBLES_ON); break;
    case SAY_PICK: if (m->other == 1) say(READY); else if (m->other == 2) say(KOINS); break;
    case SAY_BOUNCE: if (m->other == WEAPON_GOO) say(GOO_WALL); break;
    case SAY_RETURNS: say(SPEAR_BACK); break;
    case SAY_ENDS: if (m->other == WEAPON_FANS && s.fans[m->kart]) { mslSoundStop(s.fans[m->kart]); s.fans[m->kart] = 0; } break;
    case SAY_LAP: if (k->here && k->lap == r->laps - 1) say(LAST_LAP); break;
    }
}

static void follow(const MotorWorld* w, const Race* r, int v) {
    const Kart* k = &r->kart[r->eye[v].kart]; const MotorKind* d = w->kinds[r->eye[v].kart]; int hover = d->flags & HOVERS, does = k->does;
    if (does == DOES_FALL || does == DOES_SINK || does == DOES_WADE) keep(&s.view[v].engine, d->engine_sound, 0.2f, w->rules->rev_idle);
    else if (does == DOES_SHOCK || does == DOES_BURN || does == DOES_TUMBLE) keep(&s.view[v].engine, d->engine_sound, 0.2f, k->rev);
    else if (does == DOES_FENCE || does == DOES_SPLAT) keep(&s.view[v].engine, d->engine_sound, 0.2f, w->rules->rev_idle);
    else keep(&s.view[v].engine, d->engine_sound, k->loud, k->rev);
    if (!k->here) { quiet(&s.view[v].road); quiet(&s.view[v].skid); quiet(&s.view[v].wall); return; }
    if (!hover && does != DOES_FALL && does != DOES_SINK && k->rolling > 0) keep(&s.view[v].road, surface_row(k, 0), k->rolling, 1); else if (k->air <= 0 || does) quiet(&s.view[v].road);
    int on = surface_row(k, 1);
    if (does == DOES_SLIDE) keep(&s.view[v].skid, hover ? HOVER_SKID : SKID, 1, 1);
    else if (does >= DOES_WADE) quiet(&s.view[v].skid);
    else if (k->squeal > 0 && k->air <= 0) keep(&s.view[v].skid, hover ? HOVER_SKID : k->sliding ? SLIDE : on, k->squeal, 1);
    else if (k->squeal > 0 && s.view[v].skid.handle) keep(&s.view[v].skid, s.view[v].skid.id, k->squeal, 1);
    else quiet(&s.view[v].skid);
    if (k->scrape > 0 && k->wall_list >= 0 && s.noises) keep(&s.view[v].wall, s.noises[(s.roads + 1 + k->wall_list) * 3], k->scrape, 1); else quiet(&s.view[v].wall);
}

/* After every step of the race. */
void motorsound_step(const MotorWorld* w, const Race* r) {
    if (s.rows == 0) return;
    for (int i = 0; i < r->said_count; i++) hear(w, r, &r->said[i]);
    for (int i = 0; i < 8; i++) if (s.later[i].id && s.later[i].at <= r->tick) { play(s.later[i].id, s.later[i].volume, 1); s.later[i].id = 0; }
    for (int v = 0; v < r->views; v++) {
        const Kart* k = &r->kart[r->eye[v].kart];
        follow(w, r, v);
        if (r->going && !r->over && k->place < s.view[v].place) {
            if (k->place == 0 && r->tick >= s.view[v].first_again) { say(FIRST); s.view[v].first_again = r->tick + 600; }
            else if (r->tick >= s.view[v].ahead_again) { say(AHEAD); s.view[v].ahead_again = r->tick + 120; }
        }
        s.view[v].place = k->place;
    }
    if (r->over && s.over++ == 0) { say(RACE_OVER); motorsound_tune(view_of(r, r->winner) >= 0 ? 2 : 3); }
    if (s.over == 121) say(w->kinds[r->winner]->name_sound);      /* the announcer calls the winner */
    if (w->track->id == TRACK_VOLCANO) {        /* the mountain rumbles behind the caves, and thunder far away */
        float loud = 0;
        for (int v = 0; v < r->views; v++) {
            const Kart* k = &r->kart[r->eye[v].kart]; float x = k->driver.pos.x;
            if (k->driver.pos.z < 210) continue;
            float here = k->part_next == 3 ? 1 : within(1 - (x < -290 ? -290 - x : x + 35) / 100, 0.1f, 1); if (here > loud) loud = here;
        }
        const MotorLava* l = w->track->lava; float warns = 0, stands = 0;
        for (int i = 0; l && i < MOTOR_COLUMNS; i++) {      /* a column hisses until it is up, and roars until it is gone */
            const MotorColumn* c = &r->column[i]; if (c->spot < 0) continue;
            float here = 0; for (int v = 0; v < r->views; v++) { V3 p = r->kart[r->eye[v].kart].driver.pos, at = w->track->spot[c->spot].at; float x = p.x - at.x, z = p.z - at.z, d = x * x + z * z;
                if (d <= l->u_cc) here = fmaxf(here, within(1 - d / l->u_cc + l->u_d0, l->loud[13], l->loud[12])); }
            if (c->timer < l->rises) warns = fmaxf(warns, here);
            if (c->timer >= l->warns && c->timer < l->sinks) stands = fmaxf(stands, here);
            for (int j = 0; j < r->said_count; j++) if (r->said[j].what == SAY_ERUPTS && r->said[j].other == i && here > 0) play(LAVA_ERUPTS, here, 1);
        }
        if (s.hums-- <= 0) { s.hums = l ? l->hums_every : 0; keep(&s.rumble, RUMBLE, loud, 1); keep(&s.warns, LAVA_WARNS, warns, 1); keep(&s.stands, LAVA_STANDS, stands, 1); }
        if (s.next_thunder < r->tick) { s.next_thunder = r->tick + 120 + chance(300); play(ANY(thunder), 0.5f + (float)chance(1000) / 2000, 1); }
    }
}
