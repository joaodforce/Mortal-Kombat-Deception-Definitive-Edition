/* Motor Kombat's race: see motor.h. */
#include "motorown.h"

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
static int in_part(const MotorBounds* b, V3 p, float slack) { return !(p.x < b->x0 - slack) && p.x <= slack + b->x1 && !(p.z < b->z0 - slack) && p.z <= slack + b->z1; }
int motor_part(const MotorTrack* t, V3 p, int part) {
    if (part >= 0) {
        if (in_part(&t->bounds[part], p, 0.5f)) return part;
        for (int by = 1; by >= -1; by -= 2) { int n = (part > 0 ? part : t->parts) + by; if (n >= t->parts) n -= t->parts; if (in_part(&t->bounds[n], p, 0)) return n; }
    }
    for (int i = 0; i < t->parts; i++) if (in_part(&t->bounds[i], p, 0)) return i;
    return -1;
}

static const V3 down = { 0, -1, 0 };
static const MotorFace* nearest_ground(MotorFaces f, V3 p, int* at) {
    const MotorFace* found = 0; float best = FLT_MAX;
    for (int i = 0; i < f.count; i++) { float d = fabsf(reach_along(&f.at[i], p, down)); if (d < best && over_face(&f.at[i], p, 0.075f)) { best = d; found = &f.at[i]; *at = i; } }
    return found;
}
/* The faces before and after one in its list are its neighbours: two each way. */
static int beside_face(int at, int by, int count) { int n = (at >= 2 ? at : count) + by; return n >= count ? n - count : n; }

/* What is under a point. A kart that has just been somewhere is looked for there first. */
Ground motor_ground(const MotorTrack* t, Kart* k, int part, int next, int list, int at, V3 p) {
    int special = k && k->on_special; MotorFaces f = { 0, 0 };
    if (special) { if (!k->given_up) f = t->specials[list]; } else if (part == next) f = t->roads[part][list];
    if (f.at) {
        int surface = special ? list + 0x1F4 : list + 1;
        if (at < f.count && over_face(&f.at[at], p, 0.075f)) return (Ground){ &f.at[at], surface, list, at };
        if (f.count >= 3) for (int by = 2; by >= -2; by--) { if (!by) continue; int n = beside_face(at, by, f.count); if (over_face(&f.at[n], p, 0.075f)) return (Ground){ &f.at[n], surface, list, n }; }
    }
    Ground g = { 0, -1, 0, 0 };
    const MotorLeap* z = k ? motor_leap(t, k->part_next) : 0;
    for (int s = 0; s < MOTOR_SPECIALS; s++) if (t->specials[s].at && (k || s + 0x1F4 == 0x227 || s + 0x1F4 == 0x228) && (g.face = nearest_ground(t->specials[s], p, &g.at))) {
        int is = s + 0x1F4; if (k && k->over_pit && t->id == TRACK_DESERT && (is == 0x21C || is == 0x213 || is == 0x214)) k->near_pit = 1;
        /* Over a chasm the ground that is the bottom counts only once it is lost, and what is open only while it leaps. */
        if (z && !k->flies && (is == z->open || t->id == TRACK_DESERT && is == z->bottom && !(p.y <= 0))) continue;
        if (z && k->flies && !k->landed && is == z->bottom) continue;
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
const MotorFace* motor_wall(const MotorTrack* t, int part, int next, int* list, int* at, V3 to, float reach, MotorSearch how) {
    if (how.pits) how.lists = t->pits;
    if (!how.afresh && !how.pits && part == next) {
        MotorFaces f = t->walls[part][*list];
        if (f.at && *at < f.count) {
            if (over_face(&f.at[*at], to, how.slack)) { float d = reach_to(&f.at[*at], to); if (d < reach && d > -reach) return &f.at[*at]; }
            if (f.count >= 3) for (int by = 2; by >= -2; by--) {
                if (!by) continue;
                int n = beside_face(*at, by, f.count); if (!over_face(&f.at[n], to, how.slack)) continue;
                float d = reach_to(&f.at[n], to); if (d <= reach && d >= -reach) { *at = n; return &f.at[n]; }
            }
        }
    }
    const MotorFace* found = 0; float best = FLT_MAX; *list = *at = 0;
    for (int l = 0; l < how.lists; l++) {
        MotorFaces f = how.pits ? t->pit[l] : t->walls[next][l];
        for (int i = 0; i < f.count; i++) {
            if (!(dist2(to, f.at[i].middle) <= 1600)) continue;
            float d = reach_to(&f.at[i], to); int over = over_face(&f.at[i], to, how.slack);
            if (how.from) { if (!(d < 0) && !(reach_to(&f.at[i], *how.from) < 0)) continue; over |= over_face(&f.at[i], *how.from, how.slack); }
            d = fabsf(d); if (d <= best && over) { best = d; found = &f.at[i]; *list = l; *at = i; }
        }
    }
    return found;
}
const MotorFace* motor_wall_near(const MotorTrack* t, Kart* k, V3 to, float reach, MotorSearch how) { return motor_wall(t, k->part, k->part_next, &k->wall_list, &k->wall_at, to, reach, how); }

int motor_gate_near(const MotorTrack* t, V3 p) {
    int found = -2; float best = FLT_MAX;
    for (int i = 0; i < t->gates; i++) { float d = dist2(t->gate[i].at, p); if (d < best) { best = d; found = i; } }
    return found;
}

/* ---- A kart as it is seen ---- */
/* Something has happened to it that the driver can do nothing about. */
static int is_hit(const Kart* k) { return k->sunk || k->driver_sunk || k->rides || k->flattened || k->off_rails || k->spin_on || k->pushed || k->spin_a || k->blown_up || k->spin_b || k->wades || k->shocked || k->burns; }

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
void motor_put(const MotorWorld* w, Kart* k, V3 at, float shadow) {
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
    if (k->lost_ground) { k->sways = 1; k->over = 0.1f + k->over_last; }
    if (!k->sways) { if (k->rise == 0) return; k->sways = k->rise > 0 ? 1 : 2; }
    if (k->over == 0 && k->over_last == 0) {
        k->body_up *= 0.7f; if (k->body_up > -0.0001f && k->body_up < 0.0001f) { k->body_up = 0; k->sways = 0; }
        return;
    }
    if (k->sways == 1 && k->over < k->over_last && k->over < -5 * k->rise) k->sways = 2;
    if (k->sways != 1 && k->over > k->over_last) k->sways = 1;
    if (k->sways == 1) k->body_up = least(k->body_up + k->squash, d->uAC); else k->body_up = most(k->body_up - 2 * k->squash, -d->uAC);
}

void motor_wheels(const MotorWorld* w, Kart* k, float stick) {
    const MotorKind* d = w->kinds[k->index];
    springs(d, k);
    k->wheel += k->speed * d->wheel_turn; if (k->wheel > TURN) k->wheel -= TURN; if (k->wheel < -TURN) k->wheel += TURN;
    if (stick > 0) k->wheels_steer = least(k->wheels_steer + d->steer_step, stick); else if (stick < 0) k->wheels_steer = most(k->wheels_steer - d->steer_step, stick); else k->wheels_steer = k->wheels_steer <= 0 ? least(k->wheels_steer + d->steer_step, 0) : most(k->wheels_steer - d->steer_step, 0);
}

/* The driver leans into the bend. */
void motor_leans(const MotorWorld* w, Race* r, Kart* k) {
    const MotorKind* d = w->kinds[k->index];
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
float motor_steer(const MotorWorld* w, Race* r, Kart* k, int coasting, float stick) {
    const MotorKind* d = w->kinds[k->index]; const MotorRules* u = w->rules; float step = d->turn_step, most_turn = d->turn_most; k->stick = stick;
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
static void ram(const MotorWorld* w, Race* r, Kart* k, int left, int right) {
    const MotorKind* d = w->kinds[k->index];
    if (k->does || k->air != 0 || k->rise != 0 || k->ramming || k->shielded || !(k->speed > 0) || r->tick < k->spin_until || left == right) {
        if (r->tick >= k->ram_until && k->ram == 0) k->ramming = 0;
        return;
    }
    k->ram = left ? d->ram : -d->ram; k->ram_part = 0; k->ram_until = r->tick + (uint32_t)(int)d->ram_time; k->ramming = 1; k->rammed = 0; k->ram_going_out = 1;
    if (k->speed > 0.5f) say(r, k, SAY_RAM, 1);
    Kart* o = rival_near(r, k, 1, 0); k->ram_at = o ? o->index : -1;
}

/* What has been blown up jumps off a wall. */
static void bounces(const MotorTrack* t, Race* r, Kart* k, V3 to, V3* hit) {
    float up = 9 * t->fall[k->fall].weight; if (k->rise < up) k->rise += up; hit->y = to.y + k->rise; k->air_until = r->tick + 120;
}

/* Along the ground and off the walls. */
static void roll_on(const MotorWorld* w, Race* r, Kart* k, float turn) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; float go = k->speed + k->push;
    const Kart* by = k->held_until >= r->tick && k->held_by >= 0 && k->held_by != k->index ? &r->kart[k->held_by] : 0;       /* a lunge has caught it, and takes it along */
    k->along_wall = 0; if (!by && k->held_until >= r->tick) k->held_until = 0; if (by) go = least(by->speed, 1) + by->push; else k->held_by = -1;
    if (go == 0 && k->push_side == 0) {
        k->scrape = 0; k->scraping = 0;
        if (k->does) { const MotorFace* f = motor_wall_near(t, k, k->body.pos, 4 * (k->top + most(k->push, 0)), (MotorSearch){ .lists = MOTOR_WALLS }); k->no_wall = !f; if (f) k->wall_far = reach_to(f, k->body.pos); }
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
    float body_ahead[3], body_side[3]; memcpy(body_ahead, k->body.ahead, 12); memcpy(body_side, k->body.right, 12); ahead = body_ahead; side = body_side;
    float way[3]; V3 from = k->body.pos, to, hit = { 0, 0, 0 };
    if (by && r->tick < k->held_until) {
        float f = k->here ? 0.5f : 1; const float *b = by->car.ahead, *c = by->car.right; to = (V3){ by->car.pos.x + k->held_off.x * f, by->car.pos.y + k->held_off.y * f, by->car.pos.z + k->held_off.z * f };
        memcpy(way, b, 12);
        if (by->index >= k->index) {    /* which has yet to move in this step */
            float a = least(go * r->reach, 1.75f), s = least(by->push_side * r->reach, 1.75f); from = to;
            for (int i = 0; i < 3; i++) way[i] = b[i] * a + c[i] * s;
            to = (V3){ to.x + way[0], to.y + way[1], to.z + way[2] };
        }
        goto going;
    }
    if (by) {                           /* and lets it go */
        go = least(by->speed + k->push, 1.75f); k->heading = k->body.ang.y = by->heading;
        if (ahead[2] * by->body.ahead[2] + ahead[0] * by->body.ahead[0] < 0) {
            k->body.ang.y += PI; k->heading += PI; if (k->speed > 0) k->speed = -k->speed;
            by = 0; k->push_side = -k->push_side; k->push = -k->push;
        }
        motor_axes(&k->body);
    }
    float sign = go < 0 ? -1.0f : 1.0f; go *= sign;
    float a = go * r->reach, s = k->push_side * r->reach;
    for (int i = 0; i < 3; i++) way[i] = ahead[i] * sign * a + side[i] * s;
    to = (V3){ from.x + way[0], from.y + way[1], from.z + way[2] };
    if (k->spin_until == r->tick) k->spin_until--;
    { float keeps = k->does == DOES_SPIN ? u->push_keeps_spun : u->push_keeps; k->push_side = near_zero(k->push_side * keeps); k->push = near_zero(k->push * keeps); }
going:;
    float f = 1 / sqrtf(way[1] * way[1] + way[0] * way[0] + way[2] * way[2]); way[0] *= f; way[1] *= f; way[2] *= f;
    MotorStep step = { way, from, &to, go, turn, { .lists = MOTOR_WALLS } }; motor_beside(w, r, k, &step); go = step.go;
    if (k->does == DOES_LEAP) goto moved;
    float reach = 4 * (k->top + most(k->push, 0));
    const MotorFace* wall = motor_wall_near(t, k, to, reach, step.how);
    if (wall && k->wall_list == 3 && k->hems != 1) {    /* not a wall but a hint for the camera */
        if (dist2(wall->middle, to) < u->side_wall_reach) { k->look_side = u->camera_push; if (flat(side, wall->plane.n) > 0) k->look_side *= -1; }
        wall = 0; k->scrape = most(k->scrape - 0.04f, 0); k->scraping = 0;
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
        if (k->blown_up) bounces(t, r, k, to, &hit);
        else if (go > 0.4f) {
            int hard = go > 0.75f;
            if (k->speed < 0) { if (k->rise < 0.4f * go) k->rise += 0.4f * go; hit.y = to.y + k->rise; }
            uint32_t* until = hard ? &k->no_crash_until : &k->no_bump_until;
            if (k->here && r->tick >= *until) { say(r, k, hard ? SAY_CRASH : SAY_BUMP, go); *until = r->tick + (hard ? 90 : 55); }
            say(r, k, SAY_WALL, go);
        }
        go *= 0.5f; k->speed *= 0.75f;
        if (!k->here) {                 /* one of the computer's that has been against walls for a while may have lost its way */
            if (!k->stuck_until) { if (n.z * t->gate[k->gate].way.z + n.x * t->gate[k->gate].way.x < 0.85f) k->stuck_until = r->tick + 360; }
            else if (k->stuck_until < r->tick) { k->stuck_until = 0; k->gate = motor_gate_near(t, k->body.pos); }
        }
        to = (V3){ hit.x + n.x * depth, hit.y + n.y * depth, hit.z + n.z * depth };
        if (k->speed < 0.1f) { k->scrape = most(k->scrape - 0.04f, 0); k->scraping = 0; }
        k->rev = u->rev_idle;
    } else if (into <= 0) {             /* along it */
        float slope = flat(side, n);
        if (depth <= -0.4f) { if (depth < reach) { k->stuck_until = 0; k->scraped = 0; goto moved; } }
        else {
            k->along_wall = slope; if (flat(k->car.ahead, n) < 0) grazes = 1;
            float away = turn == 0 ? slope * u->wall_turn : turn; if (k->blown_up) bounces(t, r, k, to, &hit);
            if (depth > 0) to = (V3){ hit.x + n.x * depth, hit.y + n.y * depth, hit.z + n.z * depth };
            if (go > 0.75f && k->here && !k->scraped && k->no_scrape_until < r->tick) { k->scraped = 1; say(r, k, SAY_SCRAPE, go); k->no_scrape_until = r->tick + 50; k->skid = 1; }
            if (k->spin_until < r->tick) { if (away > 0) turn = turn <= 0 ? away : most(turn, away); else turn = turn > 0 ? away : least(turn, away); }
        }
        if (k->here) {
            float top = u->rev_idle + 0.7f * (u->rev_top - u->rev_idle); if (k->rev > top) k->rev = top;
            if (go >= 0.4f) { k->scrape_right = !(slope < 0); k->scrape = least(go, 1); k->scraping = 1; }
        }
    } else { k->stuck_until = 0; k->scrape = most(k->scrape - 0.04f, 0); k->scraping = 0; goto moved; }
    k->blown_up = 0;
    float face = flat(ahead, n);
    if (face < -0.75f) { if (k->push > 0) k->push = -k->push; } else if (face > 0.75f) { if (k->push < 0) k->push = -k->push; }
    else if (grazes && !shoved && k->speed > u->graze_speed) k->push -= k->speed * (k->spin_until >= r->tick ? d->wall_push_hit : d->wall_push);
    face = flat(side, n);
    if (face < -0.75f) { if (k->push_side > 0) k->push_side = -k->push_side; } else if (face > 0.75f && k->push_side < 0) k->push_side = -k->push_side;
moved:
    if (!by || k->spin_until < r->tick) { if (k->speed > 0) k->speed = go; else if (k->speed < 0) k->speed = go = -go; else go = fabsf(k->push_side); }
    if (by && r->tick >= k->held_until) k->speed = go;
    k->body.pos = to; k->heading += turn;
done:
    if (k->heading < -PI) k->heading += TURN; else if (k->heading > PI) k->heading -= TURN;
    k->body.ang = (V3){ k->ang_x, k->heading, k->ang_z };
}

/* What the original sends to the other consoles in a race over the network has less precise numbers, and it uses them itself as well. */
static float sent(float v, float parts) { return (float)(int)(parts * v) / parts; }
static void films(const MotorWorld* w, Race* r, const Kart* k);
/* Over the jungle's rivers and the ice the car and its driver part. */
static int falls_apart(const MotorTrack* t) { return t->id == TRACK_LINKUEI || t->id == TRACK_JUNGLE; }
void motor_fall_in(const MotorWorld* w, Race* r, Kart* k, float ground, int more, int told) {
    MotorBody* b = &k->body;
    if (told) {
    b->pos = (V3){ sent(b->pos.x + b->ahead[0] * k->speed, 16), sent(b->pos.y + b->ahead[1] * k->speed, 16), sent(b->pos.z + b->ahead[2] * k->speed, 16) };
    b->ang.y = sent(b->ang.y, 256); b->ground = sent(ground, 16); k->speed = sent(k->speed, 256);
    }
    float v = k->speed * r->reach, weight = w->track->fall[3].weight;
    k->does = DOES_FALL; k->does_until = r->tick + (uint32_t)(int)w->rules->fall_time; k->air_until = r->tick + 120; k->fall = 3; k->danger_more = more;
    if (falls_apart(w->track)) {
        k->car.vel = (V3){ b->ahead[0] * v, b->ahead[1] * v, b->ahead[2] * v }; k->car.weight = 0.02f;
        k->driver.vel = (V3){ k->car.vel.x * 0.5f, k->car.vel.y * 0.5f, k->car.vel.z * 0.5f }; k->driver.weight = 0.65f * k->car.weight; motor_axes(&k->driver);
    } else { b->vel = (V3){ b->ahead[0] * v, k->rise < -weight ? k->rise : -k->rise, b->ahead[2] * v }; b->weight = weight; }
    k->shadow_pos.y = -10000; k->squeal = 0; say(r, k, SAY_SCREAM, 1); if (told && w->track->id == TRACK_DESERT) say(r, k, SAY_DIES, 2);
    if (k->here) films(w, r, k);
}

/* What is under the kart: rolling over it, falling to it, bouncing off it, leaning with it. */
static void stand(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; float range = u->rev_top - u->rev_idle, y; int way = 0, lands = 0;
    Ground g = motor_ground(t, k, k->part, k->part_next, k->road_list, k->road_at, k->ram == 0 ? k->body.pos : k->car.pos); k->road_list = g.list; k->road_at = g.at;
    V3 p = k->body.pos, hit = { p.x, k->body.ground, p.z }; k->no_ground = !g.face;
    if (g.face) {
        hit.y = p.y - reach_along(g.face, p, down);
        if (g.surface >= 0x1F4 && g.surface < 0x227) {
            way = 1; k->skid = k->scrape = 0; k->rolling = 0; k->scraping = 0;
            way = motor_over(w, r, k, g.surface, p.y - hit.y, &hit.y);
        } else {
            k->in_danger = k->flies = k->given_up = k->landed = k->lost_ground = 0; if (!is_hit(k)) k->does = DOES_DRIVE;
            k->safe = p; k->safe_face = ((k->on_special ? 0x4000 + g.list : k->part_next * MOTOR_ROADS + g.list) << 16 | g.at) + 1;
            k->surface = g.surface; if (r->tick < k->no_crash_until) way = 1; else if (k->air > 90) way = 2;
            motor_under(w, r, k);
            if (k->carried && !k->does) { k->body.ground = hit.y; k->squash = d->squash; y = p.y; goto stood; }
            if ((g.surface == 0x227 || g.surface == 0x228) && !k->does) {       /* the lip of a jump */
                float f = flat(k->body.ahead, t->gate[k->gate].way);
                if ((f >= u->jump_cos || f <= -u->jump_cos) && k->speed >= 0.5f) { k->air_until = r->tick + 120; k->held_down = 0; k->fall = 0; k->rise = k->glide = t->fall[0].jump; k->body.pos.y += k->rise; }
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
        float bounce = k->fall < 0 ? 0 : (k->fall == FALL_LEAP ? w->leap[2] : t->fall[k->fall].bounce) * d->bounce; y = hit.y; const MotorLeap* z = k->landed ? motor_leap(t, k->part_next) : 0;
        if (k->flies || z && g.surface != z->across) ;
        else if (k->air <= 10) { k->air = 0; k->rise = 0; if (k->slips) lands = 2; }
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
    if (k->does == DOES_LEAP && !(lean < 0 && k->lean_x < 0)) lean = 0;
    if (k->slips && (t->id == TRACK_MOTORTOWN || t->id == TRACK_JUNGLE || t->id == TRACK_DESERT)) return;
    k->lean_x = lean; k->lean_y = 0; k->lean_z = motor_atan(n.y, x) - PI / 2;
}

/* Where the kart is seen: a lunge carries it aside. */
V3 motor_seen_at(const MotorWorld* w, Race* r, Kart* k) {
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
    Ground g = motor_ground(t, 0, k->part, k->part_next, k->road_list, k->road_at, p);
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
V3 motor_seen_falling(const MotorKind* d, Kart* k) {
    V3 p = k->body.pos; if (!k->ramming || k->ram == 0) return p;
    float f = least(k->speed, 1) * (k->ram_part * k->ram); p = (V3){ p.x + k->body.right[0] * f, p.y + k->body.right[1] * f, p.z + k->body.right[2] * f };
    if (k->air != 0 || k->rise != 0) p.y = k->body.pos.y;
    k->ram_part -= d->ram_in; if (k->ram_part <= 0) k->ram = 0;
    return p;
}

const MotorFace* motor_last_face(const MotorTrack* t, const Kart* k) {
    if (!k->safe_face) return 0;
    int list = (k->safe_face - 1) >> 16, at = (k->safe_face - 1) & 0xFFFF; return &(list & 0x4000 ? &t->specials[list & 0x3FFF] : &t->roads[list / MOTOR_ROADS][list % MOTOR_ROADS])->at[at];
}
/* Back on the track, where it last stood. */
void motor_again(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track;
    k->ang_x = k->turned = k->steer = k->speed = k->rise = k->dip = k->tilt = k->head = 0; k->fall = 0; k->rev = w->rules->rev_idle; k->loud = 1;
    const MotorLeap* z = k->flies ? motor_leap(t, k->part_next) : 0; MotorFaces far = z ? t->specials[z->across - 0x1F4] : (MotorFaces){ 0, 0 }; const MotorFace* last = 0; const MotorSpot* spot = 0;
    if (!far.at && t->id == TRACK_DESERT) {     /* it has places of its own for that */
        int list = k->part_next > 0 && k->part_next < 4 ? POSTS_BACK : k->part_next == 9 ? POSTS_BACK_TOO : -1; float best = FLT_MAX;
        for (int i = 0; list >= 0 && i < t->posts[list]; i++) { float d = dist2(t->post[list][i].at, k->body.pos); if (d <= best) { best = d; spot = &t->post[list][i]; } }
    }
    if (spot) { k->safe = spot->at; k->safe_face = 0; }
    k->gate = motor_gate_near(t, far.at ? far.at->middle : k->safe); const MotorGate* g = &t->gate[k->gate];
    if (far.at) k->body.pos = (V3){ g->on.x, far.at->middle.y, g->on.z };       /* over there */
    else if (spot) k->body.pos = spot->at;
    else if ((last = motor_last_face(t, k))) k->body.pos = last->middle;
    else k->body.pos = (V3){ g->on.x, k->safe.y, g->on.z };
    k->body.pos.y += 1; k->heading = motor_atan(g->way.x, g->way.z); k->body.ang = (V3){ 0, k->heading, 0 }; motor_axes(&k->body);
    k->in_danger = 0; k->spin_on = k->pushed = k->spin_a = k->blown_up = k->spin_b = 0; k->sunk = k->driver_sunk = k->rides = k->flattened = k->off_rails = k->flies = k->in_pit = 0; k->glide = 0; k->car.size = k->driver.size = (V3){ 1, 1, 1 }; k->does = DOES_DRIVE; k->danger_more = 0; k->top = w->kinds[k->index]->top; k->shielded = k->hidden = k->boosting = k->carried = k->levels_camera = k->stops_boost = k->vomits = k->fans = k->strikes = k->no_steer = 0;
    k->push = k->push_side = k->lean_x = k->lean_y = k->lean_z = 0;
    motor_put(w, k, k->body.pos, 0.02f + k->body.ground); motor_boost_ends(w, r, k); motor_fire(w, r, k, WEAPON_SHIELD); say(r, k, SAY_AGAIN, 1);
}

void motor_shake(Race* r, const Kart* k, int times, int every, float x) {
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) { MotorEye* e = &r->eye[i]; e->shake_on = e->shake_now = 1; e->shake_left = times; e->shake_every = every; e->shake_wait = every; e->shake = (V3){ x, 0, 0 }; }
}
static void sink(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does_until < r->tick) { motor_again(w, r, k); return; }
    k->ang_x = toward(k->ang_x, PI / 2, 0.002f);
    k->body.pos.y -= w->track->id == TRACK_VOLCANO ? 0.006f : 0.015f;
    if (w->track->id == TRACK_VOLCANO && k->does_until - r->tick == 60) { say(r, k, SAY_LAVA, 2); motor_shake(r, k, 3, 3, 0.03f); }
    motor_axes(&k->body); motor_put(w, k, motor_seen_falling(w->kinds[k->index], k), -100000);
}
/* Down into the lava. */
static int drops(const MotorWorld* w, Kart* k, MotorBody* b) {        /* returns whether it has hit a wall */
    V3 to = { b->pos.x + b->vel.x, b->pos.y + b->vel.y, b->pos.z + b->vel.z }; int hit = 0;
    const MotorFace* wall = motor_wall_near(w->track, k, to, 0, (MotorSearch){ .afresh = 1, .lists = MOTOR_WALLS - 1, .pits = k->in_pit });
    if (wall && !(reach_to(wall, to) < -1) && b->vel.z * wall->plane.n.z + b->vel.x * wall->plane.n.x <= 0) { to = (V3){ b->pos.x, b->pos.y + b->vel.y, b->pos.z }; hit = 1; }
    b->pos = to; b->vel.y -= b->weight; b->vel.x *= 0.99f; b->vel.z *= 0.99f; return hit;
}
static void fall(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; int apart = falls_apart(w->track); MotorBody* b = apart ? &k->car : &k->body; float deep = 0.2f + k->body.ground;
    if (k->does_until < r->tick) motor_again(w, r, k);
    else if (b->pos.y < deep && k->sunk) {
        b->pos.y -= 0.015f;
        if (!(k->driver.pos.y < deep)) drops(w, k, &k->driver); else { k->driver.pos.y -= 0.015f; if (!k->driver_sunk) { k->driver_sunk = 1; say(r, k, SAY_LAVA, 3); } }
    } else if (b->pos.y < deep && k->danger_more == 7) {
        k->sunk = 1; if (w->track->id == TRACK_VOLCANO) { k->does = DOES_SINK; sink(w, r, k); motor_shake(r, k, 20, 2, 0.004f); }
        say(r, k, SAY_LAVA, 1);
    } else {
        if (drops(w, k, b) && k->here && k->no_scrape_until < r->tick) { say(r, k, SAY_BUMP, 1); k->no_scrape_until = r->tick + 50; }
        b->ang.x += b->ang.x < PI / 4 ? 0.02f : 0.005f; if (apart) drops(w, k, &k->driver); k->rev = least(k->rev + u->rev_rise_fast, u->rev_fall); k->loud = 1;
    }
    motor_axes(b);
    if (k->spin_a || k->spin_b) { float by = w->kinds[k->index]->spin * (k->spin_a ? 1 : RULE(0x340)); k->turned += k->spins_left ? by : -by; }
    V3 at = motor_seen_falling(w->kinds[k->index], k); if (apart) { motor_axes(&k->driver); k->shadow_pos.y = -10000; } else motor_put(w, k, at, -100000);
}

/* Which gate of the lap comes next, the laps, and whether it goes the wrong way. */
static void finish(const MotorWorld* w, Race* r, Kart* k);
static void laps(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; if (k->gate < 0) k->gate = motor_gate_near(t, k->body.pos);
    int was = k->gate, found = 0; V3 p = k->body.pos; const MotorGate* g = 0;
    if (k->rides && t->id == TRACK_LINKUEI) { p.x = t->own[3] + 1.4f * (p.x - t->own[3]); p.z = t->own[5] + 1.4f * (p.z - t->own[5]); }     /* round the gong */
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
            } else if (!k->finished) { k->finished = 1; say(r, k, SAY_FINISH, 1); finish(w, r, k); }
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
    int brake = held(r, k, PAD_BRAKE), gas = held(r, k, PAD_GAS); if (k->boosting && (brake || !gas)) k->stops_boost = 1;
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

/* A step along the track, once it is known how fast and how far round. */
void motor_move(const MotorWorld* w, Race* r, Kart* k, float turn) {
    k->part_next = motor_part(w->track, k->body.pos, k->part);
    if (k->part_next < 0) { motor_again(w, r, k); k->part_next = most(motor_part(w->track, k->body.pos, k->part), 0); }
    roll_on(w, r, k, turn);
    stand(w, r, k);
    k->part = k->part_next;
}

/* Pushed away by another's lunge: it slides wherever that sends it, and then nobody can harm it for a moment. */
void motor_settle(const MotorWorld* w, Kart* k) {
    float most_turn = w->kinds[k->index]->turn_most;
    k->turned -= PI * (float)(int)(k->turned / PI); k->turned = most(least(k->turned, most_turn), -most_turn);
    k->does = DOES_DRIVE; motor_axes(&k->body); k->lean_x = k->lean_y = k->lean_z = 0; motor_put(w, k, k->body.pos, 0.02f + k->body.ground); k->squeal = 0; k->rev = w->rules->rev_idle; k->loud = 1;
}
static void slide(const MotorWorld* w, Race* r, Kart* k) {
    if (k->spin_until < r->tick && k->air < 10) {
        motor_settle(w, k); k->spin_on = k->pushed = k->spin_a = k->blown_up = k->spin_b = 0; k->tilt = 0;
        k->half_shield = 1; motor_fire(w, r, k, WEAPON_SHIELD); return;
    }
    if (k->slide_free < r->tick) {
        float keeps = w->rules->pushed_keeps; k->push_side = near_zero(k->push_side * keeps); k->push = near_zero(k->push * keeps); k->speed = near_zero(k->speed * keeps);
    }
    motor_move(w, r, k, 0); if (k->does == DOES_DRIVE) k->does = DOES_SLIDE;
    if (k->does == DOES_SLIDE) { motor_axes(&k->body); motor_put(w, k, k->body.pos, k->air <= 5 ? 0.02f + k->body.ground : -1000); return; }
    MotorDoes does = k->does; motor_settle(w, k); k->does = does; if (does == DOES_LEAP) k->spin_on = 1;
}

/* The race is over for a player: from here on the computer drives. */
static void retire(const MotorWorld* w, Kart* k) {
    k->retires = k->does != DOES_DRIVE; if (k->retires) return;
    k->here = 0; k->squeal = k->scrape = 0; k->rise = 0; k->gate = motor_gate_near(w->track, k->body.pos); k->top = w->kinds[k->index]->top;
}
static void ranks(const MotorWorld* w, Race* r);
static void finish(const MotorWorld* w, Race* r, Kart* k) {     /* whoever is first ends it for all */
    if (r->over) return;
    r->over = 1; r->winner = k->index; ranks(w, r); for (int i = 0; i < r->count; i++) retire(w, &r->kart[i]);
}

/* What befalls a kart that its driver cannot help. */
static int helpless(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does == DOES_DRIVE) return 0;
    if (motor_suffers(w, r, k) || motor_carries(w, r, k)) ; else if (k->does == DOES_FALL) fall(w, r, k); else if (k->does == DOES_SINK) sink(w, r, k); else slide(w, r, k);
    if (k->does == DOES_DRIVE && k->retires) retire(w, k);
    return 1;
}
static void drive_on(const MotorWorld* w, Race* r, Kart* k) {
    motor_move(w, r, k, k->turn); motor_axes(&k->body);
    V3 p = motor_seen_at(w, r, k); motor_put(w, k, p, 0.02f + k->body.ground);
}

void motor_drive(const MotorWorld* w, Race* r, Kart* k) {
    k->was = k->body.pos; k->looks_back = !is_hit(k) && held(r, k, PAD_LOOK_BACK);
    if (helpless(w, r, k)) return;
    int coasting = pedals(w, r, k); const MotorKind* d = w->kinds[k->index]; float stick = r->pad[k->index].steer;
    shake(d, k);
    k->turn = motor_steer(w, r, k, coasting, stick);
    motor_wheels(w, k, stick); motor_leans(w, r, k);
    ram(w, r, k, held(r, k, PAD_RAM_LEFT), held(r, k, PAD_RAM_RIGHT));
    drive_on(w, r, k);
    laps(w, r, k);
}

/* ---- The computer's drivers ---- */
/* At every gate the track may have something to tell them. */
/* Somebody near is a reason to lunge, or to fire a weapon at whom it can reach. */
enum { AHEAD = 1 << 0 | 1 << 2 | 1 << 8 | 1 << 9, BEHIND = 1 << 0 | 1 << 1 | 1 << 3 };
static void aims(Race* r, Kart* k, int what, float percent, float within) {
    static const int kinds[] = { [12] = 0x305, 9, 0xA, 0xB0 }; int lunge = what == 10 || what == 11; if (!lunge && !((what < 10 ? 1 << what : kinds[what]) >> k->kind & 1)) return;
    for (int i = 0; i < r->count; i++) {
        const Kart* o = &r->kart[i]; if (o == k || !(dist2(o->body.pos, k->body.pos) <= within * within)) continue;
        if (lunge) { dice(r); return; }     /* and then it does not: see motor_think */
        int me = 1 << k->kind; if (me & (AHEAD | BEHIND)) {
            float x = k->body.pos.x - o->body.pos.x, z = k->body.pos.z - o->body.pos.z, f = 1 / sqrtf(z * z + x * x), v = flat(k->car.ahead, (V3){ x * f, 0, z * f });
            if (!(me & AHEAD && v <= -0.8f) && !(me & BEHIND && !(v < 0.7f))) continue;
        }
        k->wants_to_fire = chance(r, percent); return;
    }
}
static void told(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; k->wants_to_fire = 0; if (r->over || k->told == k->gate) return;
    k->told = k->gate; int way = k->way; const float most_chance = w->rules->chase[3].u10;
    for (int i = 0; i < t->tells; i++) {
        const MotorTell* s = &t->tell[i]; if (s->way != way || s->gate != k->gate || s->what == TELL_CAMERA) continue;
        if (s->what >= TELL_FIRE && s->what <= TELL_FIRE_LAST) { aims(r, k, s->what - TELL_FIRE, s->a[0].f * most_chance, s->a[1].f); continue; }
        int me = s->a[0].i == -1 || s->a[0].i == k->kind;
        if (s->what == TELL_OTHER_WAY) {
            for (int tries = 0; tries < 10; tries++) { int n = (int)(dice(r) * 3 >> 16); if (n == k->way) continue; if (me && chance(r, s->a[1].f) && t->way[n]) k->way = n; break; }
        } else if (s->what == TELL_WAY) { if (me && chance(r, s->a[1].f) && s->a[2].i >= 0 && s->a[2].i < MOTOR_WAYS && t->way[s->a[2].i]) k->way = s->a[2].i; }
        else if (s->what == TELL_SWERVE && me && chance(r, s->a[1].f)) { k->swerves = 0; k->swerve_most = (uint32_t)(int)(s->a[2].f + about(r, s->a[3].f)); k->fixed_until = 0; k->swerve_each = (uint32_t)(int)s->a[4].f; }
        else if (s->what == TELL_BESIDE || s->what == TELL_STRAIGHT) k->beside = s->what == TELL_BESIDE ? (V3){ s->a[0].f, s->a[1].f, s->a[2].f } : (V3){ 0 };
        else if (s->what == TELL_LEFT || s->what == TELL_RIGHT) {      /* a hard turn for a while */
            float hard = least(s->a[2].f, 100) * 0.01f; if (!(hard > 0) || !me || !chance(r, s->a[1].f)) continue;
            k->fixed_turn = s->what == TELL_LEFT ? -hard : hard; k->fixed_until = r->tick + (uint32_t)(int)(s->a[3].f + about(r, s->a[4].f));
        } else if (s->what == TELL_SLOW && me && chance(r, s->a[1].f)) {
            float less = least(s->a[2].f * 0.01f, 1); if (less > 0) { k->slow_to = 1 - less; k->slow_until = r->tick + (uint32_t)(int)(s->a[3].f + about(r, s->a[4].f)); }
        }
    }
}

/* How fast it may go: nearer the best player than so many gates it goes at its own pace, otherwise it hurries or waits. */
static void keep_near(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; const Kart* o = 0;
    for (int i = 0; i < r->count && !o; i++) if (r->kart[r->order[i]].here) o = &r->kart[r->order[i]];
    if (!o) return;
    if (r->over) { k->top = d->top; return; }
    if (k->boosting) { k->top = 1 + k->boost_more * (1 - (k->kind == 6 ? r->mean_top : d->top)); return; }
    if (k->dip != 0) k->dip = least(k->dip + d->dip_step, 0);
    MotorChase c = u->chase[r->level]; if (k->here) c = (MotorChase){ 1, 1, 1, 0.07f, 0 };
    float to = d->top * c.top;
    if (o == k) {
        const MotorRev* up = w->rev_up; while (k->rev > up->to) up++;
        k->rev = least(k->rev + up->step, u->rev_top); if (k->rev > u->loud_from) k->loud = most(k->loud - u->loud_down, u->loud_least);
    } else {
        int gates = w->track->gates, me = k->gate + gates * k->lap, best = o->gate + gates * o->lap; if (k->slot >= -3 && k->slot < 4) me += k->slot;
        if (best >= me + c.ahead) to *= 1 + c.step * (float)(best + 1 - (me + c.ahead)); else if (me - c.behind >= best) to *= 1 + c.step * (float)(best - 1 - (me + c.behind));
    }
    to = most(least(to, 1.6f * d->top), 0.75f * d->top);
    k->top = k->top <= to ? 0.01f + k->top : k->top - 0.01f;
}

void motor_think(const MotorWorld* w, Race* r, Kart* k) {
    const MotorTrack* t = w->track; const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index];
    if (!k->slot) { if (r->slot_next >= 4 || r->slot_next < -3) r->slot_next = -3; k->slot = r->slot_next++; }
    if (r->tick - r->start < 2 && chance(r, 100)) { k->fixed_turn = 0.0001f; k->fixed_until = r->tick + (uint32_t)(int)(90 + about(r, 80)); }
    k->was = k->body.pos; int gate = k->gate; const MotorGate* gates = t->way[k->way];      /* a way that it is told to take now counts from the next step on */
    laps(w, r, k); told(w, r, k);
    if (gate != k->gate) k->aims_ahead = 0;
    const MotorGate* g = &gates[k->aims_ahead ? (k->gate + 1) % t->gates : k->gate]; V3 to = g->on, p = k->body.pos;
    if (k->beside.z != 0) { to.x += k->beside.z * g->way.x; to.y += k->beside.z * g->way.y; to.z += k->beside.z * g->way.z; }
    if (k->beside.x != 0) { to.x += k->beside.x * -g->way.z; to.y += k->beside.x * g->way.y; to.z += k->beside.x * g->way.x; }
    if (helpless(w, r, k)) return;
    const MotorRev* off = w->rev_down; while (k->rev < off->to) off++;
    k->speed += (k->speed > 0.6f ? most(least(1 + k->wall_share, 1), -1) : 1) * d->gain;
    if (r->tick >= k->slow_until) keep_near(w, r, k);
    else if (k->top > d->top * k->slow_to) { k->stops_boost = 1; k->top -= d->coast; k->rev = most(k->rev - off->step, u->rev_idle); k->loud = least(k->loud + u->loud_up, 1); }
    k->speed = least(most(k->speed, d->top_back), k->top);
    shake(d, k);
    V3 v = { to.x - p.x, to.y - p.y, to.z - p.z }; float f = 1 / sqrtf(v.y * v.y + v.x * v.x + v.z * v.z), turn = motor_atan(v.x * f, v.z * f) - k->heading;
    if (turn > PI) turn -= TURN;
    if (turn < -PI) turn += TURN;
    if (r->tick < k->fixed_until) turn = k->fixed_turn * u->aim_most; else turn = most(least(turn, u->aim_most), -u->aim_most);
    if (!k->here && k->swerves < k->swerve_most) { k->swerves++; turn = (k->swerves + (k->swerve_each >> 1)) % (k->swerve_each * 2) >= k->swerve_each ? 2 * -u->aim_most : 2 * u->aim_most; }
    k->heading += turn;
    int way = turn > 0.001f ? 1 : turn < -0.001f ? -1 : 0;
    k->turned = toward(k->turned, way * d->turn_most, 1.4f * d->turn_step); k->hands = toward(k->hands, (float)-way, u->hands_step);
    motor_wheels(w, k, -(2.8f * k->roll)); motor_leans(w, r, k);
    k->turn = motor_steer(w, r, k, 0, 0);
    ram(w, r, k, gate == 1, gate == 2);     /* the original asks for the gate where it means the side, so they lunge there and nowhere else */
    drive_on(w, r, k);
}

/* ---- Waiting at the line ---- */
static void wait_there(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index]; const MotorRev *up = w->rev_up, *off = w->rev_down;
    k->was = k->body.pos; while (k->rev > up->to) up++;
    while (k->rev < off->to) off++;
    if (held(r, k, PAD_BRAKE)) {
        k->speed += d->brake; k->rev = k->speed < 0 ? least(k->rev + up->step, u->rev_back) : most(k->rev - off->step, u->rev_idle);
    } else if (held(r, k, PAD_GAS)) { k->speed += d->gain; k->rev = least(k->rev + up->step, u->rev_top); }
    else { if (k->speed < -0.05f) k->speed += d->brake; else if (k->speed <= 0.05f) k->speed = 0; else k->speed -= d->gain; k->rev = most(k->rev - off->step, u->rev_idle); }
    k->speed = least(most(k->speed, d->top_back), k->top);
    float revs = k->speed; shake(d, k); k->speed = 0; motor_put(w, k, k->body.pos, 0.02f + k->body.pos.y); k->speed = revs;
}
void motor_near(const MotorWorld* w, Race* r) {
    const float* from = &w->rules->u68[2];      /* where they begin, and how they follow until the start */
    for (int i = 0; i < r->views; i++) {
        MotorEye* e = &r->eye[i]; const Kart* k = &r->kart[i]; const float* c = e->own; const MotorBody* b = &k->body; float m[9];
        axes((V3){ c[3] + k->car.ang.x, c[4] + k->car.ang.y, c[5] + k->car.ang.z }, m, m + 3, m + 6);
        V3 at = k->car.pos; e->pos = (V3){ at.x + from[0] * m[0] + from[1] * m[3] + from[2] * m[6], at.y + from[0] * m[1] + from[1] * m[4] + from[2] * m[7], at.z + from[0] * m[2] + from[1] * m[5] + from[2] * m[8] };
        V3 to = { at.x + c[0] * b->right[0] + c[1] * b->up[0] + c[2] * b->ahead[0], at.y + c[0] * b->right[1] + c[1] * b->up[1] + c[2] * b->ahead[1], at.z + c[0] * b->right[2] + c[1] * b->up[2] + c[2] * b->ahead[2] };
        e->comes = (V3){ (to.x - e->pos.x) * (1 / 110.0f), (to.y - e->pos.y) * (1 / 110.0f), (to.z - e->pos.z) * (1 / 110.0f) }; e->nears = 110; e->follows = from[3];
    }
}
void motor_go(const MotorWorld* w, Race* r) {
    r->going = 1; r->start = r->tick; for (int i = 0; i < r->views; i++) { r->eye[i].follows = 1; r->eye[i].nears = 0; }
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; k->speed = 0; k->ram_until = r->tick + (uint32_t)(int)w->kinds[i]->ram_time; k->ramming = 1; k->push = k->push_side = 0; k->loud = 1; k->top = w->kinds[i]->top; say(r, k, SAY_GO, 1);
    }
}

/* ---- Among each other ---- */
static V3 along(const float* a, V3 p, float by) { return (V3){ p.x + a[0] * by, p.y + a[1] * by, p.z + a[2] * by }; }
/* Four planes that look inward, as those of a face. */
static void box_of(const MotorKind* d, const MotorBody* c, MotorPlane* side) {
    const float* way[4] = { c->ahead, c->ahead, c->right, c->right }, far[4] = { d->back, d->front, d->half_width, d->half_width };
    for (int i = 0; i < 4; i++) { float s = i & 1 ? -1.0f : 1.0f, n[3] = { way[i][0] * s, way[i][1] * s, way[i][2] * s }; side[i].n = (V3){ n[0], n[1], n[2] }; side[i].d = dot3(n, along(n, c->pos, -far[i])); }
}
static int in_box(const MotorPlane* side, V3 p) { for (int i = 0; i < 4; i++) if (side_of(side[i], p) < side[i].d) return 0; return 1; }

/* Who leads: by gates, and between two gates by how near the next one is. Once somebody has won he is first, however near the
   line's gate another one is. (The original's last count forgets which gate somebody just before the line had come to, and puts him last.) */
static void ranks(const MotorWorld* w, Race* r) {
    const MotorTrack* t = w->track; int gates[MOTOR_KARTS]; float far[MOTOR_KARTS]; if (!t->laps) return;
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; r->order[i] = i;
        if (k->lap < 0) { gates[i] = 0; far[i] = 100000 + k->to_gate; continue; }
        int g = k->gate ? k->gate : k->gate_most; k->to_gate = dist2(k->safe, t->gate[g].on); gates[i] = g + t->gates * k->lap + (r->over && i == r->winner ? 100000 : 0); far[i] = k->to_gate;
    }
    for (int i = 1; i < r->count; i++) for (int j = i; j > 0; j--) {
        int a = r->order[j - 1], b = r->order[j]; if (gates[b] < gates[a] || gates[b] == gates[a] && !(far[b] <= far[a])) break;
        r->order[j - 1] = b; r->order[j] = a;
    }
}

/* How a wall beside a kart pushes the camera and holds the computer's drivers back. */
static void beside_wall(const MotorWorld* w, Kart* k) {
    const MotorRules* u = w->rules; MotorFaces f = w->track->walls[k->part][k->wall_list]; if (k->no_wall || k->wall_at >= f.count) return;
    const MotorPlane* wall = &f.at[k->wall_at].plane; float far = -reach_to(&f.at[k->wall_at], k->car.pos), share = 1 - far / u->near; int left = k->turn < 0;
    if (dot3(k->car.right, wall->n) < 0 ? left : !left) { k->look_side = (left ? u->look_aside : -u->look_aside) * share; if (far < u->near) k->wall_share = -share; } else k->wall_share = share;
}

static int leaves(const Kart* k) { return k->does == DOES_LEAP || k->does == DOES_GONG; }
/* The lunge of one kart has caught another. Returns whether it is the first with this lunge. */
static int push_away(const MotorWorld* w, Race* r, Kart* k, Kart* o, V3 way, float ahead, float side) {
    const MotorRules* u = w->rules; int first = k->ram_hit_until < r->tick; const float *a = k->car.right;
    k->spins_left = o->spins_left = k->ram < 0; k->rammed = 1; k->ram_going_out = 0;
    if (first) k->ram_hit_until = r->tick + (uint32_t)(int)u->ram_holds + 1;
    motor_boost_ends(w, r, o);
    o->does = DOES_SLIDE; o->pushed = 1; o->spin_until = r->tick + (uint32_t)(int)u->pushed_time; o->slide_free = r->tick + (uint32_t)(int)u->pushed_free; o->held_until = k->ram_hit_until; o->held_by = k->index;
    o->tilting = 1; o->tilts = 0; float s = side <= 0 ? -1.0f : 1.0f;
    if (ahead > 0.75f) o->held_off = (V3){ 0.75f * way.x, 0.75f * way.y, 0.75f * way.z };
    else if (ahead > 0.5f) o->held_off = (V3){ (way.x + a[0] * s) * 0.5f, (way.y + a[1] * s) * 0.5f, (way.z + a[2] * s) * 0.5f };
    else o->held_off = (V3){ a[0] * 0.75f * s, a[1] * 0.75f * s, a[2] * 0.75f * s };
    say(r, o, SAY_PUSHED, side < 0 ? 1 : 0); return first;
}

/* One kart against another: they part, and trade some of their speed. */
static void bump(const MotorWorld* w, Race* r, Kart* k, Kart* o, const V3* corner, const MotorPlane* box) {
    const MotorRules* u = w->rules; const MotorKind *d = w->kinds[k->index], *e = w->kinds[o->index]; float near = dist2(k->was, o->was);
    if (o->fans) {          /* the wind of the fans carries it off */
        if (!(near <= u->u1A8[0])) return;
        V3 a = k->car.pos, b = o->car.pos, v = { b.x - a.x, b.y - a.y, b.z - a.z }; float f = 1 / sqrtf(v.y * v.y + v.x * v.x + v.z * v.z), much = most(least(1 - near / u->u1A8[0], 1), 0.01f) * u->u218[(0x2E0 - 0x218) / 4];
        v = (V3){ v.x * f, v.y * f, v.z * f }; k->push += dot3(k->car.ahead, v) * u->u218[(0x2DC - 0x218) / 4]; k->push_side += flat(k->car.right, v) < 0 ? much : -much; near = much;
    }
    if (!(near <= u->near) || k->speed == 0 && o->speed == 0 || !leaves(o) && (o->shielded || o->does && !o->spin_b)) return;       /* one that is frozen stands in the way */
    V3 a = k->car.pos, b = o->car.pos, way = { b.x - a.x, b.y - a.y, b.z - a.z }; float f = 1 / sqrtf(way.y * way.y + way.x * way.x + way.z * way.z);
    way = (V3){ way.x * f, way.y * f, way.z * f };
    float ahead = dot3(k->car.ahead, way), side = k->car.right[2] * way.z + k->car.right[0] * way.x, depth, more = (k->speed - o->speed) * 0.5f; int c = 0, beside;
    if (ahead < 0) return;
    while (c < 4 && !in_box(box, corner[c])) c++;
    if (c == 4) { if (!(near <= d->ram_near) || !(ahead <= 0.7f)) return; depth = 0; beside = 1; }
    else {
        depth = FLT_MAX;                /* how far that corner has got in, back along the line between the two */
        for (int i = 0; i < 4; i++) {
            float v = side_of(box[i], (V3){ -way.x, -way.y, -way.z }); if (v == 0) continue;
            float out = (box[i].d - side_of(box[i], corner[c])) / v; if (!(out < 0) && out < depth) depth = out;
        }
        if (side < 0) depth = -depth;
        if (more < 0) { ahead = 0; more = least(more, -0.05f); } else more = most(more, 0.05f);
        if (k->speed == 0 || o->speed == 0) ahead = 0;
        beside = ahead < 0.4f;
    }
    float aside = 0, on = 0;
    if (beside) {
        if (!(near < u->knock_reach) && k->no_scrape_until < r->tick) k->no_scrape_until = r->tick;
        aside = depth * 0.1f; if (r->said_count < 64) r->said[r->said_count++] = (MotorSaid){ (uint8_t)k->index, SAY_BESIDE, (uint8_t)(o->index | (side < 0 ? 0x80 : 0) | (more > 0.05f || more < -0.05f ? 0x40 : 0)), ahead };
    } else if (ahead > 0.8f) {
        k->push -= u->knock * (more * least(k->speed, d->top)); o->push += u->knock * (more * least(o->speed, e->top));
    } else { aside = depth * 0.1f; on = more * (ahead * u->knock_ahead); if (on < 0.3f) aside = 0; }
    k->push_side -= aside; k->push -= on;
    int first = 0;
    if (k->ramming && k->ram != 0 && o->spin_b) aside = on = 0;
    else if (k->ramming && k->ram != 0 && r->tick >= o->spin_until && !o->fans && (k->ram > 0 ? !(side < 0) : side <= 0)) {
        aside = k->ram > 0 ? e->rammed_side : -e->rammed_side; on = e->rammed_push; first = push_away(w, r, k, o, way, dot3(k->car.ahead, way), side);
    }
    o->push_side += aside; o->push += on;
    if (!k->here && !o->here) return;
    float idle = u->rev_idle, range = u->rev_top - idle;
    if (first) {
        motor_shake(r, o, 3, 3, 0.02f); motor_shake(r, k, 3, 3, 0.02f); say(r, k, SAY_RAM, 0); if (r->said_count) r->said[r->said_count - 1].other = (uint8_t)o->index; if (k->here) k->no_bump_until = r->tick + 55;
        k->rev = least(k->rev, idle + 0.3f * range);
    } else {
        k->rev = least(k->rev, idle + 0.5f * range); if (k->no_scrape_until < r->tick) { say(r, k, SAY_KNOCK, k->push); k->no_scrape_until = r->tick + 50; }
    }
}

void motor_meet(const MotorWorld* w, Race* r) {
    MotorPlane box[MOTOR_KARTS][4];
    for (int i = 0; i < r->count; i++) box_of(w->kinds[i], &r->kart[i].car, box[i]);
    if (!r->over) ranks(w, r);
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; if (k->wants_to_fire && k->armed && !r->over) { motor_press(w, r, k); k->wants_to_fire = k->armed = 0; }
        if (!leaves(k) && (k->does || k->shielded)) continue;
        const MotorKind* d = w->kinds[i]; const MotorBody* c = &k->car; V3 front = along(c->ahead, c->pos, d->front), back = along(c->ahead, c->pos, -d->back);
        V3 corner[4] = { along(c->right, front, d->half_width), along(c->right, front, -d->half_width), along(c->right, back, d->half_width), along(c->right, back, -d->half_width) };
        beside_wall(w, k);
        for (int j = 0; j < r->count; j++) if (j != i) bump(w, r, k, &r->kart[j], corner, box[j]);
    }
}

/* ---- The camera ---- */
void motor_eye_settle(const MotorWorld* w, Race* r, Kart* k) {
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) { r->eye[i].film.rail = 0; if (!k->levels_camera) r->eye[i].seen_x = r->eye[i].own[3] + k->body.ang.x; r->eye[i].seen_y = r->eye[i].own[4] + k->body.ang.y; }
}
/* The nearest place on a line, and how far along the line it is. */
static float on_line(V3 a, V3 b, V3 p, V3* out) {
    V3 d = { b.x - a.x, b.y - a.y, b.z - a.z }; float l = sqrtf(d.y * d.y + d.x * d.x + d.z * d.z); l *= l; if (l == 0) { *out = a; return 0; }
    float t = -(((a.y - p.y) * d.y + (a.x - p.x) * d.x + (a.z - p.z) * d.z) / l); *out = (V3){ a.x + d.x * t, a.y + d.y * t, a.z + d.z * t }; return t;
}
static float apart(V3 a, V3 b) { return (a.y - b.y) * (a.y - b.y) + (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z); }
/* The nearest place on a stretch of a rail. Returns whether it is beside it and not only near one of its points. */
static int on_rail(const MotorTrack* t, const MotorRail* l, int stretch, V3 p, V3* out) {
    int n = l->count / l->stretches, beside = 0; const V3* a = &t->rail_at[l->first + stretch * n]; float best = FLT_MAX; V3 at;
    for (int i = 0; i < n - 1; i++) { float f = on_line(a[i], a[i + 1], p, &at); if (f >= 0 && f <= 1) { float d = apart(p, at); beside = 1; if (d < best) { best = d; *out = at; } } }
    if (!beside) for (int i = 0; i < n; i++) { float d = apart(p, a[i]); if (d < best) { best = d; *out = a[i]; } }
    return beside;
}
/* A player falls into something bad: the camera leaves the kart and films it from beside. */
static void films(const MotorWorld* w, Race* r, const Kart* k) {
    const MotorTrack* t = w->track; int found = -1; float best = FLT_MAX; V3 at;
    for (int i = 0; i < t->rails; i++) {
        const MotorRail* l = &t->rail[i]; if (l->ground != k->surface) continue;
        int n = l->count / l->stretches, beside = 0; const V3* a = &t->rail_at[l->first];
        for (int j = 0; j < n - 1; j++) { float f = on_line(a[j], a[j + 1], k->body.pos, &at); if (f >= 0 && f <= 1) { float d = apart(k->body.pos, at); beside = 1; if (d < best) { best = d; found = i; } } }
        if (!beside) for (int j = 0; j < n; j++) { float d = apart(k->body.pos, a[j]); if (d < best) { best = d; found = i; } }
    }
    if (found < 0) return;
    const MotorRail* l = &t->rail[found];
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) {
        MotorEye* e = &r->eye[i]; MotorFilm* f = &e->film; *f = (MotorFilm){ .rail = found + 1, .left1 = l->time1, .left2 = l->time2, .both = l->both, .step1 = PI / (float)l->time1, .step2 = PI / (float)l->time2, .from = e->pos, .at = e->pos };
        if (!on_rail(t, l, 0, k->body.pos, &f->to)) on_rail(t, l, 0, e->pos, &f->to);
    }
}
static float between(float a, float b, float f) { return a + (b - a) * f; }
static V3 on_way(V3 a, V3 b, float done) { float f = 0.5f * (1 - motor_cos(done)); return (V3){ between(a.x, b.x, f), between(a.y, b.y, f), between(a.z, b.z, f) }; }
static void film(const MotorWorld* w, MotorEye* e, const Kart* k) {
    MotorFilm* f = &e->film; const MotorRail* l = &w->track->rail[f->rail - 1]; int more = f->stretch < l->stretches - 1; V3 p = f->at, was = f->at;
    V3 at = { (k->car.pos.x + k->driver.pos.x) * 0.5f, (k->car.pos.y + k->driver.pos.y) * 0.5f, (k->car.pos.z + k->driver.pos.z) * 0.5f };
    if (f->left1) {
        f->left1--; f->both--; f->done1 += f->step1; p = on_way(f->from, f->to, f->done1);
        if (more && f->both <= 0) {
            float much = (float)f->left1 / (float)(l->time1 - l->both), rest = 1 - much;
            if (f->left2 == l->time2 && !on_rail(w->track, l, f->stretch + 1, at, &f->next)) on_rail(w->track, l, f->stretch + 1, was, &f->next);
            f->left2--; f->done2 += f->step2; V3 q = on_way(f->to, f->next, f->done2);
            p = (V3){ p.x * much + q.x * rest, p.y * much + q.y * rest, p.z * much + q.z * rest };
        }
    } else if (more) {
        f->from = f->to; f->to = f->next; f->left2--; f->done2 += f->step2; p = on_way(f->from, f->to, f->done2);
        f->left1 = f->left2; f->step1 = f->step2; f->done1 = f->done2; f->stretch++;
    }
    e->pos = was; f->at = p;        /* what is seen is one step behind */
    float right[3], up[3], ahead[3]; axes(e->ang, right, up, ahead); V3 to = { p.x + ahead[0], p.y + ahead[1], p.z + ahead[2] }, v = { at.x - to.x, at.y - to.y, at.z - to.z };       /* it turns towards it, but only so quickly */
    float far = v.y * v.y + v.x * v.x + v.z * v.z; if (!(sqrtf(far) <= 0.4f)) { float m = 1 / sqrtf(far); v = (V3){ v.x * m * 0.4f, v.y * m * 0.4f, v.z * m * 0.4f }; }
    v = (V3){ v.x + to.x - p.x, v.y + to.y - p.y, v.z + to.z - p.z }; float m = 1 / sqrtf(v.y * v.y + v.x * v.x + v.z * v.z); v = (V3){ v.x * m, v.y * m, v.z * m };
    e->ang = (V3){ -atan2f(v.y, sqrtf(v.z * v.z + v.x * v.x)), atan2f(v.x, v.z), 0 };      /* the exact one here: the other is rough near 45 degrees */
}
/* The way it looks, with what shakes it. */
static void turns(MotorEye* e) {
    V3 a = e->ang;
    if (e->shake_on) {
        if (e->shake_now) { a.x += e->shake.x; a.y += e->shake.y; }
        if (--e->shake_wait <= 0) { if (!e->shake_now && --e->shake_left == 0) e->shake_on = 0; else { e->shake_wait = e->shake_every; e->shake_now ^= 1; } }
    }
    axes(a, e->right, e->up, e->ahead);
}
void motor_look(const MotorWorld* w, Race* r, MotorEye* e) {
    const float* c = e->own; Kart* k = &r->kart[e->kart]; const MotorBody* b = &k->body;
    if (e->film.rail) { film(w, e, k); turns(e); return; }
    float x = c[3], y = c[4] + b->ang.y, lean = wrap(k->car.ang.x), rate = w->rules->camera_follow; int with = 0;
    int back = r->over ? k->does == DOES_DRIVE : k->looks_back;      /* after the race it shows who drives */
    if (back) y += PI;
    for (const MotorView* v = w->track->view[r->views > 1]; v && v->part >= 0; v++) if (v->part - 1 == k->part) { float by = k->car.ang.x - k->dip; x += back ? -by : by; rate = v->rate; with = 1; break; }
    x = wrap(x);
    if (e->was_back != back) e->was_back = back;
    else if (lean > 0.36f || lean < -0.18f || e->seen_x != x) x = toward(e->seen_x, x, rate);
    e->seen_x = x; e->seen_y = y; e->ang = (V3){ x, y, c[5] };
    turns(e);
    float z = back && !with ? -c[2] : c[2]; const float *right = b->right, *up = b->up, *ahead = b->ahead; float m[9];
    if (with) { axes((V3){ x - c[3], y, c[5] }, m, m + 3, m + 6); right = m; up = m + 3; ahead = m + 6; }        /* it goes up and down with the car */
    V3 p = { b->pos.x + (c[1] * up[0] + c[0] * right[0] + z * ahead[0]), b->pos.y + (c[1] * up[1] + c[0] * right[1] + z * ahead[1]), b->pos.z + (c[1] * up[2] + c[0] * right[2] + z * ahead[2]) };
    if (k->carried) p.y = with ? p.y - (b->pos.y - b->ground) : b->ground + c[1];
    else if (e->nears > 0) { float y = 2.3f * e->comes.y * (--e->nears / 110.0f); p = (V3){ e->pos.x + e->comes.x, e->pos.y + y, e->pos.z + e->comes.z }; }
    else if (e->follows < 1) { V3 v = e->pos; float f = e->follows; p = (V3){ v.x + (p.x - v.x) * f, v.y + (p.y - v.y) * f, v.z + (p.z - v.z) * f }; }
    e->pos = p;
}

/* ---- The race ---- */
void motor_place(const MotorWorld* w, Race* r, int i, V3 at, float heading) {
    Kart* k = &r->kart[i]; memset(k, 0, sizeof *k); const MotorKind* d = w->kinds[i];
    k->index = i; k->was = k->body.pos = k->safe = at; k->body.ang.y = k->heading = heading; k->body.ground = at.y; k->body.size = k->driver.size = k->car.size = (V3){ 1, 1, 1 };
    k->part = k->part_next = motor_part(w->track, at, -1); if (k->part < 0) k->part = k->part_next = 0;
    k->fall = -1; k->held_by = k->ram_at = k->looks_at = -1; k->told = -1; k->road_list = 3; k->held_down = 1; k->top = d->top; k->rev = w->rules->rev_idle; k->loud = 1; k->place = i;
    motor_axes(&k->body); motor_put(w, k, at, 0.02f + at.y);
}
void motor_start(const MotorWorld* w, Race* r) {
    for (int i = 0; i < r->views; i++) { MotorEye* e = &r->eye[i]; memset(e, 0, sizeof *e); e->kart = i; e->row = r->views - 1 + i + (r->wide ? CAMERAS_WIDE : 0); const float* c = motor_camera(w, e); memcpy(e->own, c, sizeof e->own); e->follows = c[6]; e->far = c[8]; e->seen_x = e->own[3]; motor_look(w, r, e); }
    motor_dangers_start(w, r); motor_koins_start(w, r); r->picks_step = w->rules->u1A8[2]; r->rumbles_at = 0;
    for (int i = 0; i < MOTOR_COLUMNS; i++) r->column[i] = (MotorColumn){ -1, w->track->lava ? -(60 * w->track->lava->first_wait * (float)dice(r) / 65535.0f) : 0, -10000 };
}
void motor_step(const MotorWorld* w, Race* r) {
    r->tick++; r->said_count = 0;
    for (int i = 0; i < r->count && r->going; i++) { Kart* k = &r->kart[i]; int now = held(r, k, PAD_FIRE); if (k->here && now && !k->pressed && !r->over) motor_press(w, r, k); k->pressed = now; }
    for (int i = 0; i < r->count; i++) { Kart* k = &r->kart[i]; if (!r->going) wait_there(w, r, k); else if (k->here) motor_drive(w, r, k); else motor_think(w, r, k); }
    motor_drift(w, r);
    if (r->going) {
        motor_meet(w, r);
        if (!r->over && ++r->place_wait >= 6) { r->place_wait = 0; for (int i = 0; i < r->count; i++) { Kart* k = &r->kart[r->order[i]]; if (i < k->place) say(r, k, SAY_PLACE, (float)i); k->place = i; } }
    }
    motor_dangers(w, r); motor_columns(w, r); motor_pickups(w, r); if (r->going && !r->over) motor_hits(w, r);
    for (int i = 0; i < r->views; i++) motor_look(w, r, &r->eye[i]);
    motor_shots(w, r);
    for (int i = 0; i < r->count; i++) motor_tilts(w, r, &r->kart[i]);
}
