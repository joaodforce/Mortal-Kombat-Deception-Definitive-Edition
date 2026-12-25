/* Motor Kombat's drivers: how the figure on the kart leans into a turn, looks back at who is behind, is shaken by a bump, taunts, falls,
   and cheers or mourns at the end. When each happens and how fast it is played is the original's. Like the sounds, it only listens to the race. */
#include "math/mk_math.h"
#include "runtime/anim_api.h"
#include "runtime/anim_pdata.h"
#include "runtime/mk_obj.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void motorsound_voice(const MotorWorld* w, const Race* r, int kart, int which), motorsound_dropped(void);

enum { AT_WHEEL = 0, RIGHT, LEFT, LOOK, VICTORY = 9, LOSER = 21, TAUNT = 30, JOLT_LEFT = 40, JOLT_RIGHT, LAVA, LAVA_ON, SPIN, SPIN_ON, SPIN_END, SLAM = 52 };      /* the clips, in the disc's order */
enum { FADE = 1, LOOPS = 1, SWINGS = 2, ONCE = 3 };        /* the engine's ways to play one */
enum { VOICE_HIT = 5 };
typedef enum { DRIVES, STEERS, REACTS, CARRIED, WAITS, CHEERS, MOURNS } Mood;       /* the later ones do not give way to the earlier ones */
typedef struct Paces { float wheel, steer, steer_slow, taunt, jolt, die, look, cheer, rest, swing_high, swing_low, look_turn; } Paces;       /* as the disc has them */
typedef struct Figure { AnimPdata* a; MkObj* o; Mood mood, end; int next, chosen, stage, tilting; float waits; } Figure;
static struct { AnimScript** clip; const Paces* pace; Figure of[MOTOR_KARTS]; uint32_t seed; int over; } d;

/* left and right for the figure's sixteen bones, for what is played mirrored */
static int other_side[16] = {0, 2, 1, 3, 5, 4, 6, 8, 7, 10, 9, 13, 12, 11, 15, 14};
static MkFlippedBoneMap mirrored = {16, other_side};

static unsigned int chance(unsigned int of) { d.seed = d.seed * 1103515245u + 12345u; return (d.seed >> 16) % of; }
static void mirror(Figure* f, int on) { if (f->o) f->o->flags.bit0A_6 = on; }
static void change(Figure* f, int clip, int how, float pace, float from, Mood mood) {
    if (getenv("MKD_MOTOR") && clip) printf("driver %d: clip %d from %.0f, %.0f pictures\n", (int)(f - d.of), clip, from, anim_script_lastframe(d.clip[clip]));
    transition_to_anim_script_frame(f->a, d.clip[clip], how, 0.1f, from); f->a->step = pace; f->mood = mood;
}

void motordriver_load(AnimScript** clips, const void* paces) { memset(&d, 0, sizeof d); d.clip = clips; d.pace = paces; d.seed = 0x4D4B4442; }
void motordriver_kart(int i, MkObj* figure, AnimPdata* a) {
    d.of[i] = (Figure){a, figure}; if (figure) figure->flipped_bone_map = &mirrored;
    if (a) a->step = d.pace->wheel;
}

/* ---- what can happen to him ---- */
static void at_wheel(Figure* f) {
    if (f->mood > STEERS) return;
    if (f->a->script != d.clip[AT_WHEEL]) { mirror(f, 0); change(f, AT_WHEEL, LOOPS, d.pace->wheel, 0, DRIVES); }
    f->mood = DRIVES; f->a->step = d.pace->wheel;
}
static void leans(Figure* f, int clip) {
    if (f->mood > STEERS) return;
    if (f->a->script != d.clip[clip]) change(f, clip, SWINGS, d.pace->steer, 0, STEERS);
    f->mood = STEERS;
}
static void looks_back(Figure* f, float side) {
    if (f->mood > STEERS) return;
    float turned = d.pace->look_turn, end = anim_script_lastframe(d.clip[LOOK]);
    change(f, LOOK, ONCE, d.pace->look, side < 0 ? 0 : turned, REACTS); f->a->high_frame = side < 0 ? turned : end;
}
static void taunts(const MotorWorld* w, const Race* r, int i, int which) {
    Figure* f = &d.of[i]; if (f->a == 0 || f->mood > STEERS) return;
    change(f, TAUNT + which, ONCE, d.pace->taunt, 0, REACTS); motorsound_voice(w, r, i, -1);
}
/* Hit from one side: either it shakes him, or he shows what he thinks of it. */
static void hit(const MotorWorld* w, const Race* r, int i, int jolt, float side, float ahead) {
    Figure* f = &d.of[i]; if (f->a == 0 || r->kart[i].does == DOES_SLIDE || f->mood > STEERS) return;
    if (chance(2) == 0) { taunts(w, r, i, side < 0 ? ahead <= 0 ? 4 : 3 : ahead <= 0 ? 5 : 2); return; }
    change(f, jolt, ONCE, d.pace->jolt, 0, REACTS); motorsound_voice(w, r, i, VOICE_HIT + (int)chance(2));
}
static void carried(Figure* f, int clip, int next, float pace) { change(f, clip, ONCE, pace, 0, CARRIED); f->next = next; }

static void hears(const MotorWorld* w, const Race* r, const MotorSaid* m) {
    int i = m->kart, k = m->other & 15; Figure* f = &d.of[i]; if (f->a == 0) return;
    switch (m->what) {
    case SAY_WALL: change(f, SPIN_END, ONCE, d.pace->look, 0, REACTS); break;
    case SAY_PUSHED: carried(f, SPIN, SPIN_ON, d.pace->jolt); mirror(f, m->how != 0); break;
    case SAY_SCREAM: change(f, SLAM, ONCE, d.pace->jolt, 0, DRIVES); break;
    case SAY_LAVA: if (m->how == 1) carried(f, LAVA, LAVA_ON, d.pace->die); break;
    case SAY_AGAIN: f->mood = f->mood > CARRIED ? f->mood : DRIVES; at_wheel(f); break;
    case SAY_BESIDE: {
        int left = m->other & 0x80; float side = left ? -1 : 1;
        if (m->other & 0x40) { hit(w, r, i, left ? JOLT_RIGHT : JOLT_LEFT, side, m->how); hit(w, r, k, left ? JOLT_LEFT : JOLT_RIGHT, -side, -m->how); }
        else if (chance(4) == 0) { int faster = r->kart[i].speed > r->kart[k].speed; if (d.of[faster ? i : k].a) taunts(w, r, faster ? i : k, left ? !faster : faster); }
        break; }
    }
}

/* What he is doing goes on. */
static void goes_on(Figure* f) {
    AnimPdata* a = f->a; const Paces* p = d.pace;
    switch (f->mood) {
    case STEERS:        /* he leans in and then sways a little */
        if (a->step > 0 ? a->frame >= p->swing_high : a->frame <= p->swing_low) a->step = a->step > 0 ? -p->steer : p->steer;
        break;
    case REACTS: if (a->frame > a->high_frame - 10) { mirror(f, 0); change(f, AT_WHEEL, LOOPS, p->wheel, 0, DRIVES); } break;
    case CARRIED: if (a->frame > a->high_frame - 10) change(f, f->next, LOOPS, a->step, 0, DRIVES); break;
    case WAITS:
        if (f->waits > 0 && (a->frame <= a->high_frame || --f->waits > 0)) break;
        f->stage = 0; f->chosen = (f->end == CHEERS ? VICTORY : LOSER) + 3 * (int)chance(f->end == CHEERS ? 4 : 2);
        change(f, f->chosen, ONCE, p->cheer, 0, f->end); break;
    case CHEERS: case MOURNS:
        if (a->frame <= a->high_frame - 1) break;
        if (f->stage++ == 0) { set_anim_script(a, d.clip[f->chosen + 1], ONCE); a->step = p->cheer; break; }
        change(f, AT_WHEEL, LOOPS, p->rest, 0, WAITS); f->waits = 1; break;
    default: break;
    }
}

/* After every step of the race. */
void motordriver_step(const MotorWorld* w, const Race* r) {
    for (int i = 0; i < r->said_count; i++) hears(w, r, &r->said[i]);
    for (int i = 0; i < r->count; i++) {
        const Kart* k = &r->kart[i]; Figure* f = &d.of[i]; if (f->a == 0) continue;
        if (f->tilting && !k->tilting) { change(f, SPIN_END, ONCE, d.pace->look, 0, REACTS); if (k->here) motorsound_dropped(); }      /* back on its wheels */
        f->tilting = k->tilting;
        if (k->does == DOES_DRIVE ? !k->pushed : k->does == DOES_SLIDE && !k->spin_b) {
            float stick = k->does == DOES_DRIVE ? k->stick : r->pad[i].steer; if (stick > 0.5f) leans(f, RIGHT); else if (stick < -0.5f) leans(f, LEFT); else at_wheel(f);
        }
        if (k->does == DOES_DRIVE && !k->pushed && !k->shielded && f->mood <= STEERS) for (int j = 0; j < r->count; j++) {       /* somebody faster comes up behind */
            const Kart* o = &r->kart[j]; if (j == i || !(o->speed > k->speed) || o->does || o->shielded) continue;
            float x = o->car.pos.x - k->car.pos.x, z = o->car.pos.z - k->car.pos.z;
            if (x * x + z * z > w->rules->near || k->car.ahead[0] * x + k->car.ahead[2] * z >= 0 || chance(10)) continue;
            looks_back(f, k->car.right[0] * x + k->car.right[2] * z); break;
        }
        goes_on(f);
    }
    if (r->over && !d.over) {       /* only a player who has won has something to cheer */
        d.over = 1; int won = -1; for (int v = 0; v < r->views; v++) if (r->eye[v].kart == r->winner) won = r->winner;
        for (int i = 0; i < r->count; i++) if (d.of[i].a) { d.of[i].mood = WAITS; d.of[i].waits = 0; d.of[i].end = i == won ? CHEERS : MOURNS; }
    }
}
