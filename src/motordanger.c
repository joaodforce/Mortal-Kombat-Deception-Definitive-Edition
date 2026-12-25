/* What moves by itself on Motor Kombat's tracks and is in the way: the heavy things that pound the jungle's passage, the stone that rolls through the desert's, the brewery's floor that carries, and the icicles that the gong shakes loose. */
#include "motorown.h"
#define OWN(o) (w->track->own[(o) / 4])

static float up_to(Race* r, float most_of) { return most_of * (float)dice(r) / 65535.0f; }
static int one_of(Race* r, int n) { return (int)(dice(r) * (uint32_t)n >> 16); }
static uint32_t in(const Race* r, float ticks) { return r->tick + (uint32_t)(int)ticks; }
static void tell(Race* r, int what, int which, float how) { if (r->said_count < 64) r->said[r->said_count++] = (MotorSaid){ 0, (uint8_t)what, (uint8_t)which, how }; }
static void killed(Race* r, const Kart* k) { if (r->said_count < 64) r->said[r->said_count++] = (MotorSaid){ (uint8_t)k->index, SAY_HIT, 0xFF, 0 }; }

/* ---- As flat as the road ---- */
static void flatten(const MotorWorld* w, Race* r, Kart* k) {
    k->flattened = 1; motor_boost_ends(w, r, k); k->does = DOES_FLAT; k->does_until = in(r, w->rules->u15C); k->speed = 0; k->squeal = 0;
    if (w->track->id == TRACK_DESERT) { k->driver.pos.x += 3; k->driver.pos.y = 0.1f + k->shadow_pos.y; k->driver.size = (V3){ 2, 2, 2 }; }      /* he lies beside it */
    motor_shake(r, k, 3, 3, 0.02f); say(r, k, SAY_FLAT, 1); killed(r, k);
}
static void lower(float* y, float to) { if (!(*y <= to)) *y = most(*y - 0.1f, to); }
static MotorEye* eye_of(Race* r, const Kart* k) { for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) return &r->eye[i]; return 0; }
void motor_flat(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does_until < r->tick) { motor_settle(w, k); motor_again(w, r, k); return; }
    if (!(k->car.size.y <= 0.1f)) k->car.size.y -= 0.1f;
    if (!(k->driver.size.y <= 0.5f)) k->driver.size.y -= 0.5f;
    float to = 0.2f + k->body.ground; lower(&k->body.pos.y, to); lower(&k->car.pos.y, to); lower(&k->driver.pos.y, to);
    MotorEye* e = eye_of(r, k); if (!e) return;
    if (w->track->id == TRACK_JUNGLE) { if (e->pos.z > -288.9f && e->pos.z < -255.7f) { e->own[2] = most(e->own[2] - 0.8f, -11); e->own[1] = least(e->own[1] + 0.1f, 3.2f); } }
    else if (w->track->id == TRACK_DESERT) { e->own[0] = most(e->own[0] - 0.8f, -10); e->own[1] = least(e->own[1] + 0.318f, 6.2f); e->own[4] = least(e->own[4] + 0.125f, PI / 2); e->own[3] = least(e->own[3] + 0.011f, 0.349f); }
}

/* ---- The jungle: four heavy things go up and down, now over this, now over that spot ---- */
enum { UP, SHAKES, DROPS, POUNDS, LIES, RISES, IS_UP };
static float floor_of(const MotorWorld* w) { return w->track->post[POSTS_HEAVY][0].at.y; }
static float top_of(const MotorWorld* w) { return OWN(0x18) + floor_of(w); }
static void under_heavy(const MotorWorld* w, Race* r, Kart* k) {
    for (int i = 0; i < MOTOR_HEAVY; i++) {
        MotorHeavy* h = &r->heavy[i]; if (h->state == UP) continue;
        float far = dist2(k->body.pos, w->track->post[POSTS_HEAVY][h->spot].at);
        if (h->state == LIES && far < OWN(0x28)) { k->blocked = 1; return; }
        if (h->state < DROPS || !(far <= OWN(0x28))) continue;
        if (h->high < floor_of(w) + OWN(0x40)) { k->blocked = 1; return; }
        if (h->state != DROPS) continue;
        if (k->fans) k->blocked = 1; else flatten(w, r, k);
        return;
    }
}
static void heavy(const MotorWorld* w, Race* r) {
    float top = top_of(w), low = floor_of(w); int spots = w->track->posts[POSTS_HEAVY];
    for (int i = 0; i < r->count; i++) { Kart* k = &r->kart[i]; k->blocked = 0; if (!k->does && !k->shielded && !r->over) under_heavy(w, r, k); }
    for (int i = 0; i < MOTOR_HEAVY; i++) {
        MotorHeavy* h = &r->heavy[i];
        switch (h->state) {
        case UP:
            h->wait += 1; if (h->wait < 0 || r->over) break;
            h->wait = -60 * OWN(0x48); h->spot = r->next_heavy; h->high = top; h->state = SHAKES; tell(r, SAY_WARNS, i, 0);
            int step; memcpy(&step, &OWN(0x50), 4); r->next_heavy += step; if (r->next_heavy >= spots) r->next_heavy -= spots;
            break;
        case SHAKES: h->wait += 1; if (!(h->wait < 0)) h->state = DROPS; h->high -= OWN(0x30); break;
        case DROPS: h->high -= OWN(0x34); if (h->high < low) { h->high = low; h->state = POUNDS; } break;
        case POUNDS: h->state = LIES; h->until = in(r, OWN(0x3C)); tell(r, SAY_POUNDS, i, 0); break;
        case LIES: if (h->until < r->tick) h->state = RISES; break;
        case RISES: h->high += OWN(0x38); if (!(h->high <= top)) { h->high = top; h->state = IS_UP; } break;
        default: h->wait = -up_to(r, 60 * OWN(0x4C)); h->state = UP; h->high = top; break;
        }
    }
}

/* ---- The desert: a round stone comes down one of three ways ---- */
enum { RESTS = -1, ROLLS, TUMBLES, ROLLS_ON, IS_GONE };
static int runs_into(const MotorWorld* w, Race* r, Kart* k, V3 at) {      /* 1: it is under it */
    float x = k->body.pos.x, z = k->body.pos.z, wide = OWN(0x20), half = OWN(0x18);
    if (x < at.x - half || !(x <= at.x + half) || k->shielded || k->does == DOES_FLAT || z < at.z - wide || !(z <= at.z + wide) || !(k->body.pos.y <= at.y + OWN(0x14))) return 0;
    int with_it = -k->body.ahead[0] < 0, back = k->speed < 0;
    if (with_it == back) return !(x < at.x);
    if (!(x <= at.x)) return 1;
    int slow = with_it ? k->speed < 0.4f : k->speed < -0.4f; k->speed = 0; k->body.pos.x = at.x - half; k->rev = least(k->rev, w->rules->rev_idle);
    if (k->here && slow && r->tick >= k->no_bump_until) { say(r, k, SAY_BUMP, 0); k->no_bump_until = r->tick + 55; }
    return 0;
}
static void roller(const MotorWorld* w, Race* r) {
    MotorRoller* s = &r->roller; const MotorSpot* way = &w->track->post[POSTS_ROLLER][s->path * 5]; int near = 0, was = s->state;
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; int part = k->part_next; near += part == 7 || part == 8 || part == 9 || part == 4 && k->flies;
        if (part == 8 && k->flies && !s->wanted && !(k->body.pos.z < way->at.z - OWN(0x20)) && k->body.pos.z <= way->at.z + OWN(0x20)) { s->wanted = 1; tell(r, SAY_WARNS, 0, 0); }
    }
    s->turned -= s->turns;
    int again = 0;
    switch (was) {
    case RESTS:
        s->at = way->at;
        if (s->wanted) { if (!r->over) { s->state = ROLLS; s->turns = OWN(0); s->speed = OWN(0xC) + OWN(0); } }
        else again = s->until < r->tick;
        break;
    case ROLLS:
        s->at.x += s->speed * OWN(8);
        if (s->at.x <= way[1].at.x) s->at.y = way[1].at.y + (way[1].at.x - s->at.x) * ((way->at.y - way[1].at.y) / (way[1].at.x - way->at.x)); else s->state = TUMBLES;
        break;
    case TUMBLES: s->at.x += s->speed; s->at.y -= OWN(0x10); if (s->at.y < way[2].at.y) { s->at.y = way[2].at.y; s->state = ROLLS_ON; tell(r, SAY_POUNDS, 0, 0); } break;
    case ROLLS_ON: s->at.x += s->speed; if (!(s->at.x <= way[3].at.x)) s->state = IS_GONE; break;
    default: s->at.x += s->speed; s->at.y -= OWN(0x10); again = s->at.y < way[4].at.y && (!near || r->tick >= s->until); break;
    }
    if (again) { s->until = in(r, OWN(0x1C)); s->at.y = way[was == RESTS ? 0 : 4].at.y; s->state = RESTS; s->path = one_of(r, 3); s->wanted = 0; }
    if (was == ROLLS_ON && !r->over) for (int i = 0; i < r->count; i++) if (runs_into(w, r, &r->kart[i], s->at)) flatten(w, r, &r->kart[i]);
}

/* ---- The brewery: two strips of the floor carry a kart along ---- */
static void carries(const MotorWorld* w, Race* r) {
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; k->blocked = 0; if (k->does || k->shielded || r->over || k->part_next != 7) continue;
        float x = k->body.pos.x, *z = &k->body.pos.z;
        if (x < OWN(0x20) && !(x <= OWN(0x24))) { if (!(*z <= OWN(0x18))) *z += OWN(0x1C); }
        else if (x < OWN(0x2C) && !(x <= OWN(0x30))) { if (*z < OWN(0x14)) *z += OWN(0x28); }
    }
}

/* ---- The ice: as long as the gong swings, icicles come down where the karts are about to be ---- */
static void loosens(const MotorWorld* w, Race* r) {
    const MotorTrack* t = w->track; const MotorSpot* all = t->post[POSTS_CLUSTERS]; int n = t->posts[POSTS_CLUSTERS], first = 0; float reach = OWN(4);
    for (int i = 0; i < n; i++) if (all[i].id == 0xE11) first = i;         /* those before hang over the ride round the gong */
    for (int i = 0; i < r->count; i++) {
        const Kart* k = &r->kart[i]; float ahead = 0.5f * (reach * (0.1f + k->speed)), best = FLT_MAX; const MotorSpot* spot = 0;
        V3 to = { k->body.pos.x + (k->body.ahead[0] + k->car.ahead[0]) * ahead, 0, k->body.pos.z + (k->body.ahead[2] + k->car.ahead[2]) * ahead };
        for (int j = first; j < n; j++) { float far = dist2(to, all[j].at); if (far <= reach * reach && far <= best) { best = far; spot = &all[j]; } }
        if (!spot) continue;
        V3 off = t->post[POSTS_ICICLES][one_of(r, 5)].at; MotorIcicle* c = 0; for (int j = 0; j < MOTOR_ICICLES && !c; j++) if (!r->icicle[j].state) c = &r->icicle[j];
        if (!c) continue;
        *c = (MotorIcicle){ 1, 0, { spot->at.x + off.x, spot->at.y - 10.5f, spot->at.z + off.z }, 0 }; tell(r, SAY_ICICLES, (int)(c - r->icicle), 0);
    }
}
void motor_rings(const MotorWorld* w, Race* r, const Kart* k) {
    r->gong = 1; r->swing = (MotorSwing){ 0, 0, w->track->post[POSTS_SWINGS][0].at.x }; say(r, k, SAY_GONG, 1); loosens(w, r);
}
static void swings(const MotorWorld* w, Race* r) {
    if (!r->gong) return;
    MotorSwing* s = &r->swing; float step = OWN(0x40);
    for (;; s->step++) {
        const MotorSpot* to = &w->track->post[POSTS_SWINGS][s->step]; float pace = to->at.x, turn = to->at.y;      /* which way, how fast, how far */
        if (to->id != 0 && to->id != 1) { s->at = 0; r->gong = 0; return; }
        float way = to->id ? -1 : 1; int there = to->id ? s->at <= turn : !(s->at < turn);
        if (!there) { if (s->pace < pace) s->pace += step; s->at += way * s->pace; return; }
        if (!(s->pace <= step)) { s->pace -= step; s->at += way * s->pace; return; }
        s->pace = 0; loosens(w, r);
    }
}
static void icicles(const MotorWorld* w, Race* r) {
    for (int i = 0; i < MOTOR_ICICLES; i++) {
        MotorIcicle* c = &r->icicle[i]; if (!c->state) continue;
        if (c->state == 1) {
            c->fall -= 0.009f; c->at.y += c->fall; if (!(c->at.y <= 7)) continue;
            c->state = 2; c->until = r->tick + 10; tell(r, SAY_SHATTERS, i, 0);
        }
        if (c->until < r->tick) { c->state = 0; continue; }
        for (int j = 0; j < r->count; j++) { Kart* k = &r->kart[j]; if (k->does || k->shielded || k->fans || !(dist2(k->body.pos, c->at) <= OWN(8))) continue; motor_blown(w, r, k); killed(r, k); }
    }
}

void motor_dangers_start(const MotorWorld* w, Race* r) {
    memset(r->heavy, 0, sizeof r->heavy); memset(r->icicle, 0, sizeof r->icicle); r->next_heavy = r->gong = 0; r->broken = 0; r->birds_at = 0;
    if (w->track->id == TRACK_JUNGLE) for (int i = 0; i < MOTOR_HEAVY; i++) { r->heavy[i].high = top_of(w); r->heavy[i].wait = -up_to(r, 60 * OWN(0x44)); }
    r->roller = (MotorRoller){ .state = RESTS }; if (w->track->id == TRACK_DESERT) r->roller.at = w->track->post[POSTS_ROLLER][0].at;
}
void motor_dangers(const MotorWorld* w, Race* r) {
    switch (w->track->id) {
    case TRACK_JUNGLE: heavy(w, r); break;
    case TRACK_DESERT: roller(w, r); break;
    case TRACK_MOTORTOWN: carries(w, r); break;
    case TRACK_LINKUEI: icicles(w, r); swings(w, r); break;
    default: break;
    }
}
