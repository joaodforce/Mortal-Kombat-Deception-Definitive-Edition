/* What is particular to each of Motor Kombat's tracks: how a kart gets on where it is narrow, steep or slippery, what stands about there, and the ways it can leave the road. */
#include "motorown.h"
#define OWN(o) (w->track->own[(o) / 4])

static V3 own_at(const MotorWorld* w, int o) { return (V3){ OWN(o), OWN(o + 4), OWN(o + 8) }; }
/* Into a strip, a little with each step. */
static void nudge(float* v, float from, float to) { if (*v < from) *v = least(*v + 0.1f, from); else if (*v > to) *v = most(*v - 0.1f, to); }
static float within(float v, float from, float to) { return least(most(v, from), to); }

/* ---- What stands about: pillars, statues, and the heavy things that come down ---- */
typedef struct Posts { int list; float width, radius, margin; int shakes, block; } Posts;

/* The heavy things of the jungle fill a passage. A kart is held before or behind them, or beside. */
static int before_block(const Kart* k, const MotorSpot* post, const Posts* p, MotorStep* s, V3 next) {
    float wide = 1 + p->width, hi = post->at.x + wide, lo = post->at.x - wide, line; V3 at = k->car.pos;
    if (next.z > -267.7f) { if (!(next.x <= hi && next.x >= lo)) return 0; if (next.z > -263.2f) goto aside; line = -268; }
    else if (at.z < -277.4f) { if (!(at.x <= hi && at.x >= lo)) return 0; if (at.z < -281.9f) goto aside; line = -277; }
    else if (at.z > -277 && at.z < -268) {
        if (!(at.x <= hi && at.x >= lo)) return 0;
        if (at.z > -274.75f && at.z < -270.25f) goto aside;
        float by = p->width + p->margin, z = post->at.z; int inside = z > -277 && z < -268, low = inside ? at.z <= -272.5f : !(z <= -272.5f); line = low ? z - by : z + by;
    } else return 1;
    s->to->x = next.x; s->to->z = (line - at.z) * s->go + at.z; return 1;
aside:;
    float right = fabsf(hi - next.x), left = fabsf(lo - next.x); s->to->x = right < left ? right + next.x : next.x - left; s->to->z = next.z; return 1;
}
static void posts(const MotorWorld* w, Race* r, Kart* k, MotorStep* s, Posts p) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; const MotorSpot* post = 0; V3 at = k->car.pos; float best = FLT_MAX;
    for (int i = 0; i < w->track->posts[p.list]; i++) { const MotorSpot* q = motor_post(w, r, p.list, i); float far = dist2(q->at, at); if (far <= best) { best = far; post = q; } }
    const float *ahead = k->car.ahead, *side = k->car.right; V3 next = { at.x + ahead[0] * k->speed, 0, at.z + ahead[2] * k->speed };
    if (!post || !(dist2(post->at, next) <= p.radius * p.radius)) goto none;
    MotorSpot found = *post; post = &found;
    float x = at.x - post->at.x, z = at.z - post->at.z, f = 1 / sqrtf(z * z + x * x), go = s->go; int hard = 0;
    if (p.block) {
        if (!before_block(k, post, &p, s, next)) goto none;
        float face = fabsf(z * f * ahead[2] + x * f * ahead[0]), by;
        if (face > 0.8f) { by = least(5 * d->wall_push, 0.1f); k->push -= k->speed * by; if (!(k->speed < 0.1f)) k->speed *= by; }
        else { by = least(5 * d->wall_push * face, 0.1f); k->push -= k->speed * by; }
    } else if (w->track->id != TRACK_MOTORTOWN) {
        go = fabsf(k->speed); float beside = z * f * side[2] + x * f * side[0], away; k->scrape_right = !(beside < 0); away = k->scrape_right ? 1 + go - beside : -(1 + go) - beside;
        if (go < 0.4f * k->top) { float turn = k->scrape_right ? d->turn_step : -d->turn_step; away *= 0.5f; k->heading += turn; k->turned += turn; }
        s->way[0] += side[0] * away; s->way[2] += side[2] * away; s->to->x += side[0] * away; s->to->z += side[2] * away;
        f = 1 / sqrtf(s->way[2] * s->way[2] + s->way[0] * s->way[0]); s->way[0] *= f; s->way[2] *= f;
        k->push -= k->speed * least(go < -d->top_back ? 0 : 5 * d->wall_push, 0.1f);
    } else {
        float face = z * f * ahead[2] + x * f * ahead[0], reach = most(go, 0.1f), off = 0.97f * p.radius; if (k->speed < 0) { face = -face; reach = -reach; }
        if (face < -0.8f) {
            hard = go > 0.8f; s->go *= 0.5f; k->speed *= 0.5f; k->heading += s->turn; s->to->x = post->at.x + x * f * off; s->to->z = post->at.z + z * f * off;
        } else {
            x = at.x + ahead[0] * reach - post->at.x; z = at.z + ahead[2] * reach - post->at.z; f = 1 / sqrtf(z * z + x * x);
            if (face < -0.1f) { s->to->x = post->at.x + x * f * off; s->to->z = post->at.z + z * f * off; }
            if (face < -0.5f) { s->go *= 0.75f; k->speed *= 0.75f; k->heading += s->turn; k->turned += s->turn; }
        }
    }
    if (go > 0.75f) { if (p.shakes) motor_shake(r, k, 2, 3, 0.02f); } else k->scraping = 1;
    if (!k->here) return;
    float range = u->rev_top - u->rev_idle;
    if (go < 0.4f) k->rev = least(k->rev, u->rev_idle + 0.7f * range);
    else if (go > 0.75f) {
        k->rev = least(k->rev, u->rev_idle + 0.3f * range);
        if (r->tick >= k->no_bump_until) { say(r, k, hard ? SAY_CRASH : SAY_BUMP, go); k->no_bump_until = r->tick + 55; }
    } else { k->scrape = least(go, 1); k->rev = least(k->rev, u->rev_idle + 0.5f * range); }
    return;
none:
    k->scraping = 0; k->scrape = most(k->scrape - 0.04f, 0);
}

/* ---- Before the walls count ---- */
static void beside_desert(const MotorWorld* w, Race* r, Kart* k, MotorStep* s) {
    float *z = &s->to->z, x = s->to->x; k->hems = 0;
    switch (k->part_next) {
    case 1: case 2: case 3: case 10: s->how.afresh = 1; break;
    case 4: if (s->from.y > -20) break; *z = within(*z, OWN(0x30), OWN(0x34));      /* fall through */
    case 8: case 9:                     /* into the passage that the roller comes through */
        s->how.afresh = 1; if (!(x > OWN(0x2C) && x < OWN(0x28))) { if (k->flies) nudge(z, -10, 13); break; }
        if (s->from.z < OWN(0x38)) { *z = least(*z, OWN(0x38)); if (x > -45.9f && *z < OWN(0x30)) { *z = OWN(0x30) + 0.75f; s->go = least(s->go, 0.4f); } }
        else if (s->from.z > OWN(0x44)) { *z = most(*z, OWN(0x44)); if (x > -45.9f && *z > OWN(0x34)) { *z = OWN(0x34) - 0.75f; s->go = least(s->go, 0.4f); } }
        else *z = within(*z, OWN(0x3C), OWN(0x40));
        if (k->flies) nudge(z, -10, 13);
        break;
    case 11: case 12: case 13: posts(w, r, k, s, (Posts){ POSTS_PILLARS, OWN(0x64), OWN(0x68), OWN(0x6C), 0, 0 }); s->how.from = &s->from; k->hems = 1; break;
    default: break;
    }
}
static void beside_ice(const MotorWorld* w, Kart* k, MotorStep* s) {
    V3 at = k->body.pos;
    switch (k->part_next) {
    case 6: s->how.from = &s->from; if (dist2(own_at(w, 0x44), at) < OWN(0x50)) { s->how.afresh = 1; s->how.slack = OWN(0x54); } break;
    case 7: s->how.from = &s->from; if (dist2(own_at(w, 0x58), at) < OWN(0x64)) s->how.afresh = 1; break;
    case 9: s->how.from = &s->from; break;
    case 11: if (k->flies) nudge(&s->to->x, -362, -337); break;
    case 12: if (at.z > 260 && at.z < 280) s->how.afresh = 1; break;
    default: break;
    }
}
void motor_beside(const MotorWorld* w, Race* r, Kart* k, MotorStep* s) {
    const MotorTrack* t = w->track; V3 at = k->body.pos; int part = k->part_next;
    switch (t->id) {
    case TRACK_VOLCANO:                 /* across the lava: no cheating through the wall */
        if (at.z < 20 && at.x > -35 && at.x < 35) { s->how.afresh = 1; if (k->wrong_way && k->speed > w->kinds[k->index]->top && s->from.x < -6 && s->to->x > -6) s->to->x = -6; }
        break;
    case TRACK_DESERT: beside_desert(w, r, k, s); break;
    case TRACK_LINKUEI: beside_ice(w, k, s); break;
    case TRACK_JUNGLE:
        k->hems = 0;
        if (part == 1 || part == 2) {
            if (k->flies) nudge(&s->to->x, -223, -200);
            else if (part == 2) posts(w, r, k, s, (Posts){ POSTS_TEMPLE, OWN(0xC), OWN(0x10), OWN(0x14), 1, 0 });
            else posts(w, r, k, s, (Posts){ POSTS_PILLARS, OWN(0), OWN(4), OWN(8), 1, 0 });
        } else if (part == 6 || part == 7) {
            s->how.from = &s->from; k->hems = 1;
            if (k->blocked) posts(w, r, k, s, (Posts){ POSTS_HEAVY, OWN(0x24), OWN(0x28), OWN(0x2C), 1, 1 });
        }
        break;
    case TRACK_MOTORTOWN:
        k->hems = 0;
        if (part == 8) posts(w, r, k, s, (Posts){ POSTS_PILLARS, OWN(4), OWN(8), OWN(0xC), 0, 0 });
        else if (part == 3) { if (at.z < 47) s->how.afresh = 1; }
        else if (part == 6) { if (at.x < 400) s->how.afresh = 1; if (k->flies) nudge(&s->to->z, -323, -298); }
        else if (part == 7 && k->blocked) posts(w, r, k, s, (Posts){ POSTS_HEAVY, OWN(0x84), OWN(0x88), OWN(0x8C), 1, 1 });
        break;
    default: break;
    }
}

/* ---- Once it is known on what it stands ---- */
static void holds_on(const Race* r, Kart* k) { if (!k->held_down && k->air_until < r->tick) k->held_down = 1; }
/* On ground that is too steep the kart slides down whatever the driver does. */
static void slip(const MotorTrack* t, Race* r, Kart* k, float pace) {
    k->slips = 1; k->held_down = 0; k->air_until = r->tick + 120;
    float v; if (k->speed >= pace) return; if (k->speed > 0) v = pace; else if (k->speed >= -pace) v = -pace; else return;
    float a = t->id == TRACK_VOLCANO ? -k->heading : k->heading, x = k->body.ahead[0], z = k->body.ahead[2];
    k->push_side = (x * motor_cos(a) + z * motor_sin(a)) * v; k->push = (z * motor_cos(a) - x * motor_sin(a)) * v;
}
static void chute(const MotorTrack* t, Race* r, Kart* k, float high, float pace) {
    if (k->body.pos.y <= high) { float v = least(k->speed, pace); k->push_side = k->body.ahead[0] * v; k->push = k->body.ahead[2] * v; } else slip(t, r, k, pace);
}
static void drags(const MotorWorld* w, Kart* k, float most_part) { if (k->road_list == 2 && k->speed > k->top * most_part) k->push -= k->speed * w->kinds[k->index]->wall_push; }

static void turn_round(Kart* k) { if (k->speed < 0) { k->speed = -k->speed; k->heading -= PI; k->turned -= PI; } }
/* On the ice round the gong: the kart goes round by itself. */
static void round_gong(const MotorWorld* w, Race* r, Kart* k) {
    if (!k->rides) {
        if (k->road_list != 0) { k->does = DOES_DRIVE; return; }
        k->rides = 1; k->reversing = 0; if (k->does && !k->shielded) motor_fire(w, r, k, WEAPON_SHIELD);
        k->does = DOES_GONG; if (k->here) say(r, k, SAY_LEAPS, 0);
        turn_round(k);
    }
    if (k->road_list != 0) { k->rides = 0; k->does = DOES_DRIVE; k->spin_on = k->pushed = k->spin_a = k->blown_up = k->spin_b = 0; return; }
    if (!r->gong && w->track->posts[POSTS_GONG] && dist2(k->body.pos, w->track->post[POSTS_GONG][0].at) <= OWN(0x3C)) motor_rings(w, r, k);
}
void motor_under(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; int part = k->part_next, list = k->road_list;
    switch (t->id) {
    case TRACK_VOLCANO: if (part == 5) { if (list != 2) { k->slips = 0; holds_on(r, k); } else if (!k->slips) chute(t, r, k, 10, 0.5f); } break;
    case TRACK_MOTORTOWN:
        if (part == 3 || part == 4) { if (list != 0) { k->slips = 0; holds_on(r, k); } else if (!k->slips) chute(t, r, k, 0, OWN(0xE4)); }
        if (part == 4 || part == 5) drags(w, k, OWN(0x10));
        break;
    case TRACK_DESERT:
        k->over_pit = part >= 1 && part <= 3; k->near_pit = 0; if (!k->over_pit) break;
        if (k->slips) { if (list != 2) { k->slips = 0; holds_on(r, k); } }
        else if (list == 2) { float high = 42 - 8.0f * (float)part; chute(t, r, k, k->body.pos.y < high ? 9 : high, 0.5f); }
        break;
    case TRACK_JUNGLE:
        if (part < 2) { k->slips = list == 4; if (k->slips) { k->held_down = 0; break; } } else if (part == 3 || part == 4) drags(w, k, OWN(0x54));
        holds_on(r, k);
        if ((part == 3 || part == 5 || part == 7) && r->birds_at < r->tick) { r->birds_at = r->tick + (uint32_t)(int)(OWN(0x6C) + OWN(0x70) * (float)dice(r) / 65535.0f); say(r, k, SAY_BIRDS, 0); }
        break;
    case TRACK_LINKUEI:
        if (part != 6 && part != 7) { k->hems = 0; k->quiet = 0; k->rides = 0; break; }
        if (list == 0) { k->air_until = r->tick + 120; k->hems = 3; k->held_down = 0; }
        else { if (list == 1) { k->slips = 1; k->held_down = 0; } else { k->hems = 0; k->slips = 0; holds_on(r, k); } k->hems |= 1; k->rides = 0; }
        round_gong(w, r, k); k->quiet = 1; break;
    default: break;
    }
}
static void ride_gong(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; MotorBody* b = &k->body;
    k->speed = least(k->speed + 1.2f * w->kinds[k->index]->gain, r->mean_top * w->track->hurry);
    if (k->turned < -0.1f || k->turned > 0.1f) k->turned *= 0.9f;
    if (k->rides) {
        V3 to = own_at(w, 0xC); float far = dist2(to, b->pos), x = to.x - b->pos.x, z = to.z - b->pos.z, f = 1 / sqrtf(z * z + x * x), aside = far > OWN(0x34) ? 0.05f : far < OWN(0x30) ? -0.05f : 0;
        k->heading = motor_atan(x * f, z * f) - PI / 2; b->pos.x += b->right[0] * aside; b->pos.z += b->right[2] * aside;
    }
    motor_steer(w, r, k, 0, 0); motor_wheels(w, k, 0); motor_leans(w, r, k);
    k->rev = least(k->rev + u->rev_rise_fast, u->rev_race_end); k->loud = 1;
    motor_move(w, r, k, 0); motor_axes(b); V3 at = motor_seen_falling(w->kinds[k->index], k); motor_put(w, k, at, k->flies ? -100000 : 0.02f + b->ground);
}

/* ---- Over a chasm ---- */
const MotorLeap* motor_leap(const MotorTrack* t, int part) { for (int i = 0; i < t->leaps; i++) if (t->leap[i].part == part || t->leap[i].part == 99) return &t->leap[i]; return 0; }
static void leaps(const MotorWorld* w, Race* r, Kart* k, const MotorLeap* z) {
    const MotorTrack* t = w->track;
    k->levels_camera = 1; motor_boost_ends(w, r, k); k->levels_camera = 0;
    if (k->does && !k->shielded) motor_fire(w, r, k, WEAPON_SHIELD);
    k->does = DOES_LEAP; k->flies = 1; k->landed = k->given_up = 0; k->shake_x_back = !k->shake_x_back; k->shake_z_back = !k->shake_z_back; if (k->here) say(r, k, SAY_LEAPS, 1);
    k->fall = 2; k->rise = t->fall[2].weight; if (k->carried) k->air_until = 0;
    if (t->id == TRACK_DESERT) {
        float over = k->speed <= k->top && k->top <= 1 ? 2 - k->top - k->speed : k->top - k->speed;     /* the slower, the higher */
        k->rise *= over * z->more_up + z->up; k->air_until = r->tick + 120; k->glide = k->rise; k->body.pos.y += k->rise;
    }
    k->ram = 0; k->ramming = k->rammed = k->reversing = k->carried = 0; k->hands = 0;
    turn_round(k);
    float was = k->heading; V3 way = t->gate[k->gate].way; if (was < 0) was += TURN;
    float now = motor_atan(way.x, way.z); if (now < 0) now += TURN;
    k->heading = now; k->turned = wrap(k->turned + (was - now));
}
/* It has reached the other side, however deep below it that lies. */
static void lands(const MotorWorld* w, Race* r, Kart* k, float deep) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules;
    if (t->id == TRACK_DESERT) k->glide = 0;
    else if (t->id == TRACK_MOTORTOWN && !(deep <= 0.5f)) return;
    else { k->air_until = r->tick + 120; k->air = 91; k->held_down = 0; k->fall = 2; k->rise = t->fall[2].jump; k->body.pos.y += k->rise; }
    if (k->here) say(r, k, SAY_LAND_HARD, 1);
    k->flies = k->given_up = k->carried = k->lost_ground = 0; k->landed = 1; k->does = DOES_DRIVE; k->safe = k->body.pos; k->glide = 0; k->ang_x = 0;
    if (k->spin_on) { k->spin_on = 0; k->half_shield = 1; motor_fire(w, r, k, WEAPON_SHIELD); }
    k->rev = least(k->rev, u->rev_idle + 0.7f * (u->rev_top - u->rev_idle)); k->loud = 1;
}
static void through_fence(const MotorWorld* w, Race* r, Kart* k);
int motor_over(const MotorWorld* w, Race* r, Kart* k, int surface, float deep, float* ground) {
    const MotorTrack* t = w->track; const MotorLeap* z = motor_leap(t, k->part_next); int way = z ? 2 : 1, kind = -1, more = 0;
    if (z) {
        if (surface == z->from) { k->held_down = 0; if (!k->flies) { leaps(w, r, k, z); return way; } if (t->id == TRACK_DESERT) *ground -= 4; else k->lost_ground = 1; goto on; }
        if (surface == z->across) { k->held_down = 0; if (k->flies && !k->landed) lands(w, r, k, deep); return way; }
        if (surface == z->open) goto on;
        if (k->flies && surface == z->bottom) { kind = z->kind; more = z->more; }
    }
    if (!t->dangers || k->in_danger && k->surface == surface) return way;
    if (k->near_pit) {
        if (!(deep <= 0.1f)) return way;
        float top = w->kinds[k->index]->top; k->boosting = 0; if (!(k->speed <= 0.5f * top)) k->push = -0.5f * (0.5f * top);
        k->speed = least(k->speed, 0.8f * top);
    }
    if (!k->given_up && k->flies) {
        k->given_up = 1;
on:
        if (k->speed < k->top) k->speed += w->kinds[k->index]->gain;
        k->surface = surface; k->held_down = 0;
        if (t->id != TRACK_DESERT) k->rise = 0; else { k->glide -= t->fall[way].weight; if (!(k->glide < 0)) k->rise = k->glide; }
        return way;
    }
    k->held_down = 0;
    if (kind < 0) {
        k->air_until = r->tick + 120;
        for (int i = 0; i < t->dangers && kind < 0; i++) for (int j = 0; j < 4; j++) if (t->danger[i].surfaces[j] == surface) { kind = t->danger[i].kind; more = t->danger[i].more; if (k->near_pit) k->in_pit = 1; break; }
        if (kind < 0) return way;
    }
    k->in_danger = 1; k->surface = surface;
    if (kind == 6) k->flies = 1;
    if (kind == 5 || kind == 6) motor_fall_in(w, r, k, *ground, more, kind == 5); else if (kind == 8) { through_fence(w, r, k); k->danger_more = more; }
    return way;
}
/* In the air: it can do nothing but steer the wheels. */
static void leaping(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; const MotorLeap* z = motor_leap(t, k->part_next);
    if (z && k->surface == z->from) { ride_gong(w, r, k); return; }
    k->rev = least(k->rev + u->rev_rise_fast, u->rev_race_end); k->loud = 1;
    float stick = k->here ? r->pad[k->index].steer : 0; if (k->here) motor_steer(w, r, k, 0, stick);
    motor_wheels(w, k, stick); motor_move(w, r, k, 0);
    if (k->does != DOES_LEAP) k->no_wall = !motor_wall_near(t, k, k->body.pos, 4 * (k->top + most(k->push_side, 0)), (MotorSearch){ .lists = MOTOR_WALLS });
    motor_axes(&k->body);
    if (k->spin_a || k->spin_b) { float by = k->spin_a ? d->spin : d->spin * RULE(0x340); k->turned += k->spins_left ? by : -by; }
    V3 at = motor_seen_falling(d, k); motor_put(w, k, at, -100000);
}

/* ---- Through a fence ---- */
static MotorEye* eye_of(Race* r, const Kart* k) { for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) return &r->eye[i]; return 0; }
static void through_fence(const MotorWorld* w, Race* r, Kart* k) {
    k->does = DOES_FENCE; k->does_until = r->tick + (uint32_t)(int)w->rules->u15C; k->breaks = 0; if (w->track->id != TRACK_LINKUEI) return;
    if (!(k->spin_on || k->pushed || k->spin_a || k->blown_up || k->spin_b)) k->spin_b = 1;
    k->breaks = k->blown_up = 1; k->spin_until = k->does_until; k->slide_free = k->held_until = 0; if (k->part_next == 3 || k->part_next == 4) k->off_rails = 1;
    if (!k->here) return;
    k->squeal = 1;
    MotorEye* e = eye_of(r, k); if (e && !k->off_rails) e->follows = 0.3f;
    if (k->speed < 0) { k->heading += PI; k->turned -= PI; k->speed = -k->speed; }
}
static void breaks_rail(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; float best = FLT_MAX; int which = -1;
    for (int i = 0; i < t->posts[POSTS_RAILS]; i++) { float d = dist2(t->post[POSTS_RAILS][i].at, k->body.pos); if (d <= best) { best = d; which = i; } }
    if (which < 0 || !(best <= 25) || r->broken >> which & 1) return;
    r->broken |= 1u << which; say(r, k, SAY_FENCE, (float)which); say(r, k, SAY_DIES, 3);
}
static void splat(const MotorWorld* w, Race* r, Kart* k) {
    k->does = DOES_SPLAT; k->does_until = r->tick + (uint32_t)(int)w->rules->fall_time; motor_shake(r, k, 3, 3, 0.02f); say(r, k, SAY_SPLAT, 1); if (k->here) say(r, k, SAY_DIES, 2);
    MotorFaces walls = w->track->walls[k->part][k->wall_list]; if (!walls.at) return;
    MotorPlane p = walls.at[k->wall_at].plane; V3 at = k->car.pos, to = { -p.n.x, p.n.y, -p.n.z };       /* onto the wall, a little before it */
    float slope = p.n.y * to.y + p.n.x * to.x + p.n.z * to.z, far = slope == 0 ? 0 : (p.d - side_of(p, at)) / slope;
    k->driver.pos = (V3){ at.x + to.x * far + 0.2f * p.n.x, at.y + to.y * far + 1 + 0.2f * p.n.y, at.z + to.z * far + 0.2f * p.n.z }; k->driver.ang.y = motor_atan(to.x, to.z); k->driver.size = (V3){ 1.5f, 1.5f, 1.5f }; motor_axes(&k->driver);
}
static void off_the_road(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does_until < r->tick) { if (k->breaks) say(r, k, SAY_DIES, 4); motor_settle(w, k); motor_again(w, r, k); return; }
    if (!k->breaks) {
        k->speed = 0; motor_move(w, r, k, 0); k->does = DOES_FENCE; motor_axes(&k->body); V3 at = motor_seen_falling(w->kinds[k->index], k); motor_put(w, k, at, 0.02f + k->body.ground); return;
    }
    int was = k->surface; MotorEye* e = eye_of(r, k);
    if (e) { if (k->off_rails) { e->own[2] = most(e->own[2] - 0.2f, -9); e->own[1] = least(e->own[1] + 0.1f, 3.2f); } else if (k->speed > 0) e->follows = most(e->follows - 0.005f, 0); }
    k->does = DOES_SPIN; motor_spin(w, r, k);
    if (was != k->surface && k->surface >= 0x1F4) { if (k->part_next == 9 || k->part_next == 10) breaks_rail(w, r, k); return; }
    k->does = DOES_FENCE; if (k->blown_up) return;
    if (k->part_next >= 8) { k->rise = least(k->rise, 0); k->speed *= -0.2f; k->blown_up = 1; } else k->breaks = 0;
    k->squeal = 0; splat(w, r, k);
}

int motor_carries(const MotorWorld* w, Race* r, Kart* k) {
    switch (k->does) {
    case DOES_LEAP: leaping(w, r, k); return 1;
    case DOES_GONG: ride_gong(w, r, k); return 1;
    case DOES_FENCE: off_the_road(w, r, k); return 1;
    case DOES_FLAT: motor_flat(w, r, k); return 1;
    case DOES_SPLAT: if (k->does_until < r->tick) motor_again(w, r, k); else { k->driver.pos.y -= 0.0025f; motor_axes(&k->driver); } return 1;
    default: return 0;
    }
}
/* Where something of a list is now: the heavy things of the brewery go to and fro. */
const MotorSpot* motor_post(const MotorWorld* w, const Race* r, int list, int i) { (void)r; return &w->track->post[list][i]; }

