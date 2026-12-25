/* What becomes of a kart that is blown up or burns: the car goes through the air by its own clips and the driver by his, whoever has stood in
   lava is black, he and his car, and what bursts leaves pieces that fly, bounce and fade. When it happens comes from the race; nothing here changes it. */
#include "math/mk_math.h"
#include "runtime/anim_api.h"
#include "runtime/anim_pdata.h"
#include "runtime/mk_obj.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <string.h>

extern MkObj* load_arena_model(const char* name, int type);
extern void *arena_block(const char* name, int* size), arena_pose(MkObj* object, const RwMatrix* bones), arena_ride(MkObj* rider, MkObj* on);
extern AnimPdata* animate_obj(MkObj* object, AnimScript* script, const int* bones, MkFlippedBoneMap* flipped, void* ground, float rate, int active);
extern void set_root_and_obj_movement_weights(AnimPdata* a, float root, float object);
extern int build_bones_tbl(MkObj* object, const int* bone_tags);
extern unsigned int motorfx_begin(const char* name, V3 to, V3 ang);
extern void motorfx_knows(const char* name, V3 way, float ground), motorfx_move(unsigned int handle, V3 to, V3 ang), motorfx_end(unsigned int* handle);

enum { MARKS = 0x7470, WRECK = 0x73C0, WRECKS = 4, PIECES = 8, WHEELS = 3, TUMBLES = 53, HIS_TUMBLES = 56 };      /* the clips, in the disc's order */
/* How a car bursts, as the disc has it. */
typedef struct Burst { int bounces; float sinks, life, whole, banner, u14, wheel_size, wheel_spin, spin, out_least, out_most, up, up_more, keeps, size, way[3], spread, marks_most, marks_grow; } Burst;
typedef struct Piece { MkSobj* s; V3 pos, vel, ang, turn; int still, wheel; } Piece;
typedef struct Wreck { MkObj* o[WHEELS]; Piece piece[PIECES + WHEELS]; int pieces; const Burst* b; float life, ground; unsigned int trail[2]; int heard; MkObj* mark; float marked; } Wreck;
typedef struct Body { MkObj *car, *driver, *burnt, *man; AnimPdata *flies, *clip; const RwMatrix* pose; float root, object, his; int tumbling, black; } Body;
static struct { const Burst* burst; Body of[MOTOR_KARTS]; Wreck wreck[WRECKS]; int next; AnimScript** clip; uint32_t dice; MkObj* mark[2][WRECKS]; } s;
static const int car_bones[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 };

static float up_to(float most) { s.dice = s.dice * 1103515245u + 12345u; return most * (float)(s.dice >> 16) / 65536; }
static float either_way(float most) { return up_to(2 * most) - most; }
static void show(MkObj* o, int on) { if (o) { if (on) unhide_obj(o); else hide_obj(o); } }
static void put(MkObj* o, V3 pos, V3 ang) {
    if (!o) return;
    memcpy(&o->pos.value, &pos, 12); memcpy(&o->ang, &ang, 12); o->flags.transform_dirty = 1; o->flags.bit08_7 = 1; update_mkobj(o);
}
static int in_the_air(const Race* r, const Kart* k) { return k->does == DOES_TUMBLE || k->does == DOES_BURN && k->does_until - r->tick < 70; }
int motorwreck_black(const Kart* k) { return k->does == DOES_BURN || k->burns && (k->does == DOES_FALL || k->does == DOES_SINK); }
int motorwreck_flies(int kart) { return s.of[kart].tumbling; }

void motorwreck_load(const MotorWorld* w, const Race* r, AnimScript** clips) {
    memset(&s, 0, sizeof s); s.clip = clips; s.dice = 0x4D4B5752; s.burst = arena_block("MOTOR_BURSTS", 0); int id = WRECK;
    if (!s.burst) return;
    if (w->track->lava) for (int i = 0; i < r->count; i++) {
        s.of[i].burnt = load_arena_model("BURNTKART", id++); s.of[i].man = load_arena_model("BURNTGUY", id++); show(s.of[i].burnt, 0); show(s.of[i].man, 0);
        if (s.of[i].burnt) s.of[i].burnt->light_flags = 0x400; if (s.of[i].man) s.of[i].man->light_flags = 0x400;       /* its own dim blue light, from everywhere */
    }
    int id2 = MARKS, wall = w->track->id == TRACK_LINKUEI;
    if (!w->track->lava) for (int n = 0; n < WRECKS; n++) { MkObj* o = s.mark[wall][n] = load_arena_model(wall ? "BLOOD_SPLAT" : "BODY_SPLAT", id2++); if (o) o->light_flags = 0x400; show(o, 0); }
    for (int n = 0; n < WRECKS; n++) for (int k = 0; k < WHEELS; k++) {       /* one model has all the pieces and a single wheel; the original shows that one three times */
        Wreck* x = &s.wreck[n]; MkObj* o = x->o[k] = load_arena_model("KAR_PARTS", id++); if (!o) continue;
        obj_create_sobjs(o); show(o, 0);
        for (MkPtr* p = first_mkptr(&o->sobj_list); p; p = next_mkptr(p)) {
            MkSobj* q = (MkSobj*)p->hdr; int wheel = (q->id_flags & 0xFFF) == 0; if (k && !wheel) { hide_sobj(q); continue; }
            if (x->pieces < PIECES + WHEELS) x->piece[x->pieces++] = (Piece){ .s = q, .wheel = wheel ? k + 1 : 0 };
        }
    }
}
/* The kart's own models: car_pose is how its bones are turned by hand while it drives. */
void motorwreck_kart(int i, MkObj* car, const RwMatrix* car_pose, MkObj* driver, AnimPdata* his, const int* his_bones) {
    Body* b = &s.of[i]; b->car = car; b->pose = car_pose; b->driver = driver; b->clip = his; if (his) { b->root = his->root_movement_weight; b->object = his->obj_movement_weight; }
    if (car && s.clip[TUMBLES]) { b->flies = animate_obj(car, s.clip[TUMBLES], car_bones, 0, 0, 0, 1); if (b->flies) set_root_and_obj_movement_weights(b->flies, 0, 0); }       /* the race itself knows how far it goes */
    if (b->man) build_bones_tbl(b->man, his_bones);
    if (b->burnt && car) arena_ride(b->burnt, car);
}

extern void motorsound_piece(void);
static void bursts(const Kart* k, const Burst* b, const char* const effects[3], const V3* to) {
    Wreck* x = &s.wreck[s.next++ % WRECKS]; V3 none = { 0, 0, 0 }, way = { b->way[0], b->way[1], b->way[2] };
    if (to) way = *to; else if (b == s.burst) { float side = k->speed < 0 ? -1 : k->speed > 0; way = (V3){ sinf(k->car.ang.y) * side, 0, cosf(k->car.ang.y) * side }; }      /* on it goes, as it went */
    x->b = b; x->life = b->life; x->ground = k->body.ground; x->heard = k->here;
    for (int i = 0; i < x->pieces; i++) {
        Piece* p = &x->piece[i]; float a = p->wheel ? (float)(p->wheel - 2) * b->wheel_spin * 0.017453292f : either_way(b->spread), out = b->out_least + up_to(b->out_most - b->out_least), size = p->wheel ? b->wheel_size : b->size;
        p->pos = k->car.pos; p->vel = (V3){ (way.x * cosf(a) + way.z * sinf(a)) * out, b->up + up_to(b->up_more), (way.z * cosf(a) - way.x * sinf(a)) * out }; p->still = 0;
        p->ang = none; p->turn = p->wheel ? (V3){ either_way(b->wheel_spin) * 0.017453292f, 0, either_way(b->wheel_spin) * 0.017453292f } : (V3){ either_way(b->spin), either_way(b->spin), 0 };
        p->s->scale = (Vec){ size, size, size }; p->s->flags.scale_enabled = 1;
    }
    for (int i = 0; i < 2; i++) { motorfx_end(&x->trail[i]); x->trail[i] = motorfx_begin("kart_k_expl_trl", k->car.pos, none); }
    V3 half = { way.x * 0.5f, way.y * 0.5f, way.z * 0.5f }; for (int i = 0; i < 3; i++) if (effects[i]) { motorfx_knows(effects[i], half, x->ground); motorfx_begin(effects[i], k->car.pos, none); }
}

/* Under a heavy thing or on a wall: what bursts leaves its mark there, which spreads. */
static void marks(const Kart* k, int wall, const char* const effects[3]) {
    float yaw = k->driver.ang.y + 3.1415927f; V3 way = { s.burst[0].way[0], s.burst[0].way[1], s.burst[0].way[2] }, out = { sinf(yaw), 0, cosf(yaw) }; Wreck* x = &s.wreck[s.next % WRECKS];
    bursts(k, &s.burst[0], effects, wall ? &out : &way); show(x->mark, 0); x->mark = s.mark[wall][x - s.wreck]; x->marked = 1; V3 none = { 0, 0, 0 };
    if (wall) put(x->mark, (V3){ k->driver.pos.x - 0.2f * out.x, k->driver.pos.y + 1, k->driver.pos.z - 0.2f * out.z }, (V3){ 0, yaw, 0 }); else put(x->mark, k->shadow_pos, none);
    if (x->mark) { V3 one = { 1, 1, 1 }; obj_set_scale(x->mark, (Vec*)&one); }
}
static void spreads(Wreck* x, int alpha) {
    if (!x->mark) return;
    int over = x->life <= 0; show(x->mark, !over); if (over) { x->mark = 0; return; }
    x->marked = fminf(x->marked + x->b->marks_grow, x->b->marks_most); Vec size = { x->marked, x->marked, x->marked }; obj_set_scale(x->mark, &size); x->mark->flags.transform_dirty = 1; update_mkobj(x->mark);
    obj_for_all_atomics_set_material_alpha(x->mark, alpha);
}

static void fly(Wreck* x) {
    const Burst* b = x->b; if (!b) return;
    x->life -= 1; int over = x->life <= 0, gone = x->life > b->life - b->whole ? 255 : (int)(255 * x->life / (b->life - b->whole)); float floor = x->ground + 0.4f;
    for (int i = 0; i < WHEELS; i++) show(x->o[i], !over);
    spreads(x, gone);
    if (over) { for (int i = 0; i < 2; i++) motorfx_end(&x->trail[i]); x->b = 0; return; }
    for (int i = 0, n = 0; i < x->pieces; i++) {
        Piece* p = &x->piece[i];
        if (p->wheel) p->pos = (V3){ p->pos.x + p->vel.x, p->pos.y + p->vel.y, p->pos.z + p->vel.z };        /* a wheel moves before it falls, the others after */
        if (!p->still) p->vel.y -= 0.006f;
        if (p->pos.y <= floor && p->vel.y <= 0) {
            if (!b->bounces) { if (p->wheel) { p->vel = (V3){ 0, -b->sinks, 0 }; p->still = 1; } else { p->still = 1; p->vel = (V3){ 0, 0, 0 }; p->pos.y -= b->sinks; } p->turn = (V3){ 0, 0, 0 }; }
            else if (p->wheel) { p->pos.y = floor; p->vel.y *= -0.8f; }
            else if (!p->still) {
                if (x->heard) motorsound_piece();
                p->vel = (V3){ p->vel.x * b->keeps, p->vel.y * -b->keeps, p->vel.z * b->keeps }; p->pos.y = x->ground + 0.5f;
                if (p->vel.x * p->vel.x + p->vel.y * p->vel.y + p->vel.z * p->vel.z <= 0.005f) { p->vel = p->turn = (V3){ 0, 0, 0 }; p->still = 1; }
            }
        }
        if (!p->wheel) p->pos = (V3){ p->pos.x + p->vel.x, p->pos.y + p->vel.y, p->pos.z + p->vel.z };
        p->ang = (V3){ p->ang.x + p->turn.x, p->ang.y + p->turn.y, p->ang.z + p->turn.z };
        memcpy(&p->s->pos, &p->pos, 12); memcpy(&p->s->ang, &p->ang, 12); p->s->flags.pos_dirty = p->s->flags.ang_dirty = 1; update_mksobj(p->s);
        RpGeometry* g = p->s->atomic->geometry; for (int m = 0; m < g->matList.numMaterials; m++) g->matList.materials[m]->color.alpha = (unsigned char)gone;
        if (!p->wheel && n < 2) motorfx_move(x->trail[n++], p->pos, (V3){ 0, 0, 0 });
    }
}

/* Of a tumble's three pieces the one it is in, at the picture it has come to. */
static void pose(AnimPdata* a, AnimScript* script, float frame) {
    if (!a || !script) return;
    if (a->script != script) set_anim_script(a, script, 3);
    a->step = 0; a->frame = fminf(fmaxf(frame, 0), a->high_frame); pose_anim(a, 0);
}

void motorwreck_step(const MotorWorld* w, const Race* r) {
    static const char* const blown[3] = { "kart_k_expl_gore", "kart_k_expl", "kart_k_smoke" }; static const char* const sunk[3] = { 0, "kart_k_expl2", 0 };
    for (int i = 0; i < r->said_count; i++) {
        const MotorSaid* m = &r->said[i]; if (!s.burst) break;
        if (m->what == SAY_BURST) bursts(&r->kart[m->kart], &s.burst[0], blown, 0);
        else if (m->what == SAY_FLAT || m->what == SAY_SPLAT) marks(&r->kart[m->kart], m->what == SAY_SPLAT, blown);
        else if (m->what == SAY_LAVA && m->how == 2) bursts(&r->kart[m->kart], &s.burst[1], sunk, 0);
    }
    for (int i = 0; i < WRECKS; i++) fly(&s.wreck[i]);
    for (int i = 0; i < r->count; i++) {
        const Kart* k = &r->kart[i]; Body* b = &s.of[i]; int air = in_the_air(r, k), black = motorwreck_black(k) && b->man;
        if (black != b->black && b->clip) { b->clip->obj = black ? b->man : b->driver; b->clip->obj_instance = b->clip->obj->hdr.instance; }        /* the black figure takes over what the driver does */
        b->black = black; show(b->burnt, black); show(b->man, black);
        if (black) { const float* a = k->car.ahead; put(b->burnt, k->car.pos, k->car.ang); put(b->man, (V3){ k->car.pos.x + a[0] * k->speed, k->car.pos.y + a[1] * k->speed, k->car.pos.z + a[2] * k->speed }, k->car.ang); }
        if (b->flies && air != b->tumbling) arena_pose(b->car, air ? 0 : b->pose);
        if (b->clip && air != b->tumbling) set_root_and_obj_movement_weights(b->clip, air ? 0 : b->root, air ? 0 : b->object);       /* his clip would take him as far again as the car's */
        b->tumbling = air;
        if (air && k->tumble < MOTOR_TUMBLES && k->tumbled >= 0) {
            b->his = k->does == DOES_BURN && k->tumbled >= 13 && b->his >= 13 && k->tumble == 1 ? b->his + 1 : k->tumbled;      /* only the car lies still; he moves on */
            pose(b->flies, s.clip[TUMBLES + k->tumble], k->tumbled); pose(b->clip, s.clip[HIS_TUMBLES + k->tumble], b->his);
        }
    }
}
