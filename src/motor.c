/* Motor Kombat's race: see motor.h. */
#include "motor.h"
#include <math.h>
#include <string.h>
#include <float.h>

#define PI 3.1415927f
#define TURN 6.2831855f

/* ---- Numbers. The angles' functions are the original's, so that every machine gets the same bits. ---- */
static float from_bits(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static float quarter(int n) {       /* the angle within a quarter turn that has the same sine */
    int a = n & 0x3FFFF; if (n & 0x40000) a = 0x40000 - a;
    return (float)a * (n & 0x80000 ? -from_bits(0x36C90FDB) : from_bits(0x36C90FDB));
}
float motor_sin(float a) {
    float x = quarter((int)(a * from_bits(0x4822F983))), q = x * x;
    float r = from_bits(0x3C088889) + from_bits(0xB9491414) * q; r = from_bits(0xBE2AAAAB) + r * q; return x * (1.0f + q * r);
}
float motor_cos(float a) {
    int n = (int)(a * from_bits(0x4822F983)); float x = quarter(n), q = x * x;
    float r = from_bits(0xBAAE3D41) * q + from_bits(0x3D2AAAAB); r = r * q - 0.5f; r = r * q + 1.0f; return ((n << 1) ^ n) & 0x80000 ? -r : r;
}
float motor_atan(float y, float x) {
    if (y == 0) return x < 0 ? PI : 0;
    if (x == 0) return y < 0 ? -PI / 2 : PI / 2;
    static const uint32_t in[] = { 0x3EAAAAAB, 0x3E4CCCCD, 0x3E124925, 0x3DE38E39, 0x3DBA2E8C, 0x3D9D89D9, 0x3D888889, 0x3D70F0F1, 0x3D579436, 0x3D430C31, 0x3D321643, 0x3D23D70A, 0x3D17B426 };
    float t = y / x, r;
    if (t <= 1 && t >= -1) {
        float q = t * t, p = t; r = t;
        for (int i = 0; i < 13; i++) { p *= q; r = i & 1 ? r + from_bits(in[i]) * p : r - from_bits(in[i]) * p; }
    } else {
        float u = 1 / t, q = u * u, p = u; r = -u;
        for (int i = 0; i < 7; i++) { p *= q; r = i & 1 ? r - from_bits(in[i]) * p : r + from_bits(in[i]) * p; }
        r = t <= 1 ? r - PI / 2 : r + PI / 2;
    }
    return x < 0 ? y < 0 ? r - PI : r + PI : r;
}
static float flat(const float* a, V3 n) { return a[2] * n.z + a[0] * n.x; }        /* seen from above */
static float dist2(V3 a, V3 b) { float z = b.z - a.z, x = b.x - a.x; return z * z + x * x; }
static float side_of(MotorPlane p, V3 at) { return p.n.y * at.y + p.n.x * at.x + p.n.z * at.z; }
static float near_zero(float v) { return v > -0.0001f && v < 0.0001f ? 0 : v; }
static float least(float a, float b) { return a < b ? a : b; }
static float most(float a, float b) { return a > b ? a : b; }
static float toward(float v, float to, float step) { if (v < to) { v += step; return v > to ? to : v; } v -= step; return v < to ? to : v; }

static void say(Race* r, const Kart* k, int what, float how) {
    if (r->said_count < 32) r->said[r->said_count++] = (MotorSaid){ (uint8_t)k->index, (uint8_t)what, how };
}

/* The axes of a thing that is turned by z, then x, then y. The original keeps angles in steps of a millionth of a turn. */
static void axes(V3 ang, float* right, float* up, float* ahead) {
    float cx = motor_cos(ang.x), sx = motor_sin(ang.x), cy = motor_cos(ang.y), sy = motor_sin(ang.y), cz = motor_cos(ang.z), sz = motor_sin(ang.z);
    right[0] = cy * cz + sx * (sy * sz); right[1] = cx * sz; right[2] = cy * sz * sx - cz * sy;
    up[0] = sx * (cz * sy) - cy * sz; up[1] = cx * cz; up[2] = sy * sz + sx * (cy * cz);
    ahead[0] = sy * cx; ahead[1] = -sx; ahead[2] = cy * cx;
}
static float round_angle(float a) { return (float)((int)(a * from_bits(0x4822F986)) & 0xFFFFF) * from_bits(0x36C90FDA); }
void motor_axes(MotorBody* b) {
    b->ang = (V3){ round_angle(b->ang.x), round_angle(b->ang.y), round_angle(b->ang.z) };
    axes(b->ang, b->right, b->up, b->ahead);
}

/* ---- The track under and around a kart ---- */
static int over_face(const MotorFace* f, V3 at, float slack) {
    for (int i = 0, n = f->square & 1 ? 4 : 3; i < n; i++) if (slack + side_of(f->edge[i], at) < f->edge[i].d) return 0;
    return 1;
}
/* How far along a direction the plane of a face is; and straight from a point to it. */
static float reach_along(const MotorFace* f, V3 at, V3 way) {
    float s = f->plane.n.y * way.y + f->plane.n.x * way.x + f->plane.n.z * way.z, h = side_of(f->plane, at);
    return s == 0 ? h - f->plane.d == 0 ? 0 : FLT_MAX : (f->plane.d - h) / s;
}
static float reach_to(const MotorFace* f, V3 at) { return reach_along(f, at, f->plane.n); }

static int in_part(const MotorBounds* b, V3 p, float slack) { return !(p.x < b->x0 - slack) && p.x <= slack + b->x1 && !(p.z < b->z0 - slack) && p.z <= slack + b->z1; }
static int part_at(const MotorTrack* t, V3 p, int part) {
    if (part >= 0) {
        if (in_part(&t->bounds[part], p, 0.5f)) return part;
        for (int by = 1; by >= -1; by -= 2) { int n = (part > 0 ? part : t->parts) + by; if (n >= t->parts) n -= t->parts; if (in_part(&t->bounds[n], p, 0)) return n; }
    }
    for (int i = 0; i < t->parts; i++) if (in_part(&t->bounds[i], p, 0)) return i;
    return -1;
}

typedef struct Ground { const MotorFace* face; int surface, list, at; } Ground;
static const V3 down = { 0, -1, 0 };
static const MotorFace* nearest_ground(MotorFaces f, V3 p, int* at) {
    const MotorFace* found = 0; float best = FLT_MAX;
    for (int i = 0; i < f.count; i++) { float d = fabsf(reach_along(&f.at[i], p, down)); if (d < best && over_face(&f.at[i], p, 0.075f)) { best = d; found = &f.at[i]; *at = i; } }
    return found;
}
/* The faces before and after one in its list are its neighbours: two each way. */
static int beside_face(int at, int by, int count) { int n = (at >= 2 ? at : count) + by; return n >= count ? n - count : n; }

/* What is under a point. A kart that has just been somewhere is looked for there first. */
static Ground ground_under(const MotorTrack* t, Kart* k, int part, int next, int list, int at, V3 p) {
    int special = k && k->on_special; MotorFaces f = { 0, 0 };
    if (special) f = t->specials[list]; else if (part == next) f = t->roads[part][list];
    if (f.at) {
        int surface = special ? list + 0x1F4 : list + 1;
        if (at < f.count && over_face(&f.at[at], p, 0.075f)) return (Ground){ &f.at[at], surface, list, at };
        if (f.count >= 3) for (int by = 2; by >= -2; by--) { if (!by) continue; int n = beside_face(at, by, f.count); if (over_face(&f.at[n], p, 0.075f)) return (Ground){ &f.at[n], surface, list, n }; }
    }
    Ground g = { 0, -1, 0, 0 };
    for (int s = 0; s < MOTOR_SPECIALS; s++) if (t->specials[s].at && (k || s + 0x1F4 == 0x227 || s + 0x1F4 == 0x228) && (g.face = nearest_ground(t->specials[s], p, &g.at))) {
        if (k) k->on_special = 1;
        g.surface = s + 0x1F4; g.list = s; return g;
    }
    for (int l = 0; l < MOTOR_ROADS; l++) if (t->roads[next][l].at && (g.face = nearest_ground(t->roads[next][l], p, &g.at))) {
        if (k) k->on_special = 0;
        g.surface = l + 1; g.list = l; return g;
    }
    g.at = 0; return g;
}

/* The wall that is nearest to where a kart wants to go. */
static const MotorFace* wall_near(const MotorTrack* t, Kart* k, V3 to, float reach, int afresh, int lists) {
    if (!afresh && k->part == k->part_next) {
        MotorFaces f = t->walls[k->part][k->wall_list]; int at = k->wall_at;
        if (f.at && at < f.count) {
            if (over_face(&f.at[at], to, 0)) { float d = reach_to(&f.at[at], to); if (d < reach && d > -reach) return &f.at[at]; }
            if (f.count >= 3) for (int by = 2; by >= -2; by--) {
                if (!by) continue;
                int n = beside_face(at, by, f.count); if (!over_face(&f.at[n], to, 0)) continue;
                float d = reach_to(&f.at[n], to); if (d <= reach && d >= -reach) { k->wall_at = n; return &f.at[n]; }
            }
        }
    }
    const MotorFace* found = 0; float best = FLT_MAX; k->wall_list = k->wall_at = 0;
    for (int l = 0; l < lists; l++) {
        MotorFaces f = t->walls[k->part_next][l];
        for (int i = 0; i < f.count; i++) {
            if (!(dist2(to, f.at[i].middle) <= 1600)) continue;
            float d = fabsf(reach_to(&f.at[i], to)); if (d <= best && over_face(&f.at[i], to, 0)) { best = d; found = &f.at[i]; k->wall_list = l; k->wall_at = i; }
        }
    }
    return found;
}

static int gate_near(const MotorTrack* t, V3 p) {
    int found = -2; float best = FLT_MAX;
    for (int i = 0; i < t->gates; i++) { float d = dist2(t->gate[i].at, p); if (d < best) { best = d; found = i; } }
    return found;
}

/* ---- A kart as it is seen ---- */
/* Something has happened to it that the driver can do nothing about. */
static int is_hit(const Kart* k) { return k->sunk || k->spin_on || k->spun || k->spin_a || k->blown_up || k->spin_b; }

static Kart* rival_near(Race* r, const Kart* k, int ramming, float within) {
    Kart* found = 0; if (ramming) within = FLT_MAX;
    for (int i = 0; i < r->count; i++) {
        Kart* o = &r->kart[i]; if (i == k->index) continue;
        float z = o->car.pos.z - k->body.pos.z, x = o->car.pos.x - k->body.pos.x, d = z * z + x * x; if (!(d <= within)) continue;
        float f = 1 / sqrtf(d); V3 way = { x * f, 0, z * f };
        if (ramming && (flat(k->body.right, way) < 0 ? k->ram > 0 : k->ram < 0)) continue;
        if (flat(k->body.ahead, way) > 0) { within = d; found = o; }
    }
    return found;
}

/* The car and its driver, put where the kart is. */
static void place(const MotorWorld* w, Kart* k, V3 at, float shadow) {
    const MotorKind* d = w->kinds[k->index]; const float *ahead = k->body.ahead, *up = k->body.up; float x = ahead[0] + up[0], z = ahead[2] + up[2];
    k->driver.pos = k->car.pos = at;
    k->driver.pos.x += x * d->seat_along; k->driver.pos.z += z * d->seat_along; k->car.pos.x += x * k->ram_kick; k->car.pos.z += z * k->ram_kick;
    k->driver.pos.x += k->shake_x; k->driver.pos.z += k->shake_z; k->car.pos.x += k->shake_x; k->car.pos.z += k->shake_z;
    k->driver.pos.y += k->shake_y + k->body_up + (ahead[1] + up[1]) * d->seat_up; k->car.pos.y += d->height;
    if (k->dip != 0) { k->driver.pos.y += -0.3f * k->dip; k->car.pos.y += -0.3f * k->dip; }
    V3 lean = { k->lean_x + k->dip, k->lean_y + k->turned, k->lean_z };
    k->car.ang = (V3){ k->ang_x + lean.x, k->heading + lean.y, k->ang_z + lean.z + k->tilt };
    k->driver.ang = (V3){ k->rock + (k->car.ang.x + d->seat_ang.x), k->car.ang.y + d->seat_ang.y, k->roll + (k->car.ang.z + d->seat_ang.z) };
    if (!is_hit(k) && k->here) {        /* it turns about its front rather than its middle */
        float s = d->swing * (w->rules->flags & 0x10000 ? k->speed : 1), sx = s * (motor_sin(k->car.ang.y) - ahead[0]), sz = s * (motor_cos(k->car.ang.y) - ahead[2]);
        k->driver.pos.x += sx; k->driver.pos.z += sz; k->car.pos.x += sx; k->car.pos.z += sz;
    }
    motor_axes(&k->driver); motor_axes(&k->car);
    k->shadow_pos = (V3){ k->car.pos.x, d->flags & 1 ? -100000.0f : shadow, k->car.pos.z };
    k->shadow_ang = (V3){ k->ang_x + lean.x - k->dip, k->heading + lean.y, k->ang_z + lean.z };
    k->shadow_size = (V3){ 1 + 0.5f * k->tilt, 1, 1 + 0.5f * k->dip };
}

/* Shaking of the body, faster the faster it goes. */
static void shake(const MotorKind* d, Kart* k) {
    float much = k->speed < 0 ? 1 - k->speed : 1 + 2 * k->speed; int fast = much > 1.25f;
    float high = fast ? d->shake_high_fast : d->shake_high, step = (fast ? d->shake_step_fast : d->shake_step) * much, side = fast ? d->shake_side_fast : d->shake_side, by = fast ? d->shake_side_step_fast : d->shake_side_step;
    if (!k->shake_down) { k->shake_y += step; if (k->shake_y > high) k->shake_down = 1; } else { k->shake_y -= step; if (k->shake_y < 0) k->shake_down = 0; }
    if (k->shake_x_back) { k->shake_x -= by; if (k->shake_x < -side) k->shake_x_back = 0; } else { k->shake_x += by; if (k->shake_x > side) k->shake_x_back = 1; }
    if (k->shake_z_back) { k->shake_z -= by * 0.5f; if (k->shake_z < -side) k->shake_z_back = 0; } else { k->shake_z += by * 0.5f; if (k->shake_z > side) k->shake_z_back = 1; }
}

/* The body on its springs, after a landing. */
static void springs(const MotorKind* d, Kart* k) {
    if (!k->sways) { if (k->rise == 0) return; k->sways = k->rise > 0 ? 1 : 2; }
    if (k->over == 0 && k->over_last == 0) {
        k->body_up *= 0.7f; if (k->body_up > -0.0001f && k->body_up < 0.0001f) { k->body_up = 0; k->sways = 0; }
        return;
    }
    if (k->sways == 1 && k->over < k->over_last && k->over < -5 * k->rise) k->sways = 2;
    if (k->sways != 1 && k->over > k->over_last) k->sways = 1;
    if (k->sways == 1) k->body_up = least(k->body_up + k->squash, d->uAC); else k->body_up = most(k->body_up - 2 * k->squash, -d->uAC);
}

static void wheels_and_body(const MotorWorld* w, Race* r, Kart* k, float stick) {
    const MotorKind* d = w->kinds[k->index];
    springs(d, k);
    k->wheel += k->speed * d->wheel_turn; if (k->wheel > TURN) k->wheel -= TURN; if (k->wheel < -TURN) k->wheel += TURN;
    if (stick > 0) k->wheels_steer = least(k->wheels_steer + d->steer_step, stick); else if (stick < 0) k->wheels_steer = most(k->wheels_steer - d->steer_step, stick); else k->wheels_steer = k->wheels_steer <= 0 ? least(k->wheels_steer + d->steer_step, 0) : most(k->wheels_steer - d->steer_step, 0);
    float over = k->turned > d->turn_most ? k->turned - d->turn_most : k->turned < -d->turn_most ? -d->turn_most - k->turned : 0;
    k->roll = k->spin_a || k->spin_b ? 0 : k->speed * (k->turned * d->body_roll) / d->top / (over * 4 + d->turn_most);
    if (d->flags & 4) {                 /* this driver watches whoever is near */
        if (k->look_until < r->tick) { Kart* o = rival_near(r, k, 0, 2500); k->looks_at = o ? o->index : -1; k->look_until = r->tick + 5; }
        float to = -k->wheels_steer;
        if (k->looks_at >= 0) {
            V3 a = k->car.pos, b = r->kart[k->looks_at].car.pos; float x = b.x - a.x, z = b.z - a.z, f = 1 / sqrtf(z * z + x * x);
            to = motor_atan(x * f, z * f) - motor_atan(k->car.ahead[0], k->car.ahead[2]); while (to > PI) to -= TURN; while (to < -PI) to += TURN;
        }
        if (k->head < to && !(to < 0)) k->head += d->head_step; else if (k->head > to && to < 0) k->head -= d->head_step;
        if (to < 0 ? k->head <= to : k->head >= to) k->head = toward(k->head, to, d->head_step);
    }
}

/* ---- Driving ---- */
static int held(const Race* r, const Kart* k, uint32_t what) { return (r->pad[k->index].held & what) != 0; }

/* How fast it may go now: its own top speed, more for whoever is behind, and more yet with a speed up. */
static void top_speed(const MotorWorld* w, Race* r, Kart* k) {
    const MotorKind* d = w->kinds[k->index];
    if (k->boosting) { k->top = 1 + k->boost_more * (1 - (k->kind == 6 ? r->mean_top : d->top)); return; }
    if (k->dip != 0) k->dip = least(k->dip + d->dip_step, 0);
    if (r->order[0] == k->index) { k->top = k->top <= d->top ? d->top : k->top + w->rules->slow_down; return; }
    float to = d->top * (1 + w->rules->by_place[k->place]);
    if (k->top < to) k->top += d->gain; else k->top = most(k->top - d->coast, to);
}

/* The sound of the tyres dies away. */
static float quiet_tyres(Kart* k, float out) { if (k->squeal > 0) { k->skid -= 0.1f; k->squeal = k->skid > 0 ? k->skid : 0; } return out; }

/* From the stick to how far the kart turns in this step. The body turns further than the way it goes, which is what makes a slide. */
static float steer(const MotorWorld* w, Race* r, Kart* k, int coasting, float stick) {
    const MotorKind* d = w->kinds[k->index]; const MotorRules* u = w->rules; float step = d->turn_step, most_turn = d->turn_most;
    if (k->speed == 0) {
        k->sliding = 0; k->steer = 0; k->skid = 0; k->squeal = 0;
        if (k->turned == 0) return 0;
        if (k->turned <= 0) { k->turned += step; k->heading -= step; if (k->turned > 0) k->turned = 0; } else { k->turned -= step; k->heading += step; if (k->turned < 0) k->turned = 0; }
        return 0;
    }
    int slide = k->speed > 0 && held(r, k, PAD_SLIDE) && !coasting && !k->boosting && !k->no_steer, loud = 0;
    if (k->turned > 0.8f * most_turn || k->turned < -(0.8f * most_turn)) k->sliding = slide;
    if (k->sliding) { loud = 1; stick *= d->slide_less; } else if (stick == 0) stick = -k->along_wall;
    float pace = fabsf(k->speed), room = 0;
    if (stick > 0) k->steer = least(k->steer + u->steer_step, stick); else if (stick < 0) k->steer = most(k->steer - u->steer_step, stick); else k->steer = k->steer <= 0 ? least(k->steer + u->steer_step, 0) : most(k->steer - u->steer_step, 0);
    if (pace <= d->top) room = d->top - pace; else pace = d->top;
    float out = pace * -(k->steer + room * stick) * d->steer; if (k->rise != 0) out *= 0.5f;
    if (r->tick < k->spin_until) { k->steer = 0; return quiet_tyres(k, 0); }
    if (!k->sliding && out == 0) { k->steer = 0; k->turned = toward(k->turned, 0, step); return quiet_tyres(k, 0); }
    if (stick != 0) {
        float hard = k->sliding ? 0.75f * d->slide_less : 0.75f;
        if (room >= hard * d->top) {    /* slow and hard over: turns by the same step every time */
            float s = k->speed < 0 ? -step : step;
            if (stick > hard && k->steer > hard) return quiet_tyres(k, -s);
            if (stick < -hard && k->steer < -hard) return quiet_tyres(k, s);
        }
    } else {
        if (k->turned == 0 || (k->turned <= 0 ? k->turned > -u->steer_step && k->steer <= u->steer_step : k->turned < u->steer_step && k->steer >= -u->steer_step)) { k->turned = 0; k->steer = 0; return quiet_tyres(k, 0); }
        stick = out;
    }
    if (coasting && k->speed > 0.9f * k->top) k->speed -= d->coast;
    float far = k->along_wall != 0 ? most_turn * 0.7f : most_turn;
    if (k->sliding) { far = d->slide_most + fabsf(d->slide_most - most_turn); step = d->slide_step; }
    far *= fabsf(stick); if (k->no_steer) far = 0;
    if (k->speed > d->top) step *= 0.75f;
    int right;                          /* which way the body is to turn */
    if (k->speed < 0) { out = -out; right = !(stick > 0); }
    else { out *= 1 - pace * d->steer_fast / d->top; right = stick == 0 ? k->turned > 0 : stick > 0; if (right ? k->turned > most_turn : k->turned < -most_turn) step = d->slide_step; }
    if (right ? k->turned > 0 : k->turned < 0) {        /* it is turned the other way: first back to the middle */
        int over = right ? k->turned > 1.2f * most_turn : k->turned < 1.2f * -most_turn;
        if (k->sliding || over) { step = d->slide_step; out = right ? step : -step; }
        k->turned += right ? -step : step; if (right ? k->turned < 0 : k->turned > 0) { k->turned = 0; k->sliding = 0; }
        return quiet_tyres(k, out);
    }
    if (right) {
        if (k->turned > -far) k->turned -= step;
        if (k->turned <= -far) { if (-(far + k->turned) < step) k->turned = -far; else k->turned += step; loud = 1; }
    } else {
        if (k->turned < far) k->turned += step;
        if (k->turned >= far) { if (k->turned - far < step) k->turned = far; else k->turned -= step; loud = 1; }
    }
    if (!loud || !k->here || k->air > 0) return quiet_tyres(k, out);
    k->squeal = 1;
    if (k->rev > u->rev_idle + (k->sliding ? 0.5f : 0.7f) * (u->rev_top - u->rev_idle)) k->rev -= w->rev_down[1].step;
    return out;
}

/* The lunge to a side that shoves another kart away. */
static void ram(const MotorWorld* w, Race* r, Kart* k) {
    const MotorKind* d = w->kinds[k->index]; int left = held(r, k, PAD_RAM_LEFT), right = held(r, k, PAD_RAM_RIGHT);
    if (k->does || k->air != 0 || k->rise != 0 || k->ramming || k->stopped || !(k->speed > 0) || r->tick < k->spin_until || left == right) {
        if (r->tick >= k->ram_until && k->ram == 0) k->ramming = 0;
        return;
    }
    k->ram = left ? d->ram : -d->ram; k->ram_part = 0; k->ram_until = r->tick + (uint32_t)(int)d->ram_time; k->ramming = 1; k->rammed = 0; k->ram_going_out = 1;
    if (k->speed > 0.5f) say(r, k, SAY_RAM, 1);
    Kart* o = rival_near(r, k, 1, 0); k->ram_at = o ? o->index : -1;
}

/* Along the ground and off the walls. */
static void roll_on(const MotorWorld* w, Race* r, Kart* k, float turn) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; float go = k->speed + k->push;
    k->along_wall = 0; k->held_by = -1;
    if (go == 0 && k->push_side == 0) {
        k->scrape = 0;
        if (k->does) { const MotorFace* f = wall_near(t, k, k->body.pos, 4 * (k->top + most(k->push, 0)), 0, MOTOR_WALLS); k->no_wall = !f; if (f) k->wall_far = reach_to(f, k->body.pos); }
        goto done;
    }
    /* The four corners. With a lunge under way they are those of what is seen, unless a wall is on that side. */
    const float *ahead = k->car.ahead, *side = k->car.right; V3 o = k->car.pos; int shoved = 0;
    if (k->ramming && t->walls[k->part][k->wall_list].at) {
        V3 n = t->walls[k->part][k->wall_list].at[k->wall_at].plane.n; float s = k->ram > 0 ? 1.0f : -1.0f;
        if (!(side[2] * s * n.z + side[0] * s * n.x < 0)) { o = k->body.pos; shoved = 1; }
    }
    V3 corner[4];
    for (int i = 0; i < 4; i++) {
        float a = i < 2 ? d->front : -d->back, s = i & 1 ? -d->half_width : d->half_width;
        corner[i] = (V3){ o.x + ahead[0] * a + side[0] * s, o.y + ahead[1] * a + side[1] * s, o.z + ahead[2] * a + side[2] * s };
    }
    ahead = k->body.ahead; side = k->body.right;
    float sign = go < 0 ? -1.0f : 1.0f; go *= sign;
    float a = go * r->reach, s = k->push_side * r->reach;
    float way[3] = { ahead[0] * sign * a + side[0] * s, ahead[1] * sign * a + side[1] * s, ahead[2] * sign * a + side[2] * s };
    V3 from = k->body.pos, to = { from.x + way[0], from.y + way[1], from.z + way[2] }, hit = { 0, 0, 0 };
    if (k->spin_until == r->tick) k->spin_until--;
    k->push_side = near_zero(k->push_side * u->push_keeps); k->push = near_zero(k->push * u->push_keeps);
    float f = 1 / sqrtf(way[1] * way[1] + way[0] * way[0] + way[2] * way[2]); way[0] *= f; way[1] *= f; way[2] *= f;
    int afresh = 0;
    if (t->id == TRACK_VOLCANO && k->body.pos.z < 20 && k->body.pos.x > -35 && k->body.pos.x < 35) {        /* across the lava: no cheating through the wall */
        afresh = 1; if (k->wrong_way && k->speed > d->top && from.x < -6 && to.x > -6) to.x = -6;
    }
    float reach = 4 * (k->top + most(k->push, 0));
    const MotorFace* wall = wall_near(t, k, to, reach, afresh, MOTOR_WALLS);
    if (wall && k->wall_list == 3) {    /* not a wall but a hint for the camera */
        if (dist2(wall->middle, to) < u->side_wall_reach) { k->look_side = u->camera_push; if (flat(side, wall->plane.n) > 0) k->look_side *= -1; }
        wall = 0; k->scrape = most(k->scrape - 0.04f, 0);
    }
    k->no_wall = !wall; if (!wall) goto moved;

    V3 n = wall->plane.n; float depth = -FLT_MAX;
    for (int i = 0; i < 4; i++) { V3 c = { corner[i].x + way[0], corner[i].y + way[1] - d->height, corner[i].z + way[2] }; float v = reach_to(wall, c); if (v > depth) depth = v; }
    float near = reach_to(wall, to); if (near != FLT_MAX) hit = (V3){ to.x + n.x * near, to.y + n.y * near, to.z + n.z * near };
    k->wall_far = near;
    float into = 1;
    if (depth <= reach && !(depth < -reach)) { if (depth > 0) depth = near < 0 ? depth - near : depth + near; into = flat(way, n); }
    if (k->fall < 0) k->fall = 0;
    int grazes = 0;
    if (into < -0.8f) {                 /* head on */
        if (depth <= 0) goto moved;
        if (go > 0.4f) {
            int hard = go > 0.75f;
            if (k->speed < 0) { if (k->rise < 0.4f * go) k->rise += 0.4f * go; hit.y = to.y + k->rise; }
            uint32_t* until = hard ? &k->no_crash_until : &k->no_bump_until;
            if (k->here && r->tick >= *until) { say(r, k, hard ? SAY_CRASH : SAY_BUMP, go); *until = r->tick + (hard ? 90 : 55); }
        }
        go *= 0.5f; k->speed *= 0.75f;
        to = (V3){ hit.x + n.x * depth, hit.y + n.y * depth, hit.z + n.z * depth };
        if (k->speed < 0.1f) k->scrape = most(k->scrape - 0.04f, 0);
        k->rev = u->rev_idle;
    } else if (into <= 0) {             /* along it */
        float slope = flat(side, n);
        if (depth <= -0.4f) { if (depth < reach) { k->stuck_until = 0; k->scraped = 0; goto moved; } }
        else {
            k->along_wall = slope; if (flat(k->car.ahead, n) < 0) grazes = 1;
            float away = turn == 0 ? slope * u->wall_turn : turn;
            if (depth > 0) to = (V3){ hit.x + n.x * depth, hit.y + n.y * depth, hit.z + n.z * depth };
            if (go > 0.75f && k->here && !k->scraped && k->no_scrape_until < r->tick) { k->scraped = 1; say(r, k, SAY_SCRAPE, go); k->no_scrape_until = r->tick + 50; k->skid = 1; }
            if (k->spin_until < r->tick) { if (away > 0) turn = turn <= 0 ? away : most(turn, away); else turn = turn > 0 ? away : least(turn, away); }
        }
        if (k->here) {
            float top = u->rev_idle + 0.7f * (u->rev_top - u->rev_idle); if (k->rev > top) k->rev = top;
            if (go >= 0.4f) { k->scrape_right = !(slope < 0); k->scrape = least(go, 1); }
        }
    } else { k->stuck_until = 0; k->scrape = most(k->scrape - 0.04f, 0); goto moved; }
    k->blown_up = 0;
    float face = flat(ahead, n);
    if (face < -0.75f) { if (k->push > 0) k->push = -k->push; } else if (face > 0.75f) { if (k->push < 0) k->push = -k->push; }
    else if (grazes && !shoved && k->speed > u->graze_speed) k->push -= k->speed * (k->spin_until >= r->tick ? d->wall_push_hit : d->wall_push);
    face = flat(side, n);
    if (face < -0.75f) { if (k->push_side > 0) k->push_side = -k->push_side; } else if (face > 0.75f && k->push_side < 0) k->push_side = -k->push_side;
moved:
    if (k->speed > 0) k->speed = go; else if (k->speed < 0) k->speed = -go;
    k->body.pos = to; k->heading += turn;
done:
    if (k->heading < -PI) k->heading += TURN; else if (k->heading > PI) k->heading -= TURN;
    k->body.ang = (V3){ k->ang_x, k->heading, k->ang_z };
}

/* On ground that is too steep the kart slides down whatever the driver does. */
static void slip(const MotorTrack* t, Race* r, Kart* k, float pace) {
    k->slips = 1; k->held_down = 0; k->air_until = r->tick + 120;
    float v; if (k->speed >= pace) return; if (k->speed > 0) v = pace; else if (k->speed >= -pace) v = -pace; else return;
    float a = t->id == TRACK_VOLCANO ? -k->heading : k->heading, x = k->body.ahead[0], z = k->body.ahead[2];
    k->push_side = (x * motor_cos(a) + z * motor_sin(a)) * v; k->push = (z * motor_cos(a) - x * motor_sin(a)) * v;
}
static void track_ground(const MotorTrack* t, Race* r, Kart* k) {
    if (t->id != TRACK_VOLCANO || k->part_next != 5) return;
    if (k->road_list != 2) { k->slips = 0; if (!k->held_down && k->air_until < r->tick) k->held_down = 1; }
    else if (!k->slips) {
        if (k->body.pos.y <= 10) { float v = least(k->speed, 0.5f); k->push_side = k->body.ahead[0] * v; k->push = k->body.ahead[2] * v; } else slip(t, r, k, 0.5f);
    }
}

/* What the original sends to the other consoles in a race over the network has less precise numbers, and it uses them itself as well. */
static float sent(float v, float parts) { return (float)(int)(parts * v) / parts; }
static void fall_in(const MotorWorld* w, Race* r, Kart* k, float ground, int more) {
    MotorBody* b = &k->body;
    b->pos = (V3){ sent(b->pos.x + b->ahead[0] * k->speed, 16), sent(b->pos.y + b->ahead[1] * k->speed, 16), sent(b->pos.z + b->ahead[2] * k->speed, 16) };
    b->ang.y = sent(b->ang.y, 256); b->ground = sent(ground, 16); k->speed = sent(k->speed, 256);
    float v = k->speed * r->reach, weight = w->track->fall[3].weight;
    k->does = DOES_FALL; k->does_until = r->tick + (uint32_t)(int)w->rules->fall_time; k->air_until = r->tick + 120; k->fall = 3; k->danger_more = more;
    k->body.vel = (V3){ k->body.ahead[0] * v, k->rise < -weight ? k->rise : -k->rise, k->body.ahead[2] * v }; k->body.weight = weight;
    k->shadow_pos.y = -10000; k->squeal = 0; say(r, k, SAY_SCREAM, 1);
}

/* What is under the kart: rolling over it, falling to it, bouncing off it, leaning with it. */
static void stand(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; float range = u->rev_top - u->rev_idle, y; int way = 0, lands = 0;
    Ground g = ground_under(t, k, k->part, k->part_next, k->road_list, k->road_at, k->ram == 0 ? k->body.pos : k->car.pos); k->road_list = g.list; k->road_at = g.at;
    V3 p = k->body.pos, hit = { p.x, k->body.ground, p.z }; k->no_ground = !g.face;
    if (g.face) {
        hit.y = p.y - reach_along(g.face, p, down);
        if (g.surface >= 0x1F4 && g.surface < 0x227) {
            way = 1; k->skid = k->scrape = 0; k->rolling = 0;
            if (t->dangers && !(k->in_danger && k->surface == g.surface)) {
                k->held_down = 0; k->air_until = r->tick + 120;
                for (int i = 0; i < t->dangers && !(k->in_danger && k->surface == g.surface); i++) for (int j = 0; j < 4; j++) if (t->danger[i].surfaces[j] == g.surface) {
                    k->in_danger = 1; k->surface = g.surface; if (t->danger[i].kind == 5) fall_in(w, r, k, hit.y, t->danger[i].more);
                    break;
                }
            }
        } else {
            k->in_danger = 0; if (!is_hit(k)) k->does = DOES_DRIVE;
            k->safe = p; k->safe_face = ((k->on_special ? 0x4000 + g.list : k->part_next * MOTOR_ROADS + g.list) << 16 | g.at) + 1;
            k->surface = g.surface; if (r->tick < k->no_crash_until) way = 1; else if (k->air > 90) way = 2;
            track_ground(t, r, k);
            if (k->carried && !k->does) { k->body.ground = hit.y; k->squash = d->squash; y = p.y; goto stood; }
            if ((g.surface == 0x227 || g.surface == 0x228) && !k->does) {       /* the lip of a jump */
                float f = flat(k->body.ahead, t->gate[k->gate].way);
                if ((f >= u->jump_cos || f <= -u->jump_cos) && k->speed >= 0.5f) { k->air_until = r->tick + 120; k->held_down = 0; k->fall = 0; k->rise = t->fall[0].jump; k->body.pos.y += k->rise; }
            }
            k->rolling = k->air <= 0 && g.surface < 0x1F4 ? fabsf(k->speed) : 0;
        }
        k->body.ground = hit.y; k->squash = d->squash; if (k->fall < 0) k->fall = 0;
        if (k->body.pos.y < hit.y) lands = 1;
    }
    if (!lands) {
        if ((k->held_down || k->air_until < r->tick) && g.face) { k->air = 0; k->rise = 0; y = hit.y; if (k->slips) lands = 2; }
        else {
            k->air += 1; k->rise -= t->fall[way].weight; y = k->body.pos.y + k->rise;
            if (g.face) { if (y < hit.y) lands = 1; else if (y > 0.2f + hit.y) { k->rev = least(k->rev + u->rev_air, u->rev_idle + 1.1f * range); k->rolling = 0; } }
        }
    }
    if (lands == 1) {
        float bounce = k->fall < 0 ? 0 : t->fall[k->fall].bounce * d->bounce; y = hit.y;
        if (k->air <= 10) { k->air = 0; k->rise = 0; if (k->slips) lands = 2; }
        else if (k->air <= 90) {
            if (k->here && (k->air > 63 || k->no_land_until < r->tick && k->speed > 0)) { k->no_land_until = r->tick + 120; say(r, k, SAY_LAND, 1); }
            k->air = 0; k->rise *= -bounce; k->squash = 2 * d->squash; if (!k->here) k->rev = least(k->rev, u->rev_idle + 0.7f * range);
        } else {
            k->air = 10; if (k->here && k->no_land_until < r->tick) { k->no_land_until = r->tick + 120; say(r, k, SAY_LAND_HARD, 1); }
            k->rise *= -(0.5f * bounce); y = hit.y = 2 + k->body.ground; k->squash = 3 * d->squash; k->rev = least(k->rev, u->rev_idle + 0.3f * range);
        }
    }
    if (lands == 2) { k->push = 0.75f * flat(k->car.ahead, g.face->plane.n); k->push_side = 0.75f * flat(k->car.right, g.face->plane.n); }
stood:
    k->body.pos.y = y; k->over_last = k->over; k->over = y - hit.y;
    if (!g.face) { k->lean_x = k->lean_z = 0; return; }
    V3 n = g.face->plane.n; float s = motor_sin(-k->heading), c = motor_cos(-k->heading), x = n.x * c + n.z * s, z = n.z * c - n.x * s, lean = motor_atan(z, sqrtf(n.y * n.y + x * x));
    if (!k->held_down && k->lean_x != 0) { if (k->lean_x >= lean) lean = most(lean, k->lean_x - d->lean_step); else lean = least(lean, k->lean_x + d->lean_step); }
    k->lean_x = lean; k->lean_y = 0; k->lean_z = motor_atan(n.y, x) - PI / 2;
}

/* Where the kart is seen: a lunge carries it aside. */
static V3 seen_at(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; const MotorKind* d = w->kinds[k->index]; V3 p = k->body.pos;
    if (!k->ramming || k->ram == 0 || k->speed < 0.1f || k->does) {
        if (k->speed <= 0 || r->tick >= k->ram_until) k->ram = k->ram_kick = k->ram_part = 0;
        return p;
    }
    float f = least(k->speed, 1) * (k->ram_part * k->ram); p = (V3){ p.x + k->body.right[0] * f, 1 + (p.y + k->body.right[1] * f), p.z + k->body.right[2] * f };
    if (!k->no_wall) {
        const MotorFace* wall = &t->walls[k->part][k->wall_list].at[k->wall_at]; float v = reach_to(wall, p);
        if (v > 0 && v != FLT_MAX) { p.x += wall->plane.n.x * v; p.z += wall->plane.n.z * v; }
    }
    Ground g = ground_under(t, 0, k->part, k->part_next, k->road_list, k->road_at, p);
    if (g.face) { p.y += g.face->plane.n.y * reach_to(g.face, p); k->body.ground = p.y; } else p.y = k->body.pos.y;
    if (k->ram_at >= 0) {
        V3 o = r->kart[k->ram_at].car.pos; float x = o.x - k->body.pos.x, z = o.z - k->body.pos.z, l = 1 / sqrtf(z * z + x * x); const float* a = k->body.ahead;
        f = fabsf((z * l * a[2] + x * l * a[0]) * k->ram_part); p = (V3){ p.x + a[0] * f, p.y + a[1] * f, p.z + a[2] * f };
    }
    if (k->air != 0 || k->rise != 0) p.y = k->body.pos.y;
    if (k->ram_hit_until < r->tick) {
        if (k->ram_going_out) { k->ram_part += d->ram_out; if (k->ram_part > 1) k->ram_going_out = 0; k->ram_kick = 0; }
        else { k->ram_part -= d->ram_in; k->ram_kick *= 0.1f; if (k->ram_part <= 0) { k->ram = k->ram_kick = 0; if (!k->rammed) k->speed += d->ram_cost; } }
    }
    return p;
}
static V3 seen_falling(const MotorKind* d, Kart* k) {
    V3 p = k->body.pos; if (!k->ramming || k->ram == 0) return p;
    float f = least(k->speed, 1) * (k->ram_part * k->ram); p = (V3){ p.x + k->body.right[0] * f, p.y + k->body.right[1] * f, p.z + k->body.right[2] * f };
    if (k->air != 0 || k->rise != 0) p.y = k->body.pos.y;
    k->ram_part -= d->ram_in; if (k->ram_part <= 0) k->ram = 0;
    return p;
}

static void eye_settle(const MotorWorld* w, Race* r, Kart* k);
/* Back on the track, where it last stood. */
static void again(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track;
    k->ang_x = k->turned = k->steer = k->speed = k->rise = k->dip = k->tilt = k->head = 0; k->fall = 0; k->rev = w->rules->rev_idle; k->loud = 1;
    k->gate = gate_near(t, k->safe); const MotorGate* g = &t->gate[k->gate];
    if (k->safe_face) { int list = (k->safe_face - 1) >> 16, at = (k->safe_face - 1) & 0xFFFF; const MotorFaces* f = list & 0x4000 ? &t->specials[list & 0x3FFF] : &t->roads[list / MOTOR_ROADS][list % MOTOR_ROADS]; k->body.pos = f->at[at].middle; }
    else k->body.pos = (V3){ g->on.x, k->safe.y, g->on.z };
    k->body.pos.y += 1; k->heading = motor_atan(g->way.x, g->way.z); k->body.ang = (V3){ 0, k->heading, 0 }; motor_axes(&k->body);
    k->in_danger = 0; k->spin_on = k->spun = k->spin_a = k->blown_up = k->spin_b = 0; k->sunk = 0; k->does = DOES_DRIVE; k->danger_more = 0; k->top = w->kinds[k->index]->top; k->stopped = k->boosting = k->carried = k->levels_camera = 0;
    k->push = k->push_side = k->lean_x = k->lean_y = k->lean_z = 0;
    place(w, k, k->body.pos, 0.02f + k->body.ground); eye_settle(w, r, k); say(r, k, SAY_AGAIN, 1);
}

static void shake_eye(Race* r, const Kart* k, int times, int every, float x) {
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) { MotorEye* e = &r->eye[i]; e->shake_on = e->shake_now = 1; e->shake_left = times; e->shake_every = every; e->shake_wait = every; e->shake = (V3){ x, 0, 0 }; }
}
static void sink(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does_until < r->tick) { again(w, r, k); return; }
    k->ang_x = toward(k->ang_x, PI / 2, 0.002f);
    k->body.pos.y -= w->track->id == TRACK_VOLCANO ? 0.006f : 0.015f;
    if (w->track->id == TRACK_VOLCANO && k->does_until - r->tick == 60) { say(r, k, SAY_LAVA, 2); shake_eye(r, k, 3, 3, 0.03f); }
    motor_axes(&k->body); place(w, k, seen_falling(w->kinds[k->index], k), -100000);
}
/* Down into the lava. */
static void fall(const MotorWorld* w, Race* r, Kart* k) {
    MotorBody* b = &k->body; const MotorRules* u = w->rules;
    if (k->does_until < r->tick) again(w, r, k);
    else if (b->pos.y < 0.2f + b->ground) {
        k->does = DOES_SINK; k->sunk = 1; sink(w, r, k); say(r, k, SAY_LAVA, 1); shake_eye(r, k, 20, 2, 0.004f);
    } else {
        V3 to = { b->pos.x + b->vel.x, b->pos.y + b->vel.y, b->pos.z + b->vel.z }; const MotorFace* wall = wall_near(w->track, k, to, 0, 1, MOTOR_WALLS - 1);
        if (wall && !(reach_to(wall, to) < -1) && b->vel.z * wall->plane.n.z + b->vel.x * wall->plane.n.x <= 0) {
            to = (V3){ b->pos.x, b->pos.y + b->vel.y, b->pos.z }; if (k->here && k->no_scrape_until < r->tick) { say(r, k, SAY_BUMP, 1); k->no_scrape_until = r->tick + 50; }
        }
        b->pos = to; b->vel.y -= b->weight; b->vel.x *= 0.99f; b->vel.z *= 0.99f;
        b->ang.x += b->ang.x < PI / 4 ? 0.02f : 0.005f; k->rev = least(k->rev + u->rev_rise_fast, u->rev_fall); k->loud = 1;
    }
    motor_axes(b);
    if (k->spin_a || k->spin_b) k->turned += k->spins_left ? w->kinds[k->index]->spin : -w->kinds[k->index]->spin;
    place(w, k, seen_falling(w->kinds[k->index], k), -100000);
}

/* Which gate of the lap comes next, the laps, and whether it goes the wrong way. */
static void laps(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; if (k->gate < 0) k->gate = gate_near(t, k->body.pos);
    int was = k->gate, found = 0; V3 p = k->body.pos; const MotorGate* g = 0;
    for (int by = -1; by < 2 && !found; by++) {
        int n = (k->gate > 0 ? k->gate : t->gates) + by; if (n >= t->gates) n -= t->gates;
        g = &t->gate[n]; if (g->d - (g->way.z * p.z + g->way.x * p.x) > g->d - (g->way.z * g->on.z + g->way.x * g->on.x)) { k->gate = n; found = 1; }
    }
    if (!found) { if (++k->gate >= t->gates) k->gate = 0; g = &t->gate[k->gate]; }
    if (!t->laps) return;
    k->to_gate = dist2(p, g->on);
    int back = 0, line = 0;
    if (was == 0) { if (k->gate >= 2) back = k->lap >= 0; else if (k->gate) k->lap_next = k->lap + 1; else line = 1; }
    else if (k->gate == 0) { if (was == 1) k->lap_next = k->lap; line = 1; }
    if (line) {
        if (side_of(t->line, p) < t->line.d) back = 1;
        else if (k->lap < k->lap_next) {
            k->shake_x_back ^= 1; k->shake_z_back ^= 1; k->lap++; int first = !(k->laps_seen >> k->lap & 1); k->laps_seen |= 1u << k->lap; k->line_crossed = 1; k->gate_most = 0;
            if (k->lap < r->laps) {
                if (!r->last_lap && k->lap == r->laps - 1) { r->last_lap = 1; say(r, k, SAY_LAST_LAP, 1); }
                if (k->here && first && k->lap > 0) {
                    if (k->lap >= 2) { uint32_t v = r->tick - k->lap_start; if (v < k->lap_best) k->lap_best = v; } else k->lap_best = r->tick - r->start;
                    k->lap_start = r->tick; say(r, k, SAY_LAP, (float)k->lap);
                }
            } else if (!k->finished) { k->finished = 1; say(r, k, SAY_FINISH, 1); }
        }
    }
    if (back && k->lap >= k->lap_next) { k->gate_most = 0; k->lap--; k->line_crossed = 1; }
    if (k->here) {
        float f = flat(k->body.ahead, g->way);
        if (!k->wrong_way) { if (k->wrong_way_at < r->tick) { k->wrong_way_at = r->tick + (uint32_t)(int)w->rules->wrong_way_time; if (f <= -PI / 4) { k->wrong_way = 1; say(r, k, SAY_WRONG_WAY, 1); } } }
        else if (f >= PI / 4) k->wrong_way = 0;
    }
    if (k->gate_most < k->gate) k->gate_most = k->gate;
}

/* Off the gas, on the gas, on the brake: speed, the engine's note and how the body rocks. Returns whether it is only rolling. */
static int pedals(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; const MotorRev *up = w->rev_up, *off = w->rev_down; int coasting = 0;
    while (k->rev > up->to) up++;
    while (k->rev < off->to) off++;
    if (k->wait != 0) {
        k->wait -= 1; k->rev = most(k->rev - w->rev_down[1].step, u->rev_idle); k->loud = least(k->loud + u->loud_up, 1);
        if (k->wait <= 0) { k->wait = 0; return 0; }
        if (!k->rock_ahead) {
            k->rock += d->rock_step; float to = k->rock_hard ? -d->rock_back : 0; if (k->rock > to) { k->rock = to; k->rock_ahead = 1; k->rock_hard = 0; }
        } else {
            k->rock -= d->rock_step; float to = k->rock_hard ? -d->rock_ahead : 0; if (k->rock < to) { k->rock = to; k->rock_ahead = 0; k->rock_hard = 0; }
        }
        return 0;
    }
    int brake = held(r, k, PAD_BRAKE), gas = held(r, k, PAD_GAS);
    if (!brake && !gas) {
        k->rev = most(k->rev - off->step, u->rev_idle); k->loud = least(k->loud + u->loud_up, 1);
        if (k->speed >= -0.05f && k->speed <= 0.05f) { k->speed = 0; k->wait = d->wait; }
        else if (k->speed > 0) { k->speed -= d->coast; k->rock = least(k->rock + d->rock_step, -d->rock_back); coasting = 1; k->rock_ahead = !(k->rock < 0); }
        else { k->speed += d->coast; k->rock = most(k->rock - d->rock_step, -d->rock_ahead); k->rock_ahead = !(k->rock < 0); }
    } else if (!brake) {
        if (k->speed == 0) { k->reversing = 0; k->rock_ahead = 1; if (k->skid < 0.1f && k->no_start_until < r->tick) { say(r, k, SAY_START, 1); k->no_start_until = r->tick + 25; } }
        if (k->speed < 0.4f) k->speed += d->gain;
        k->speed += d->gain; if (k->boosting) k->speed += d->gain * k->boost_gain;
        if (k->reversing) {
            k->rev = most(k->rev - off->step, u->rev_idle); k->loud = least(k->loud + u->loud_up, 1); k->rock_ahead = 1; k->rock_hard = 1;
            if (k->speed >= 0) { k->speed = 0; k->wait = d->wait; }
            k->rock -= d->rock_step; if (k->rock < -d->rock_ahead) { k->rock = -d->rock_ahead; k->rock_ahead = 0; }
        } else {
            if (!k->rock_ahead) k->rock = least(k->rock + d->rock_step, 0); else { k->rock -= d->rock_step; if (k->rock < -d->rock_ahead) { k->rock = -d->rock_ahead; k->rock_ahead = 0; } }
            k->rev = least(k->rev + up->step, u->rev_top); if (k->rev > u->loud_from) k->loud = most(k->loud - u->loud_down, u->loud_least);
        }
    } else {
        if (k->speed == 0) { k->reversing = 1; if (k->skid < 0.1f && k->no_start_until < r->tick) { say(r, k, SAY_START, 1); k->no_start_until = r->tick + 25; } }
        if (!k->slips || k->held_down) {
            k->speed += d->brake;
            if (!k->reversing) { k->rock_hard = 1; if (k->speed <= 0) { k->speed = 0; k->wait = d->wait; } }
            k->rock = least(k->rock + d->rock_step, -d->rock_back);
        }
        k->loud = least(k->loud + u->loud_up, 1);
        if (k->speed < 0) k->rev = least(k->rev + up->step, u->rev_back); else k->rev = most(k->rev - off->step, u->rev_idle);
    }
    top_speed(w, r, k);
    if (k->speed < d->top_back) k->speed = d->top_back;
    if (k->speed > k->top) k->speed = k->top;
    return coasting;
}

void motor_drive(const MotorWorld* w, Race* r, Kart* k) {
    k->looks_back = !is_hit(k) && held(r, k, PAD_LOOK_BACK);
    if (k->does == DOES_FALL) { fall(w, r, k); return; }
    if (k->does == DOES_SINK) { sink(w, r, k); return; }
    int coasting = pedals(w, r, k); const MotorKind* d = w->kinds[k->index]; float stick = r->pad[k->index].steer;
    shake(d, k);
    k->turn = steer(w, r, k, coasting, stick);
    wheels_and_body(w, r, k, stick);
    ram(w, r, k);
    k->part_next = part_at(w->track, k->body.pos, k->part);
    if (k->part_next < 0) { again(w, r, k); k->part_next = most(part_at(w->track, k->body.pos, k->part), 0); }
    roll_on(w, r, k, k->turn);
    stand(w, r, k);
    k->part = k->part_next;
    motor_axes(&k->body);
    V3 p = seen_at(w, r, k); place(w, k, p, 0.02f + k->body.ground);
    laps(w, r, k);
}

/* ---- The camera ---- */
static float wrap(float a) { if (a > PI) a -= TURN; if (a < -PI) a += TURN; return a; }
static void eye_settle(const MotorWorld* w, Race* r, Kart* k) {
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) { r->eye[i].seen_x = w->camera[3] + k->body.ang.x; r->eye[i].seen_y = w->camera[4] + k->body.ang.y; }
}
void motor_look(const MotorWorld* w, Race* r, MotorEye* e) {
    const float* c = w->camera; Kart* k = &r->kart[e->kart]; const MotorBody* b = &k->body; float x = wrap(c[3]), y = c[4] + b->ang.y, lean = wrap(k->car.ang.x);
    if (k->looks_back) y += PI;
    if (e->was_back != k->looks_back) e->was_back = k->looks_back;
    else if (lean > 0.36f || lean < -0.18f || e->seen_x != x) x = toward(e->seen_x, x, w->rules->camera_follow);
    e->seen_x = x; e->seen_y = y; e->ang = (V3){ x, y, c[5] };
    V3 a = e->ang;
    if (e->shake_on) {
        if (e->shake_now) { a.x += e->shake.x; a.y += e->shake.y; }
        if (--e->shake_wait <= 0) { if (!e->shake_now && --e->shake_left == 0) e->shake_on = 0; else { e->shake_wait = e->shake_every; e->shake_now ^= 1; } }
    }
    axes(a, e->right, e->up, e->ahead);
    float z = k->looks_back ? -c[2] : c[2];
    e->pos.x = b->pos.x + (c[1] * b->up[0] + c[0] * b->right[0] + z * b->ahead[0]);
    e->pos.y = k->carried ? b->ground + c[1] : b->pos.y + (c[1] * b->up[1] + c[0] * b->right[1] + z * b->ahead[1]);
    e->pos.z = b->pos.z + (c[1] * b->up[2] + c[0] * b->right[2] + z * b->ahead[2]);
}

/* ---- The race ---- */
void motor_place(const MotorWorld* w, Race* r, int i, V3 at, float heading) {
    Kart* k = &r->kart[i]; memset(k, 0, sizeof *k); const MotorKind* d = w->kinds[i];
    k->index = i; k->body.pos = k->safe = at; k->body.ang.y = k->heading = heading; k->body.ground = at.y; k->body.size = k->driver.size = k->car.size = (V3){ 1, 1, 1 };
    k->part = k->part_next = part_at(w->track, at, -1); if (k->part < 0) k->part = k->part_next = 0;
    k->fall = -1; k->held_by = k->ram_at = k->looks_at = -1; k->lap = -1; k->gate = -1; k->held_down = 1; k->top = d->top; k->rev = w->rules->rev_idle; k->loud = 1; k->place = i;
    motor_axes(&k->body); place(w, k, at, 0.02f + at.y);
}
void motor_step(const MotorWorld* w, Race* r) {
    r->tick++; r->said_count = 0;
    for (int i = 0; i < r->count; i++) motor_drive(w, r, &r->kart[i]);
    for (int i = 0; i < r->views; i++) motor_look(w, r, &r->eye[i]);
}
