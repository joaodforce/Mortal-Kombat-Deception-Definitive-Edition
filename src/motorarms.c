/* Motor Kombat's weapons: what lies on the track to be taken, what the drivers do to each other with it, and how those fare who are hit. See motor.h. */
#include "motorown.h"

/* The game's own numbers, by where they lie in its table. */
static int as_int(float bits) { int n; memcpy(&n, &bits, 4); return n; }
static uint32_t in(const Race* r, float ticks) { return r->tick + (uint32_t)(int)ticks; }
static float up_to(Race* r, float most) { return most * (float)dice(r) / 65535.0f; }
static int one_of(Race* r, int n) { return (int)(dice(r) * (uint32_t)n >> 16); }

static V3 on(V3 p, const float* way, float by) { return (V3){ p.x + way[0] * by, p.y + way[1] * by, p.z + way[2] * by }; }
/* From above, a direction as somebody sees it who is turned by an angle; and the lean of what lies on a slope. */
static V3 seen_from(V3 v, float a) { float s = motor_sin(a), c = motor_cos(a); return (V3){ v.x * c + v.z * s, v.y, v.z * c - v.x * s }; }
static V3 lie_on(V3 n) { return (V3){ motor_atan(n.z, sqrtf(n.y * n.y + n.x * n.x)), 0, motor_atan(n.y, n.x) }; }
static V3 way_to(V3 from, V3 to) { float x = to.x - from.x, z = to.z - from.z, f = 1 / sqrtf(z * z + x * x); return (V3){ x * f, 0, z * f }; }

static int out_of_reach(const Kart* k) { return k->does || k->shielded || k->fans; }
static void put_away(Kart* k) { k->stops_boost = k->shielded = k->boosting = k->levels_camera = k->vomits = k->carried = k->fans = k->strikes = k->no_steer = 0; }

/* How loud something of a kart's own is to the players: at its best for whoever drives it, for the others by how near. */
static float heard(const MotorWorld* w, const Race* r, const Kart* k, V3 at) {
    if (k->here) return 1;
    float loud = 0;
    for (int i = 0; i < r->count; i++) if (r->kart[i].here && i != k->index) {
        float d = dist2(r->kart[i].was, at); if (!(d <= RULE(0x224))) continue;
        loud = most(loud, most(least(RULE(0x220) + (RULE(0x218) - d / RULE(0x224)), RULE(0x218)), RULE(0x21C)));
    }
    return loud;
}
static void tell(Race* r, int kart, int what, int other, float how) { if (r->said_count < 64) r->said[r->said_count++] = (MotorSaid){ (uint8_t)kart, (uint8_t)what, (uint8_t)other, how }; }

/* ---- Speed ups end ---- */
void motor_boost_ends(const MotorWorld* w, Race* r, Kart* k) {
    k->boosting = 0; motor_eye_settle(w, r, k);
    for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) { const float* c = motor_camera(w, &r->eye[i]); r->eye[i].follows = c[6]; r->eye[i].far = c[8]; }
}
static MotorEye* eye_of(Race* r, const Kart* k) { for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) return &r->eye[i]; return 0; }

/* ---- What befalls whoever is hit ---- */
static void recover(const MotorWorld* w, Race* r, Kart* k) { motor_settle(w, k); k->half_shield = 1; motor_fire(w, r, k, WEAPON_SHIELD); }

void motor_thrown(const MotorWorld* w, Race* r, Kart* k, const Kart* by, int side) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index];
    motor_boost_ends(w, r, k); k->does = DOES_SLIDE; k->pushed = 1; k->spin_until = in(r, u->pushed_time); k->slide_free = in(r, u->pushed_free); k->held_until = in(r, u->ram_holds);
    k->push_side += side ? -d->rammed_side : d->rammed_side; k->push += d->rammed_push; k->spins_left = side != 0;
    k->held_by = by ? by->index : k->index; k->held_off = by ? (V3){ k->car.pos.x - by->car.pos.x, k->car.pos.y - by->car.pos.y, k->car.pos.z - by->car.pos.z } : (V3){ 0, 0, 0 };
    k->tilting = 1; k->tilts = 0; if (k->here) k->squeal = 1; say(r, k, SAY_PUSHED, side ? 1 : 0);
}
/* A clip's first picture has the car some way ahead already. */
static void start_of(const MotorWorld* w, Kart* k) { MotorBody* c = &k->car; const float* g = w->tumble_from; c->pos.x += g[0] * c->right[0] + g[1] * c->up[0] + g[2] * c->ahead[0]; c->pos.z += g[0] * c->right[2] + g[1] * c->up[2] + g[2] * c->ahead[2]; }
static void tumble(const MotorWorld* w, Race* r, Kart* k) { motor_boost_ends(w, r, k); k->tumble = 0; k->tumbled = 0; k->car.vel = (V3){ 0, 0, 0 }; start_of(w, k); }

static void suffer(const MotorWorld* w, Race* r, Kart* k, int what, const Kart* by, int side) {
    const MotorRules* u = w->rules;
    switch (what) {
    case HIT_AGAIN: motor_again(w, r, k); break;
    case HIT_SPIN:
        motor_boost_ends(w, r, k); k->does = DOES_SPIN; k->spin_a = 1; k->spin_until = in(r, u->pushed_time); k->slide_free = in(r, u->pushed_free); k->held_until = in(r, u->ram_holds);
        k->spins_left = side != 0; k->held_by = k->index; k->held_off = (V3){ 0, 0, 0 }; if (k->here) k->squeal = 1; break;
    case HIT_BLADE: case HIT_PUDDLE: motor_thrown(w, r, k, 0, side); if (what == HIT_BLADE) motor_shake(r, k, 3, 3, 0.02f); break;
    case HIT_FANS: if (k->here && !(dist2(by->body.pos, k->body.pos) <= 400)) break; motor_thrown(w, r, k, by, side); motor_shake(r, k, 3, 3, 0.02f); if (k->here) k->no_bump_until = r->tick + 55; break;
    case HIT_VOMIT: motor_boost_ends(w, r, k); k->does = DOES_WADE; k->does_until = in(r, w->weapons[WEAPON_VOMIT].hurts); k->wades = 1; k->wades_left = !(k->turned < 0); break;
    case HIT_BLAST: tumble(w, r, k); k->does = DOES_TUMBLE; k->does_until = in(r, w->weapons[WEAPON_LIGHTNING].hurts); k->turned = 0; break;
    case HIT_SHOCK: motor_boost_ends(w, r, k); k->does = DOES_SHOCK; k->does_until = in(r, w->weapons[WEAPON_LIGHTNING].hurts); k->shocked = 1; break;
    case HIT_SPEAR: motor_boost_ends(w, r, k); motor_shake(r, k, 3, 3, 0.02f); break;
    case HIT_ICE:
        if (k->spin_b) break;
        motor_boost_ends(w, r, k); k->does = DOES_SPIN; k->spin_b = 1; k->slide_free = k->held_until = 0; k->spin_until = in(r, w->weapons[WEAPON_ICE].hurts); break;
    default: break;
    }
}
void motor_blown(const MotorWorld* w, Race* r, Kart* k) { suffer(w, r, k, HIT_BLAST, 0, 0); }
/* A hit by a weapon, or by what it leaves: from which side it came makes the way it spins. */
static void strike(const MotorWorld* w, Race* r, Kart* k, Kart* by, const MotorWeapon* m, int side) {
    tell(r, k->index, SAY_HIT, by->index, (float)m->number); suffer(w, r, k, m->does, by, side);
}
void motor_struck(const MotorWorld* w, Race* r, Kart* k, int number) { strike(w, r, k, &r->kart[(k->index + 1) % r->count], &w->weapons[number], 0); }      /* for tests */
static int side_from(const MotorBody* b, V3 victim) { return flat(b->right, way_to(victim, b->pos)) < 0; }

/* Did a step along the track lead into something else? Then that goes on, and what was is over. */
static int else_now(const MotorWorld* w, Kart* k, MotorDoes was) {
    if (k->does == DOES_DRIVE) k->does = was;
    if (k->does == was) return 0;
    MotorDoes does = k->does; motor_settle(w, k); k->does = does; if (does == DOES_LEAP) k->spin_on = 1; return 1;
}
static void put_down(const MotorWorld* w, Kart* k, V3 at) { motor_axes(&k->body); motor_put(w, k, at, k->air <= 5 ? 0.02f + k->body.ground : -1000); }

/* Spinning about, or frozen. */
void motor_spin(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; const MotorKind* d = w->kinds[k->index];
    if (k->spin_until < r->tick && k->air < 10) { motor_settle(w, k); k->tilt = 0; k->spin_a = k->spin_b = 0; k->half_shield = 1; motor_fire(w, r, k, WEAPON_SHIELD); return; }
    if (k->slide_free < r->tick) {
        k->push_side = near_zero(k->push_side * u->push_keeps_spun); k->push = near_zero(k->push * u->push_keeps_spun);
        if (!k->sunk && !k->blown_up) { k->speed = near_zero(k->speed * (k->spin_b ? u->u16C : u->push_keeps_spun)); if (k->spin_b && k->speed == 0) k->speed = 0.1f; }
        if (k->off_rails) k->speed = 1.2f;
    }
    if (!k->spin_b) motor_wheels(w, k, k->here ? r->pad[k->index].steer : 0);
    motor_move(w, r, k, 0); if (k->does == DOES_DRIVE) k->does = DOES_SPIN;
    if (k->does != DOES_SPIN) { if (!k->blown_up) { if (k->does == DOES_LEAP) k->spin_on = 1; else else_now(w, k, DOES_SPIN); } return; }
    if (k->held_until < r->tick && (k->spin_a || k->spin_b)) { float by = k->spin_a ? d->spin : d->spin * RULE(0x340); k->turned += k->spins_left ? by : -by; }
    put_down(w, k, k->body.pos);
}

/* What has been thrown up over it makes it sway from side to side. */
static void wade(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does_until < r->tick || !k->wades) { recover(w, r, k); return; }
    motor_wheels(w, k, k->here ? r->pad[k->index].steer : 0);
    if (!k->wades_left) { k->turned -= RULE(0x250); if (k->turned < -RULE(0x24C)) k->wades_left = 1; }
    else { k->turned += RULE(0x250); if (!(k->turned <= RULE(0x24C))) k->wades_left = 0; }
    k->speed *= RULE(0x254); motor_move(w, r, k, 0);
    if (!else_now(w, k, DOES_WADE)) put_down(w, k, k->body.pos);
}

/* Struck by lightning: it jolts until it stands. */
static void shocked(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules;
    if (k->does_until < r->tick) { motor_settle(w, k); k->shocked = k->jolts_down = k->jolts_left = 0; if (k->speed <= 0) k->speed = 0; k->half_shield = 1; motor_fire(w, r, k, WEAPON_SHIELD); return; }
    k->speed *= w->weapons[WEAPON_LIGHTNING].more;
    if (k->speed <= 0) k->rev = u->rev_idle;
    else { k->rev = most(k->rev - w->rev_down->to, u->rev_idle); motor_move(w, r, k, 0); if (else_now(w, k, DOES_SHOCK)) return; }
    k->shake_x = RULE(0x30C) + up_to(r, RULE(0x30C)); float high = RULE(0x310) + up_to(r, RULE(0x310));
    if (k->jolts_left) k->shake_x *= -1;
    k->jolts_left = one_of(r, 2) & 1;
    if (k->jolts_down) high *= -1;
    k->jolts_down = one_of(r, 2) & 1;
    V3 p = k->body.pos; p.y += high; put_down(w, k, p);
}

/* Through the air. The car goes by itself, and the kart with it. Returns whether it is still in the air. */
static int in_the_air(const MotorWorld* w, Race* r, Kart* k, MotorDoes does) {
    const MotorKind* d = w->kinds[k->index]; MotorBody* c = &k->car;
    if (k->tumbled >= (float)w->tumble[k->tumble].frames) {
        if (++k->tumble >= MOTOR_TUMBLES) { recover(w, r, k); c->pos.x += c->vel.x; c->pos.z += c->vel.z; return 0; }
        k->tumbled = -1; tell(r, k->index, SAY_LANDS, 0, (float)k->tumble); return 1;
    }
    k->speed *= RULE(0x2C4); float go = k->speed; if (does == DOES_TUMBLE && go >= 0 && go < 0.5f) go = 0.5f;
    float was = k->body.ground; motor_move(w, r, k, 0);
    if (else_now(w, k, does)) return 0;     /* it goes where the kart pointed before this step */
    V3 ahead = { k->body.ahead[0], k->body.ahead[1], k->body.ahead[2] }; MotorFaces walls = w->track->walls[k->part][k->wall_list];
    if (!(k->wall_far < RULE(0x2C8)) && walls.at) {
        V3 n = walls.at[k->wall_at].plane.n; float into = flat(k->body.ahead, n); if (go < 0) into = -into;
        if (!(into > 0)) {
            if (into < RULE(0x2CC)) go = -go;
            else { float f = dot3(k->body.ahead, n) * -2; ahead = (V3){ ahead.x + n.x * f, ahead.y + n.y * f, ahead.z + n.z * f }; }
        }
    }
    float back = d->turn_step;          /* and it turns back to where it goes */
    if (k->turned < 0) { k->turned += back; if (!(k->turned <= 0)) { k->turned = 0; back = 0; } } else if (k->turned > 0) { k->turned -= back; back = -back; if (k->turned < 0) { k->turned = 0; back = 0; } } else back = 0;
    k->heading += back; k->speed = go; c->vel.x = ahead.x * go; c->vel.z = ahead.z * go;
    float ground = k->body.ground, sinks = was - ground, over = c->pos.y - ground, step = RULE(0x2D8);
    if (!(over <= RULE(0x2D0))) c->pos.y -= go < 0 && sinks <= step ? step : sinks;
    else if (over < RULE(0x2D4)) c->pos.y = !(-sinks <= step) ? c->pos.y - sinks : c->pos.y + step;
    else if (go < 0) c->pos.y -= sinks;
    c->pos.x += c->vel.x; c->pos.z += c->vel.z;
    k->driver.pos = c->pos; k->body.pos.x = c->pos.x; k->body.pos.z = c->pos.z; motor_axes(&k->body);
    k->shadow_pos = (V3){ c->pos.x, -100000, c->pos.z };
    return 1;
}
/* In a column of lava: it slows down, burning, and the camera looks at it from the side; then it is blown into the air. */
static void burn(const MotorWorld* w, Race* r, Kart* k) {
    const MotorRules* u = w->rules; uint32_t left = k->does_until - r->tick;
    if (k->does_until < r->tick) { motor_settle(w, k); motor_again(w, r, k); return; }
    if (left == 70) { tell(r, k->index, SAY_BURST, WEAPON_BLAST, 1); motor_shake(r, k, 3, 3, 0.02f); tumble(w, r, k); k->tumbled = -1; return; }
    if (left < 70) { in_the_air(w, r, k, DOES_BURN); return; }
    motor_move(w, r, k, 0); if (else_now(w, k, DOES_BURN)) return;
    if ((float)k->does_until - 0.66f * u->fall_time < (float)r->tick) {
        k->push_side = near_zero(k->push_side * u->push_keeps_spun); k->push = near_zero(k->push * u->push_keeps_spun); k->speed = near_zero(k->speed * u->push_keeps_spun);
    }
    MotorEye* e = eye_of(r, k);
    if (e) {
        float* c = e->own; c[2] = least(c[2] + 0.058f, -1.5f); c[1] = least(c[1] + 0.0375f, 4.276f);
        if (k->burns_left) { c[4] = least(c[4] + 0.03125f, PI / 2); c[0] = most(c[0] - 0.14f, -7); }
        else { float a = c[4] - 0.03125f; if (a < 0) a += TURN; c[4] = most(a, 4.712389f); c[0] = least(c[0] + 0.14f, 7); }
        c[3] = least(c[3] + 0.00275f, 0.349f);
    }
    put_down(w, k, k->body.pos);
}

int motor_suffers(const MotorWorld* w, Race* r, Kart* k) {
    switch (k->does) {
    case DOES_SPIN: motor_spin(w, r, k); return 1;
    case DOES_WADE: wade(w, r, k); return 1;
    case DOES_TUMBLE: in_the_air(w, r, k, DOES_TUMBLE); return 1;
    case DOES_SHOCK: shocked(w, r, k); return 1;
    case DOES_BURN: burn(w, r, k); return 1;
    default: return 0;
    }
}

/* ---- Shots ---- */
static void end(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; if (!s->number) return;
    if (s->number == WEAPON_SHIELD) k->shielded = k->hidden = 0;
    if (s->number == WEAPON_BOOST || s->number == WEAPON_SHADOWS) k->boosting = 0;
    if (s->number == WEAPON_LEAP) { k->carried = 0; k->held_down = 1; k->fall = 0; }
    tell(r, s->owner, SAY_ENDS, s->number, 0); s->number = 0;
}
static void end_others(const MotorWorld* w, Race* r, const Kart* k, const MotorShot* but, int number) {
    for (int i = 0; i < r->shots; i++) { MotorShot* s = &r->shot[i]; if (s != but && s->number == number && s->owner == k->index) end(w, r, s); }
}

/* Whom a shot goes for: somebody near in front of it, and nearly on the same part of the track. */
static Kart* seek(const MotorWorld* w, Race* r, MotorShot* s) {
    const Kart* k = &r->kart[s->owner]; float cone = s->cone, best = FLT_MAX; int found = -1, parts = w->track->parts;
    for (int i = 0; i < r->count; i++) {
        const Kart* o = &r->kart[i]; if (i == k->index || out_of_reach(o)) continue;
        int by = 1; for (; by >= -1; by--) { int n = (k->part_next > 0 ? k->part_next : parts) + by; if (n >= parts) n -= parts; if (n == o->part_next) break; }
        if (by < -1) continue;
        float z = o->car.pos.z - s->model.pos.z, x = o->car.pos.x - s->model.pos.x, d = z * z + x * x, f = 1 / sqrtf(d); float c = flat(s->model.ahead, (V3){ x * f, 0, z * f });
        if (cone < 0 ? !(c <= cone) : c < cone) continue;
        if (d <= best && d <= s->range) { found = i; cone = c; best = d; }
    }
    s->target = found; return found < 0 ? 0 : &r->kart[found];
}
static void seeks(const MotorWorld* w, Race* r, MotorShot* s, float cone, float range) {
    s->homing = 1; s->cone = cone; s->range = range; s->most_turn = w->weapons[s->number].turn; s->gate = motor_gate_near(w->track, r->kart[s->owner].car.pos); seek(w, r, s);
}

/* From the car, the way it looks. */
static void leaves(const MotorWorld* w, Kart* k, MotorShot* s) {
    const MotorWeapon* m = &w->weapons[s->number]; const MotorBody* c = &k->car; float f = 1 / sqrtf(c->ahead[2] * c->ahead[2] + c->ahead[0] * c->ahead[0]);
    s->way = (V3){ c->ahead[0] * f, c->ahead[1], c->ahead[2] * f }; s->pace = m->pace; s->frame.pos = c->pos;
    if (!(k->speed <= 0)) {
        s->pace = most(k->speed, 1) * m->pace; float by = s->pace + m->more;
        s->frame.pos = (V3){ c->pos.x + s->way.x * by, c->pos.y + s->way.y * by, c->pos.z + s->way.z * by };
    }
    s->flying = 1; s->ang = s->frame.ang = c->ang; s->model.pos = s->frame.pos;
}

/* Something is fired: how it begins. Those that need a place have it in at. */
static MotorShot* fire_at(const MotorWorld* w, Race* r, Kart* k, int number, const MotorBody* at) {
    const MotorWeapon* m = &w->weapons[number]; const MotorTrack* t = w->track; if (number <= 0 || number >= MOTOR_WEAPONS || r->shots >= MOTOR_SHOTS) return 0;
    MotorShot* s = &r->shot[r->shots]; memset(s, 0, sizeof *s);
    s->number = number; s->owner = k->index; s->target = -1; s->until = in(r, m->life); s->next = in(r, RULE(0x228)); s->radius = m->reach;
    s->part = k->part; s->part_next = k->part_next; s->wall_list = k->wall_list; s->wall_at = k->wall_at; s->road_list = k->road_list; s->road_at = k->road_at;
    s->frame.size = s->model.size = (V3){ 1, 1, 1 }; motor_axes(&s->frame); s->model.ang.y = -PI / 2; motor_axes(&s->model); s->pace = 0;
    if (at) { s->frame = *at; s->frame.ang = k->car.ang; s->aimed = 1; }
    switch (number) {
    case WEAPON_SHIELD:
        if (k->shielded) end_others(w, r, k, s, WEAPON_SHIELD);
        k->aims_ahead = 1; k->shielded = 1; s->count = m->times; if (k->half_shield) { s->count = m->times / 2 + 1; if (!(s->count & 1)) s->count++; }
        s->next = in(r, m->more); k->half_shield = 0; k->hidden = 0;
        k->spin_on = k->pushed = k->spin_a = k->blown_up = k->spin_b = k->wades = k->wades_left = k->shocked = k->jolts_down = k->jolts_left = k->burns = k->burns_left = k->sunk = 0;
        for (int i = 0; i < r->views; i++) if (r->eye[i].kart == k->index) memcpy(r->eye[i].own, motor_camera(w, &r->eye[i]), sizeof r->eye[i].own);
        break;
    case WEAPON_BOOST: case WEAPON_SHADOWS:
        if (k->boosting) { end_others(w, r, k, s, WEAPON_BOOST); if (k->kind == 6) end_others(w, r, k, s, WEAPON_SHADOWS); }
        k->boosting = 1; k->rev = w->rules->rev_top; k->loud = 1; k->boost_more = m->more; k->boost_gain = m->pace; if (k->speed == 0) k->push += w->rules->u194;
        { MotorEye* e = eye_of(r, k); if (e) { s->quick = 0.5f; s->far = motor_camera(w, e)[8]; } }
        break;
    case WEAPON_LEAP:
        if (k->carried) return 0;
        k->air_until = r->tick + 120; k->held_down = 0; k->fall = FALL_LEAP; k->rise = k->glide = w->leap[1]; k->body.pos.y += w->leap[1]; k->carried = 1; { MotorEye* e = eye_of(r, k); if (e) e->follows = 0; }
        break;
    case WEAPON_FANS: case WEAPON_LIGHTNING: case WEAPON_BLAST: case WEAPON_QUAKE: case WEAPON_PUDDLE:
        if (k->strikes) end_others(w, r, k, s, number);
        k->strikes = 1; if (number == WEAPON_FANS) k->fans = 1;
        if (number == WEAPON_PUDDLE) {
            s->model.pos = at->pos; s->model.ang = at->ang; motor_axes(&s->model); memset(&s->frame, 0, sizeof s->frame); motor_axes(&s->frame); s->frame.pos = at->pos;
            float far = s->radius - RULE(0x288); s->size = RULE(0x288); s->grows = RULE(0x28C); s->alpha = 255; s->until = in(r, far / RULE(0x28C) + far / RULE(0x290) + 255.0f / (float)as_int(RULE(0x294))); s->next = in(r, RULE(0x284));
        }
        s->radius *= s->radius; break;
    case WEAPON_BLADE: case WEAPON_BLADE_BACK: case WEAPON_ICE: case WEAPON_SPEAR:
        leaves(w, k, s); if (number == WEAPON_BLADE_BACK) { s->ang.y += PI; s->way.x = -s->way.x; s->way.z = -s->way.z; }
        if (number != WEAPON_SPEAR) { seeks(w, r, s, RULE(0x338), RULE(0x33C)); break; }
        seeks(w, r, s, RULE(0x318), RULE(0x31C)); s->frame.pos = (V3){ s->frame.pos.x + s->way.x, s->frame.pos.y + s->way.y, s->frame.pos.z + s->way.z }; break;
    case WEAPON_GOO: {
        leaves(w, k, s); s->way = (V3){ k->body.ahead[0] * m->pace, RULE(0x280), k->body.ahead[2] * m->pace }; s->ground = s->frame.pos.y;
        Ground g = motor_ground(t, 0, s->part, s->part_next, s->road_list, s->road_at, s->frame.pos); s->road_list = g.list; s->road_at = g.at;
        if (g.face && (g.surface < 0x1F4 || g.surface >= 0x227)) s->ground += g.face->plane.n.y * reach_to(g.face, s->frame.pos);
        s->times = m->times; s->grows = -RULE(0x27C); break; }
    case WEAPON_BOMB:
        leaves(w, k, s); seeks(w, r, s, RULE(0x298), RULE(0x29C)); s->way = (V3){ k->body.ahead[0] * -m->pace, RULE(0x2AC), k->body.ahead[2] * -m->pace }; s->ang.y += PI;
        s->times = m->times; s->grows = -RULE(0x2A4); break;
    case WEAPON_VOMIT: s->frame = k->body; s->model.pos = k->body.pos; s->next = as_int(RULE(0x248)) ? (uint32_t)(int)RULE(0x248) : 0; k->vomits = 1; memset(r->puddle[k->index], 0, sizeof r->puddle[0]); break;
    case WEAPON_PULL: {
        Kart* o = &r->kart[r->speared]; s->target = o->index; V3 v = way_to(k->body.pos, o->car.pos); float a = motor_atan(v.x, v.z) - o->car.ang.y; while (a < 0) a += TURN; while (!(a <= TURN)) a -= TURN;
        s->ang.y = a; s->next = r->tick + (uint32_t)as_int(RULE(0x328)); break; }
    default: return 0;
    }
    s->serial = ++r->serial; r->shots++;
    tell(r, k->index, SAY_FIRE, number, heard(w, r, k, m->type == STAYS && !at ? k->car.pos : s->frame.pos));
    return s;
}
MotorShot* motor_fire(const MotorWorld* w, Race* r, Kart* k, int number) { return fire_at(w, r, k, number, 0); }

/* A bomb goes off, or what was thrown lands: once. */
static void leaves_behind(const MotorWorld* w, Race* r, MotorShot* s, Kart* k, V3 at, V3 ang, int number) {
    if (s->spent) return;
    s->spent = 1; s->flying = 0; MotorBody b = { .pos = at, .ang = ang, .size = { 1, 1, 1 } }; motor_axes(&b); fire_at(w, r, k, number, &b);
}
static void bursts(const MotorWorld* w, Race* r, MotorShot* s, Kart* k, V3 at) { if (s->number == WEAPON_BOMB) leaves_behind(w, r, s, k, at, s->shadow_ang, WEAPON_BLAST); }

/* The next step of what flies: after somebody, along the track, or straight on. */
static V3 flies_to(const MotorWorld* w, Race* r, MotorShot* s, const Kart* k) {
    const MotorTrack* t = w->track; V3 p = s->frame.pos, v; int goo = s->number == WEAPON_GOO, bomb = s->number == WEAPON_BOMB, spear = s->number == WEAPON_SPEAR;
    if (s->homing && !s->spent) {
        Kart* o = s->target >= 0 ? &r->kart[s->target] : seek(w, r, s);
        if (o) {
            if (o->does) { s->target = -1; goto straight; }
            v = (V3){ o->car.pos.x - p.x, o->car.pos.y - p.y, o->car.pos.z - p.z };
            if (bomb) { v.y = s->way.y; s->way.y += s->grows; }
            float f = 1 / sqrtf(v.y * v.y + v.x * v.x + v.z * v.z); v.x *= f; v.z *= f;
        } else {
            if (goo || bomb || spear || s->number == WEAPON_BLADE_BACK) goto straight;
            int by = -1; const MotorGate* g = 0;
            for (; by < 2; by++) {
                int n = (s->gate > 0 ? s->gate : t->gates) + by; if (n >= t->gates) n -= t->gates;
                g = &t->gate[n]; if (g->d - (g->way.z * p.z + g->way.x * p.x) > g->d - (g->way.z * g->on.z + g->way.x * g->on.x)) { by = n; break; }
                g = 0;
            }
            if (!g || flat(s->frame.ahead, g->way) < 0) goto straight;
            v = way_to(p, g->on); s->gate = by;
        }
        if (flat(s->frame.ahead, v) < 0.5f) { s->target = -1; goto straight; }
        float a = s->ang.y, to = motor_atan(v.x, v.z); if (a < 0) a += TURN;
        if (to < 0) to += TURN;
        a = wrap(a - to); a = most(least(a, s->most_turn), -s->most_turn);
        s->ang.y -= a; s->way.x = motor_sin(s->ang.y); s->way.z = motor_cos(s->ang.y);
        float pace = s->pace, up = s->way.y; if (spear) pace += k->speed;
        if (bomb) pace *= RULE(0x2A0); else up *= 0.5f * pace;
        return (V3){ p.x + s->way.x * pace, p.y + up, p.z + s->way.z * pace };
    }
straight:;
    float pace = s->pace; if (spear || goo) pace += k->speed;
    V3 to = { p.x + s->way.x * pace, p.y, p.z + s->way.z * pace };
    if (goo) { s->high += s->way.y; s->way.y += s->grows; if (s->way.y < 0) s->falling = 1; to.y = s->ground + s->high; }
    else if (bomb) { to.y = p.y + s->way.y; s->way.y += s->grows; }
    return to;
}

/* What the ground does to it. Returns whether it is over with it. */
static int on_ground(const MotorWorld* w, Race* r, MotorShot* s, Kart* k, V3* to, float* pitch) {
    int goo = s->number == WEAPON_GOO, bomb = s->number == WEAPON_BOMB;
    Ground g = motor_ground(w->track, 0, s->part, s->part_next, s->road_list, s->road_at, *to); s->road_list = g.list; s->road_at = g.at; if (!g.face) return 0;
    if (g.surface >= 0x1F4 && g.surface < 0x227) { if (r->tick + 20 < s->until) s->until = r->tick + 20; s->spent = 1; *pitch = 0; return 0; }
    V3 n = g.face->plane.n; float d = reach_to(g.face, *to); V3 hit = { to->x + n.x * d, to->y + n.y * d, to->z + n.z * d }, lies = lie_on(n); lies.z -= PI / 2;
    if (bomb) s->shadow_ang = lies; else s->model.ang = lies;
    if (goo || bomb) {
        if (s->until == r->tick) return 0;
        if (d < 0) {
            if (bomb) { if (s->times <= 0 && d <= -RULE(0x2B0)) bursts(w, r, s, k, s->model.pos); }
            else s->ground = hit.y;
            return 0;
        }
        if (goo) {
            if (!s->falling) { s->ground = hit.y; return 0; }
            to->x = hit.x; to->z = hit.z; to->y = 0.02f + hit.y; leaves_behind(w, r, s, k, *to, lies, WEAPON_PUDDLE); to->y = hit.y;
        }
        if (s->times < 0) { bursts(w, r, s, k, s->model.pos); return 0; }
        tell(r, s->owner, SAY_BOUNCE, s->number, heard(w, r, k, s->frame.pos)); s->times--; s->way.y *= goo ? 0 : -RULE(0x2A8); to->y += d;
        return goo;
    }
    if (fabsf(to->y - hit.y) < 4 && ((g.surface != 0x227 && g.surface != 0x228) || to->y < hit.y)) to->y = hit.y;
    *pitch = lie_on(seen_from(n, -s->ang.y)).x; return 0;
}

static void fly(const MotorWorld* w, Race* r, MotorShot* s) {
    const MotorWeapon* m = &w->weapons[s->number]; const MotorTrack* t = w->track; Kart* k = &r->kart[s->owner]; int spear = s->number == WEAPON_SPEAR;
    if (s->hit) {
        Kart* o = &r->kart[s->target]; strike(w, r, o, k, m, !side_from(&s->frame, o->car.pos));
        if (spear) { r->speared = o->index; motor_fire(w, r, k, WEAPON_PULL); } else bursts(w, r, s, k, on(s->model.pos, o->car.ahead, o->speed * RULE(0x2B4)));
        end(w, r, s); return;
    }
    if (!s->flying) { if (s->until == r->tick) bursts(w, r, s, k, s->model.pos); else if (s->until < r->tick) end(w, r, s); return; }
    V3 to; float pitch = 0;
    if (s->returning) {
        V3 c = k->car.pos, near = on(s->frame.pos, s->frame.ahead, -2); float pace = 2 * s->pace; if (dist2(c, near) < pace * pace) { end(w, r, s); return; }
        V3 v = { c.x - s->frame.pos.x, c.y - s->frame.pos.y, c.z - s->frame.pos.z }; float f = 1 / sqrtf(v.y * v.y + v.x * v.x + v.z * v.z);
        s->way = (V3){ v.x * f, v.y * f, v.z * f }; to = (V3){ s->frame.pos.x + s->way.x * s->pace, s->frame.pos.y + s->way.y * s->pace, s->frame.pos.z + s->way.z * s->pace };
        goto there;
    }
    to = flies_to(w, r, s, k);
    if (spear && !(dist2(k->car.pos, to) <= RULE(0x314))) { s->returning = 1; tell(r, s->owner, SAY_RETURNS, s->number, 1); }
    if (s->spent) goto there;
    s->part_next = motor_part(t, to, s->part); if (s->part_next < 0) { end(w, r, s); return; }
    const MotorFace* wall = motor_wall(t, s->part, s->part_next, &s->wall_list, &s->wall_at, to, s->pace != 0 ? s->pace : 1, (MotorSearch){ .lists = MOTOR_WALLS - 1 });
    if (wall && !(reach_to(wall, to) <= 0)) {
        V3 n = wall->plane.n;
        if (s->number == WEAPON_GOO || s->number == WEAPON_BOMB) {
            float f = (s->way.y * n.y + s->way.x * n.x + s->way.z * n.z) * -2; s->way = (V3){ s->way.x + n.x * f, s->way.y + n.y * f, s->way.z + n.z * f };
            to = (V3){ s->frame.pos.x + s->way.x * s->pace, s->frame.pos.y + s->way.y * s->pace, s->frame.pos.z + s->way.z * s->pace }; tell(r, s->owner, SAY_BOUNCE, s->number, 0);
        } else if (n.z * s->way.z + n.x * s->way.x <= 0 && r->tick + 5 < s->until) s->until = r->tick + 5;
    }
    if (on_ground(w, r, s, k, &to, &pitch)) { end(w, r, s); return; }
there:
    s->frame.pos = to; s->frame.ang.x = pitch; s->frame.ang.y = s->ang.y;
    s->model.pos = to; if (s->number != WEAPON_BOMB) s->model.pos.y += 1;
    s->model.ang.y = s->ang.y; float a = s->model.ang.x; if (!(a <= PI)) a -= TURN;
    if (a < -PI) a += TURN;
    s->model.ang.x = toward(a, pitch, 0.01f); s->part = s->part_next;
    if (s->until == r->tick) bursts(w, r, s, k, s->model.pos); else if (s->until < r->tick) end(w, r, s);
}

/* Harm all around: around the kart itself, or where something has burst or landed. */
static void harm(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; const MotorWeapon* m = &w->weapons[s->number]; const MotorBody* from = &s->frame; int fans = s->number == WEAPON_FANS, light = s->number == WEAPON_LIGHTNING;
    if (fans || light) {
        if (k->stops_boost) goto over;
        from = &k->body; V3 p = fans ? k->car.pos : k->body.pos; if (fans) p.y -= w->kinds[k->index]->height;
        s->model.pos = on(p, k->body.ahead, k->speed); s->model.ang = (V3){ k->lean_x + k->ang_x, k->lean_y + k->heading, k->lean_z + k->ang_z };
        if (light && k->here && --s->phase <= 0) { s->phase = as_int(RULE(0x304)) + one_of(r, as_int(RULE(0x308))); s->count ^= 1; }
    } else if (s->number == WEAPON_PUDDLE) {
        if (s->phase == 1) s->alpha = most(s->alpha - as_int(RULE(0x294)), 0);
        if (s->phase != 1 || s->grows != 0) {
            if (r->tick >= s->next) s->spent = 1;
            s->size += s->grows; float much = s->size * s->size;
            if (!(much <= s->radius) && s->phase <= 0) { much = s->radius; s->size = RULE(0x288); s->grows = RULE(0x290); s->phase = 1; }
            float size = 2 * sqrtf(much); s->model.size = (V3){ size, size, size };
        }
    }
    if (k->does != DOES_DRIVE && k->does != DOES_SPIN) goto over;
    if (!s->spent) for (int i = 0; i < r->count; i++) {
        Kart* o = &r->kart[i]; if (o == k || out_of_reach(o) || !(dist2(o->car.pos, from->pos) <= s->radius)) continue;
        strike(w, r, o, k, m, side_from(from, o->car.pos));
    }
    if (!k->stops_boost && r->tick < s->until) return;
over:
    end(w, r, s); put_away(k);
}

/* Blinking, and then it is over. */
static void shields(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; const MotorWeapon* m = &w->weapons[s->number];
    if (!k->does && k->shielded) {
        if (r->tick < s->next) return;
        if (--s->count >= 0) { k->hidden = !(s->count & 1); s->next = in(r, k->hidden ? m->pace : m->more); return; }
    }
    end(w, r, s); put_away(k);
}

/* The camera falls behind and sees wider, and the kart dips its tail; and then all of that goes back. */
static void boosts(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; const MotorKind* d = w->kinds[k->index]; MotorEye* e = eye_of(r, k);
    if (!s->ending) {
        if (!k->stops_boost && !k->does && !(k->speed < 0)) {
            if (e && !(s->far <= 10)) { s->far -= 0.2f; e->far = s->far; }
            if (s->falling) k->dip = least(k->dip + d->dip_step, 0); else { k->dip -= d->u164; if (k->dip < -d->u160) { k->dip = -d->u160; s->falling = 1; } }
            if (r->tick < s->until) return;
        }
        put_away(k); s->ending = 1;      /* and all that goes back begins at once */
    }
    int done = 0; k->dip += d->dip_step; if (!(k->dip <= 0)) { k->dip = 0; done = 1; }
    if (!e || k->does) done += 2;
    else {
        float usual = motor_camera(w, e)[8]; s->far += 0.2f; if (!(s->far < usual)) { s->far = usual; done++; }
        e->far = s->far; s->quick += 0.05f; if (!(s->quick < 1)) { e->follows = 1; done++; }
    }
    if (done >= 3) { end(w, r, s); put_away(k); }
}

/* High up, and down on the others: the ground shakes all around. */
static void leaps(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; MotorEye* e = eye_of(r, k);
    if (!k->does) {
        k->air += 1; k->rise -= k->rise <= 0 ? w->leap[0] : w->leap[2]; s->high += k->rise;
        if (!(s->high <= 0)) { k->body.pos.y = k->body.ground + s->high; return; }
        k->body.pos.y = k->body.ground; MotorBody b = { .pos = k->car.pos, .ang = k->car.ang, .size = { 1, 1, 1 } };
        if (!(k->speed <= 0)) b.pos = on(b.pos, k->body.ahead, k->speed * w->weapons[WEAPON_LEAP].more);
        motor_axes(&b); fire_at(w, r, k, WEAPON_QUAKE, &b); if (k->here) motor_shake(r, k, 3, 3, 0.02f);
    }
    if (e) e->follows = 1;
    k->rise = 0; end(w, r, s);
}

/* Puddles behind the kart, three by three. */
static void pours(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart* k = &r->kart[s->owner]; const MotorWeapon* m = &w->weapons[s->number]; MotorPuddle* p = r->puddle[k->index]; const MotorBody* b = &k->body; V3 from = s->model.pos; int all = m->times * m->each, gone = 0, done = 1;
    if (all > MOTOR_PUDDLES) all = MOTOR_PUDDLES;
    if (k->stops_boost) { end(w, r, s); put_away(k); return; }
    if ((int)s->next > 0 || k->does || k->surface >= 0x1F4 && k->surface < 0x227) s->next--;
    else {
        s->next = (uint32_t)m->every; const MotorFace* f = motor_last_face(w->track, k); V3 at = { 0, 0, 0 };
        for (int n = 0, to = s->count + m->each < all ? s->count + m->each : all; s->count < to; n++) {
            at.x = b->pos.x; at.z = b->pos.z; if (n) { float by = m->more + up_to(r, m->more); if (n & 1) by = -by; at.x += b->right[0] * by; at.z += b->right[2] * by; }
            if (f) at.y -= reach_along(f, at, (V3){ 0, -1, 0 }); else at.y = b->ground;
            at.y += RULE(0x264); MotorPuddle* q = &p[s->count++]; float least_size = 0.75f * m->pace;
            q->to = (V3){ at.x - from.x, at.y - from.y, at.z - from.z }; q->at = (V3){ b->pos.x - from.x, b->ground + RULE(0x264) - from.y, b->pos.z - from.z };
            q->size = s->radius; q->most = least_size + up_to(r, m->pace - least_size);
        }
    }
    for (int i = 0; i < s->count; i++) {
        MotorPuddle* q = &p[i];
        if (!s->ending) { if (!(q->size <= q->most)) continue; q->size += m->turn; }
        else {
            if (q->size <= 0) continue;
            q->size -= m->turn; if (q->size <= 0) { q->size = 0; continue; }
            if (q->size <= RULE(0x26C)) gone++;
            done = 0;
        }
        q->at.x += 0.05f * (q->to.x - q->at.x); q->at.y += 0.05f * (q->to.y - q->at.y); q->at.z += 0.05f * (q->to.z - q->at.z);
    }
    if (gone >= all) s->spent = 1;
    if (!s->spent) for (int i = 0; i < r->count; i++) {
        Kart* o = &r->kart[i]; if (o == k || out_of_reach(o)) continue;
        for (int j = 0; j < s->count; j++) if (dist2(o->car.pos, (V3){ p[j].at.x + from.x, 0, p[j].at.z + from.z }) < p[j].size * s->radius) { strike(w, r, o, k, m, one_of(r, 2) & 1); break; }
    }
    if (r->tick < s->until) return;
    if (!s->ending) { s->ending = 1; return; }
    if (done) { end(w, r, s); put_away(k); }
}

/* The spear has caught somebody: the two are torn towards each other, and the one who threw it past the other. */
static void pull(const MotorWorld* w, Race* r, MotorShot* s) {
    Kart *k = &r->kart[s->owner], *o = &r->kart[s->target]; const MotorBody *a = &k->car, *b = &o->car;
    if (k->does) { if (!(k->push <= RULE(0x334))) k->push = RULE(0x334); if (!(k->speed <= k->top)) k->speed = k->top; end(w, r, s); return; }
    if (s->next < r->tick) {
        o->push_side = s->way.x * RULE(0x330); o->push = s->way.z * RULE(0x330);
        V3 v = way_to(a->pos, b->pos); float side = flat(a->right, v); side += side < 0 ? 1 : -1; v.x += a->right[0] * side; v.z += a->right[2] * side;
        float f = 1 / sqrtf(v.z * v.z + v.x * v.x); v = seen_from((V3){ v.x * f, 0, v.z * f }, -k->heading); s->ang.x = v.x; s->ang.z = v.z; if (v.z < 0) { end(w, r, s); return; }
        k->push_side = v.x * RULE(0x334); k->push = v.z * RULE(0x334); s->pace = k->speed;
    }
    if (!s->pulls) { s->pulls = 1; s->way.y = s->ang.y < PI / 2 || !(s->ang.y <= 4.712389f) ? -0.5f : 0.5f; }
    else if (s->next == r->tick) { V3 v = seen_from(way_to(b->pos, a->pos), -o->heading); s->way.x = v.x; s->way.z = v.z; motor_fire(w, r, o, WEAPON_SHIELD); }
    s->model.pos = on(b->pos, b->ahead, s->way.y + o->speed); s->model.ang = b->ang; s->model.ang.y += s->ang.y;
}

void motor_shots(const MotorWorld* w, Race* r) {
    for (int i = 0; i < r->shots; i++) switch (r->shot[i].number) {      /* what is fired meanwhile has its first step as well */
        case 0: break;
        case WEAPON_SHIELD: shields(w, r, &r->shot[i]); break;
        case WEAPON_BOOST: case WEAPON_SHADOWS: boosts(w, r, &r->shot[i]); break;
        case WEAPON_LEAP: leaps(w, r, &r->shot[i]); break;
        case WEAPON_VOMIT: pours(w, r, &r->shot[i]); break;
        case WEAPON_PULL: pull(w, r, &r->shot[i]); break;
        case WEAPON_FANS: case WEAPON_LIGHTNING: case WEAPON_BLAST: case WEAPON_QUAKE: case WEAPON_PUDDLE: harm(w, r, &r->shot[i]); break;
        default: fly(w, r, &r->shot[i]); break;
    }
    int n = 0; for (int i = 0; i < r->shots; i++) if (r->shot[i].number) { if (i != n) r->shot[n] = r->shot[i]; n++; }
    r->shots = n;
}

/* A tumble as the converter leaves it: where it begins, and for each of three pieces how many frames, and a step for each. */
void motor_tumbles(MotorWorld* w, const void* from) { memcpy(w->tumble_from, from, 12); const int* at = (const int*)from + 3; for (int i = 0; i < MOTOR_TUMBLES; i++) { w->tumble[i] = (MotorTumble){ at[0], (const V3*)(at + 1) }; at += 1 + 3 * at[0]; } }

/* Things that go on their way by themselves between two steps. */
void motor_drift(const MotorWorld* w, Race* r) {
    for (int i = 0; i < r->shots; i++) {
        MotorShot* s = &r->shot[i]; motor_axes(&s->model);
        if (!s->aimed) { motor_axes(&s->frame); s->aimed = 1; }      /* only once: what counts as ahead of it for finding somebody stays as it was at the beginning */
    }
    for (int i = 0; i < r->count; i++) {
        Kart* k = &r->kart[i]; if (k->does != DOES_TUMBLE && !(k->does == DOES_BURN && k->does_until - r->tick <= 70)) continue;
        const MotorTumble* t = &w->tumble[k->tumble]; int at = (int)k->tumbled; MotorBody* c = &k->car; if (at >= t->frames || k->does == DOES_BURN && k->tumble == 1 && k->tumbled >= 13) continue;        /* a burning car stays as it lies halfway through the second */
        if (at >= 0) { V3 g = t->goes[at]; motor_axes(c); c->pos.x += g.x * c->right[0] + g.y * c->up[0] + g.z * c->ahead[0]; c->pos.y += g.x * c->right[1] + g.y * c->up[1] + g.z * c->ahead[1]; c->pos.z += g.x * c->right[2] + g.y * c->up[2] + g.z * c->ahead[2]; }
        k->tumbled += 1;
    }
}

/* Who is hit by what flies: whom it is after first, and then whoever is near. It takes effect when the shot has its turn. */
void motor_hits(const MotorWorld* w, Race* r) {
    int in_reach[MOTOR_KARTS], n = 0; for (int i = 0; i < r->count; i++) if (!out_of_reach(&r->kart[i])) in_reach[n++] = i;
    for (int i = r->shots - 1; i >= 0; i--) {
        MotorShot* s = &r->shot[i]; const MotorWeapon* m = &w->weapons[s->number]; if (!s->number || m->type != FLIES || s->spent || s->returning) continue;
        float reach = s->radius * most(s->pace, 1); reach *= reach; int found = -1;
        if (s->homing && s->number != WEAPON_BOMB && s->target >= 0 && dist2(s->model.pos, r->kart[s->target].car.pos) < reach) for (int j = 0; j < n; j++) if (in_reach[j] == s->target) found = s->target;
        for (int j = 0; j < n && found < 0; j++) if (in_reach[j] != s->owner && dist2(s->model.pos, r->kart[in_reach[j]].car.pos) < reach) found = in_reach[j];
        if (found >= 0) { s->hit = 1; s->target = found; }
    }
}

/* ---- Taking and firing ---- */
/* The button, or what a driver of the computer's does at a wish. */
void motor_press(const MotorWorld* w, Race* r, Kart* k) {
    if (k->does || r->tick < k->fire_from || k->shielded || !k->armed) return;
    k->armed = 0; MotorShot* s = motor_fire(w, r, k, (int)w->kinds[k->index]->u04); if (!s) return;
    int number = s->number; k->fire_from = in(r, w->weapons[number].pause); if (number == WEAPON_BLADE) motor_fire(w, r, k, WEAPON_BLADE_BACK);
}
/* Koins come and go on the spots that the original has for them. There every spot always has the same, and never is without. */
static int koin_dice(Race* r, int from, int to) { r->koin_seed = r->koin_seed * 1103515245u + 12345u; return from + (int)((r->koin_seed >> 16 & 0x7FFF) % (uint32_t)(to - from + 1)); }
static void koin_comes(Race* r, MotorKoin* c) {
    static const int odds[KOIN_KINDS] = { [KOIN_JADE] = 3, [KOIN_SAPPHIRE] = 3, [KOIN_RUBY] = 3, [KOIN_GOLD] = 1, [KOIN_PLATINUM] = 1, [KOIN_ONYX] = 1 };        /* of 12 */
    int all = 0, kind = 0; for (int i = 0; i < KOIN_KINDS; i++) all += odds[i];
    for (int n = koin_dice(r, 0, all - 1); n >= odds[kind]; kind++) n -= odds[kind];
    c->kind = kind; c->worth = koin_dice(r, 5, 100); c->since = r->tick; c->until = r->tick + 60 * koin_dice(r, 25, 50);
}
static void koin_goes(Race* r, MotorKoin* c, int from, int to) { c->kind = -1; c->since = r->tick; c->until = r->tick + 60 * koin_dice(r, from, to); }
void motor_koins_start(const MotorWorld* w, Race* r) {
    r->koin_seed = r->seed ^ 0x4B4F494E; r->koins = 0;
    for (int i = 0; i < w->track->pickups; i++) if (w->track->pickup[i].kind == PICK_KOIN && r->koins < MOTOR_KOINS) {
        MotorKoin* c = &r->koin[r->koins++]; if (koin_dice(r, 1, 3) > 1) koin_comes(r, c); else koin_goes(r, c, 5, 25);
    }
}
/* None goes while a player is near enough to be after it. */
static void koins_step(const MotorWorld* w, Race* r) {
    enum { NEAR = 80 }; int n = 0;
    for (int i = 0; i < w->track->pickups && n < r->koins; i++) if (w->track->pickup[i].kind == PICK_KOIN) {
        MotorKoin* c = &r->koin[n++]; int wanted = 0;
        if (c->kind >= 0 && r->tick + KOIN_GROWS == c->until) for (int j = 0; j < r->count; j++) wanted |= r->kart[j].here && dist2(w->track->pickup[i].at, r->kart[j].car.pos) < NEAR * NEAR;
        if (wanted) c->until += 60;
        if (r->tick >= c->until) { if (c->kind < 0) koin_comes(r, c); else koin_goes(r, c, 3, 12); }
    }
}
static MotorKoin* koin_at(const MotorTrack* t, Race* r, int at) { int n = 0; for (int i = 0; i < at; i++) n += t->pickup[i].kind == PICK_KOIN; return n < r->koins ? &r->koin[n] : 0; }
static void take(const MotorWorld* w, Race* r, Kart* k, int at) {
    const MotorPickup* p = &w->track->pickup[at]; uint32_t again = in(r, w->rules->u1A8[4]);
    if (p->kind == PICK_BOLT) { if (k->boosting || k->speed < 0 || r->tick < k->bolt_from) return; motor_fire(w, r, k, WEAPON_BOOST); k->bolt_from = again; }
    else if (p->kind == PICK_STAR) { if (k->armed || r->tick < k->star_from) return; k->armed = 1; if (k->here) k->star_from = again; }
    else { MotorKoin* c = koin_at(w->track, r, at); k->won[c->kind] += c->worth; tell(r, k->index, SAY_PICK, p->kind, (float)(c->worth * KOIN_KINDS + c->kind)); koin_goes(r, c, 8, 20); return; }
    tell(r, k->index, SAY_PICK, p->kind, (float)at);
}
void motor_pickups(const MotorWorld* w, Race* r) {
    const MotorTrack* t = w->track; r->picks_high += r->picks_step;
    if (!(r->picks_step > 0)) { if (r->picks_high < 0) { r->picks_high = 0; r->picks_step *= -1; } } else if (!(r->picks_high <= w->rules->u1A8[1])) { r->picks_high = w->rules->u1A8[1]; r->picks_step *= -1; }
    r->picks_turn += w->rules->u1A8[3]; if (!(r->picks_turn <= TURN)) r->picks_turn -= TURN;
    if (r->over) return;
    koins_step(w, r);
    for (int i = 0; i < t->pickups; i++) for (int j = 0; j < r->count; j++) {
        if (t->pickup[i].kind == PICK_KOIN) { const MotorKoin* k = koin_at(t, r, i); if (!k || k->kind < 0) break; if (!r->kart[j].here) continue; }        /* the computer's drivers leave them to the players */
        const MotorPickup* p = &t->pickup[i]; V3 c = r->kart[j].car.pos; float h = p->at.y - c.y; if (!(dist2(p->at, c) < p->reach) || !(h * h < p->reach)) continue;
        take(w, r, &r->kart[j], i); break;
    }
}

/* ---- The lava ---- */
void motor_columns(const MotorWorld* w, Race* r) {
    const MotorTrack* t = w->track; const MotorLava* l = t->lava; if (!l) return;
    int in_reach[MOTOR_KARTS], n = 0; for (int i = 0; i < r->count; i++) if (!out_of_reach(&r->kart[i])) in_reach[n++] = i;
    for (int i = 0; i < MOTOR_COLUMNS; i++) {
        MotorColumn* c = &r->column[i]; int hurts = 0;
        if (c->spot < 0) {
            c->timer += 1; if (c->timer < 0 || r->over) continue;
            c->timer = 0; c->spot = r->next_spot; c->high = l->from + t->spot[c->spot].at.y; r->next_spot += l->step; if (r->next_spot >= t->spots) r->next_spot -= t->spots;
            tell(r, 0, SAY_WARNS, i, 0);
        }
        V3 at = t->spot[c->spot].at; c->timer += 1; float now = c->timer;
        if (now < l->warns) { if (!(now + 1 < l->warns)) tell(r, 0, SAY_ERUPTS, i, 0); }
        else if (now < l->rises) { hurts = 1; c->high += l->rise; }
        else if (now < l->stands) hurts = 1;
        else if (now < l->sinks) { hurts = 1; c->high -= l->sink; }
        else { c->high = -10000; c->timer = -60 * l->wait - up_to(r, 60 * l->wait_more); c->spot = -1; }
        if (!hurts) continue;
        for (int j = 0; j < n; j++) {
            Kart* k = &r->kart[in_reach[j]]; if (k->does || !(dist2(at, k->car.pos) <= l->reach)) continue;
            motor_boost_ends(w, r, k); k->does = DOES_BURN; k->does_until = in(r, w->rules->fall_time); k->burns = 1; k->burns_left = k->body.pos.z < 233.74f; k->tumble = 0; k->tumbled = 0;
            tell(r, k->index, SAY_HIT, 0xFF, (float)i);
        }
    }
    for (int i = 0; i < r->count; i++) { MotorDoes d = r->kart[i].does; if (d != DOES_BURN && d != DOES_FALL && d != DOES_SINK) r->kart[i].burns = 0; }
    if (r->rumbles_at < r->tick) { r->rumbles_at = in(r, l->rumble + up_to(r, l->rumble_more)); tell(r, 0, SAY_RUMBLE, 0, 0.5f + up_to(r, 0.5f)); }
}

/* It tilts over from a push. */
void motor_tilts(const MotorWorld* w, Race* r, Kart* k) {
    const MotorKind* d = w->kinds[k->index]; if (!k->tilting) return;
    if (k->does != DOES_SLIDE || k->tilting == 1 && (k->slide_free < r->tick || k->speed < 0)) k->tilting = 2;
    if (k->tilting == 2 && k->tilts <= 0) { k->tilting = 0; return; }
    k->tilts = k->tilting == 1 ? least(k->tilts + d->pushed_tilt_up, d->pushed_tilt) : most(k->tilts - d->pushed_tilt_down, 0); k->tilt = k->spins_left ? k->tilts : -k->tilts;
}
