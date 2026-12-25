/* What the two halves of Motor Kombat's race share: motor.c drives the karts, motorarms.c has the weapons, what they do and what lies about on the track. */
#ifndef MOTOROWN_H
#define MOTOROWN_H
#include "motor.h"
#include <math.h>
#include <string.h>
#include <float.h>

#define PI 3.1415927f
#define TURN 6.2831855f
#define RULE(o) (w->rules->u218[((o) - 0x218) / 4])

static inline float flat(const float* a, V3 n) { return a[2] * n.z + a[0] * n.x; }        /* seen from above */
static inline float dot3(const float* a, V3 b) { return a[1] * b.y + a[0] * b.x + a[2] * b.z; }
static inline float dist2(V3 a, V3 b) { float z = b.z - a.z, x = b.x - a.x; return z * z + x * x; }
static inline float side_of(MotorPlane p, V3 at) { return p.n.y * at.y + p.n.x * at.x + p.n.z * at.z; }
static inline float near_zero(float v) { return v > -0.0001f && v < 0.0001f ? 0 : v; }
static inline float least(float a, float b) { return a < b ? a : b; }
static inline float most(float a, float b) { return a > b ? a : b; }
static inline float toward(float v, float to, float step) { if (v < to) { v += step; return v > to ? to : v; } v -= step; return v < to ? to : v; }

static inline void say(Race* r, const Kart* k, int what, float how) {
    if (r->said_count < 64) r->said[r->said_count++] = (MotorSaid){ (uint8_t)k->index, (uint8_t)what, 0, how };
}

/* ---- Chance ---- */
static inline uint32_t dice(Race* r) { r->seed = r->seed * 1103515245u + 12345u; return r->seed >> 16 & 0xFFFF; }
static inline int chance(Race* r, float percent) { return (float)dice(r) / 65535.0f <= percent * 0.01f; }
static inline float about(Race* r, float by) { return 2 * by * (float)dice(r) / 65535.0f - by; }

/* How far along a direction the plane of a face is; and straight from a point to it. */
static inline float reach_along(const MotorFace* f, V3 at, V3 way) {
    float s = f->plane.n.y * way.y + f->plane.n.x * way.x + f->plane.n.z * way.z, h = side_of(f->plane, at);
    return s == 0 ? h - f->plane.d == 0 ? 0 : FLT_MAX : (f->plane.d - h) / s;
}
static inline float reach_to(const MotorFace* f, V3 at) { return reach_along(f, at, f->plane.n); }

static inline float wrap(float a) { if (a > PI) a -= TURN; if (a < -PI) a += TURN; return a; }

typedef struct Ground { const MotorFace* face; int surface, list, at; } Ground;

/* motor.c */
extern Ground motor_ground(const MotorTrack* t, Kart* k, int part, int next, int list, int at, V3 p);
/* How to look for a wall: afresh, or first at the one that was there a moment ago; in how many of the lists; how far beside a face still counts; and with from, only those that the way there may lead through. */
typedef struct MotorSearch { int afresh, lists; float slack; int pits; const V3* from; } MotorSearch;
extern const MotorFace* motor_wall(const MotorTrack* t, int part, int next, int* list, int* at, V3 to, float reach, MotorSearch how);
extern const MotorFace* motor_wall_near(const MotorTrack* t, Kart* k, V3 to, float reach, MotorSearch how);
extern const MotorFace* motor_last_face(const MotorTrack* t, const Kart* k);     /* the ground it last had under it, for the way back */
extern int motor_part(const MotorTrack* t, V3 p, int part), motor_gate_near(const MotorTrack* t, V3 p);
extern void motor_put(const MotorWorld* w, Kart* k, V3 at, float shadow);
extern void motor_move(const MotorWorld* w, Race* r, Kart* k, float turn), motor_settle(const MotorWorld* w, Kart* k), motor_wheels(const MotorWorld* w, Kart* k, float stick);
extern void motor_again(const MotorWorld* w, Race* r, Kart* k), motor_eye_settle(const MotorWorld* w, Race* r, Kart* k), motor_shake(Race* r, const Kart* k, int times, int every, float x);
extern float motor_steer(const MotorWorld* w, Race* r, Kart* k, int coasting, float stick);
extern void motor_leans(const MotorWorld* w, Race* r, Kart* k);
extern V3 motor_seen_at(const MotorWorld* w, Race* r, Kart* k), motor_seen_falling(const MotorKind* d, Kart* k);
/* motorland.c: what is particular to each track */
/* A step that a kart is about to make: which way, from where, where to, how far and how much it turns. */
typedef struct MotorStep { float* way; V3 from, *to; float go, turn; MotorSearch how; } MotorStep;
extern void motor_beside(const MotorWorld* w, Race* r, Kart* k, MotorStep* s);          /* before the walls count */
extern void motor_under(const MotorWorld* w, Race* r, Kart* k);                        /* once it is known on what it stands */
extern int motor_over(const MotorWorld* w, Race* r, Kart* k, int surface, float deep, float* ground);      /* over ground that is not to be driven on. Returns which of the ways of falling counts */
extern int motor_carries(const MotorWorld* w, Race* r, Kart* k);        /* what the track does with it goes on: 0 when it does nothing */
extern const MotorSpot* motor_post(const MotorWorld* w, const Race* r, int list, int i);
extern void motor_rings(const MotorWorld* w, Race* r, const Kart* k);
extern void motor_spin(const MotorWorld* w, Race* r, Kart* k);
extern const MotorLeap* motor_leap(const MotorTrack* t, int part);
extern void motor_fall_in(const MotorWorld* w, Race* r, Kart* k, float ground, int more, int told);
/* motordanger.c: what moves by itself there */
extern void motor_dangers_start(const MotorWorld* w, Race* r), motor_dangers(const MotorWorld* w, Race* r), motor_flat(const MotorWorld* w, Race* r, Kart* k);
/* motorarms.c */
extern void motor_blown(const MotorWorld* w, Race* r, Kart* k);        /* up into the air */
extern MotorShot* motor_fire(const MotorWorld* w, Race* r, Kart* k, int number);
extern void motor_boost_ends(const MotorWorld* w, Race* r, Kart* k), motor_thrown(const MotorWorld* w, Race* r, Kart* k, const Kart* by, int side), motor_tilts(const MotorWorld* w, Race* r, Kart* k);
extern int motor_suffers(const MotorWorld* w, Race* r, Kart* k);        /* what has befallen it goes on: 0 when that is none of the weapons' doing */
extern void motor_press(const MotorWorld* w, Race* r, Kart* k), motor_shots(const MotorWorld* w, Race* r), motor_pickups(const MotorWorld* w, Race* r), motor_hits(const MotorWorld* w, Race* r), motor_columns(const MotorWorld* w, Race* r), motor_koins_start(const MotorWorld* w, Race* r), motor_drift(const MotorWorld* w, Race* r);
#endif
