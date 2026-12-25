/* Motor Kombat's flames, sparks, dust, ice and explosions: the original's own effects (tools/armageddon.py writes them into the track's file) on the karts'
   pipes, wheels and sides, on what they throw and in the lava. What a kart gives off moves along with it; what several can have at once
   comes from up to eight places of one effect and stays in the air where it left them. Both as in the original. */
#include "math/mk_math.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_particle.h"
#include "motor.h"
#include "motorgame.h"
#include "motorown.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned int fx_by_owner(const char* name, unsigned int owner);
extern MkPfx* pfx_from_handle(unsigned int handle);
extern PfxClone* pfx_create_clone(MkPfx* pfx);
extern void pfx_bind_render_to_obj(MkPfx* pfx, MkObj* obj, int flag), fx_reset_emit(unsigned int handle), fx_reset(unsigned int handle), fx_resume_emit(unsigned int handle), fx_restart_emit(unsigned int handle);
extern unsigned int fx_next_emitter(unsigned int handle);
extern MkPfx* pfx_from_emitter(unsigned int handle);
extern PfxVmEmitter* pfx_get_emitter(PfxVm* vm, int index);
extern void* arena_block(const char* name, int* size);

enum { DUSTS = 4, KINDS = 24 };
typedef struct Given { unsigned int handle; RwMatrix at; int on; } Given;      /* an effect and where it is */
static struct {
    const int32_t* noises; int roads;                   /* for each surface: skidding on it, rolling on it, its dust or -1 */
    const char (*dust)[12]; int dusts;                  /* the names of each kind of dust, two for each kart; the lava track has none */
    struct { RwMatrix pipe[2]; V3 wheel[2]; Given dust[DUSTS][2], sparks, flash, struck, boost, took[3]; PfxClone* zapped; RwMatrix zap; unsigned int mist, trail; } kart[MOTOR_KARTS];
    struct { MkPfx* of; RwMatrix at[8]; } many[KINDS];
    struct { int serial; unsigned int handle; MotorBody was; } shot[MOTOR_SHOTS]; struct { unsigned int mist, cap, spray; } column[MOTOR_COLUMNS];
    unsigned int zap; int zapping; Given zzt;
    int koin[MOTOR_VIEWS];      /* what kind each player took last */
} e;

static unsigned int effect(const char* form, int number) {
    char name[24]; snprintf(name, sizeof name, form, number);
    unsigned int handle = fx_by_owner(name, 4);
    if (handle == 0) fprintf(stderr, "motor: no effect %s\n", name);
    return handle;
}
static void hang(Given* g, unsigned int handle, MkObj* car) {
    MkPfx* p = handle ? pfx_from_handle(handle) : 0;
    g->handle = handle; g->on = 0;
    if (p == 0) return;
    pfx_bind_render_to_obj(p, car, 0); p->bone_mat = &g->at;
    fx_reset(handle);
}
static void turn_on(Given* g, int on) {
    if (g->handle == 0 || g->on == on) return;
    g->on = on;
    if (on) fx_resume_emit(g->handle); else fx_reset_emit(g->handle);       /* what is in the air already goes on */
}

/* The next free place of an effect that several can have at once; it begins there. */
static RwMatrix* place_of(unsigned int handle) {
    MkPfx* p = handle ? pfx_from_emitter(handle) : 0; int n = handle >> 16 & 15; if (!p || n >= 8) return 0;
    for (int i = 0; i < KINDS; i++) if (e.many[i].of == p || !e.many[i].of) { e.many[i].of = p; return &e.many[i].at[n]; }
    return 0;
}
static void move(unsigned int handle, V3 to, V3 ang) { RwMatrix* m = place_of(handle); if (!m) return; memset(m, 0, sizeof *m); YXZ_angles_to_MKMATRIX((const Vec*)&ang, m); m->pos.x = to.x; m->pos.y = to.y; m->pos.z = to.z; }
static unsigned int begin(const char* name, V3 to, V3 ang) {
    unsigned int handle = fx_by_owner(name, 4), one = handle ? fx_next_emitter(handle) : 0; RwMatrix* m = place_of(one);
    if (getenv("MKD_MOTOR") && !m) printf("motor: %s %s\n", handle ? "no more of" : "no effect", name);
    if (!m) return 0;
    move(one, to, ang); pfx_get_emitter(&pfx_from_emitter(one)->vm, one >> 16 & 15)->transform = (void*)m; fx_restart_emit(one);
    return one;
}
static void end(unsigned int* handle) { if (*handle) fx_reset_emit(*handle); *handle = 0; }
unsigned int motorfx_begin(const char* name, V3 to, V3 ang) { return begin(name, to, ang); }
extern void fx_set(unsigned int handle, int field, float value), fx_set_param_v3(unsigned int handle, int parameter, float x, float y, float z);
/* What the disc's effect wants to know: which way its pieces fly, and where the ground is that they come to lie on. */
void motorfx_knows(const char* name, V3 way, float ground) { unsigned int all = fx_by_owner(name, 4); if (!all) return; fx_set(all, 0x204, ground); fx_set_param_v3(all, 0x201, way.x, way.y, way.z); }
void motorfx_move(unsigned int handle, V3 to, V3 ang) { if (handle) move(handle, to, ang); }
void motorfx_end(unsigned int* handle) { end(handle); }

/* One that is always there, seen at many places. */
void motorfx_stands(const char* name, const MotorSpot* at, int count) {
    static RwMatrix place[8]; unsigned int handle = effect(name, 0); MkPfx* p = handle ? pfx_from_handle(handle) : 0; if (!p) return;
    fx_reset(handle); fx_resume_emit(handle);
    for (int i = 0; i < count && i < 8; i++) {
        PfxClone* c = pfx_create_clone(p); if (!c) break;
        Vec none = { 0, 0, 0 }; memset(&place[i], 0, sizeof place[i]); YXZ_angles_to_MKMATRIX(&none, &place[i]); place[i].pos.x = at[i].at.x; place[i].pos.y = at[i].at.y; place[i].pos.z = at[i].at.z; c->matrix_copy = &place[i];
    }
}

/* The weather of a cold track: flakes round the eye wherever it is, and nearer ones that turn with it. */
extern void pfx_bind_emitter_to_obj(MkPfx* pfx, MkObj* obj, int flag);
static MkPfx* weather; static unsigned int flakes[2]; static int indoors;
void motorfx_snows(MkObj* eye) {
    unsigned int far = effect("snow", 0), near = effect("snow_overlay", 0); MkPfx *a = far ? pfx_from_handle(far) : 0, *b = near ? pfx_from_handle(near) : 0; if (!a || !b || !eye) return;
    pfx_bind_emitter_to_obj(a, eye, 0); fx_restart_emit(far); weather = a; flakes[0] = far; flakes[1] = near; indoors = 0;
    pfx_bind_render_to_obj(b, eye, 0); fx_restart_emit(near);
}
void motorfx_weather(V3 eye, int roofed) {
    if (!weather) return;
    if (roofed != indoors) { indoors = roofed; for (int i = 0; i < 2; i++) if (roofed) fx_reset_emit(flakes[i]); else fx_resume_emit(flakes[i]); }
    PfxMatrix* m = &weather->vm.matrix; for (int i = 0; i < 16; i++) m->elements[i / 4][i % 4] = i % 5 == 0; m->elements[3][0] = eye.x; m->elements[3][1] = eye.y; m->elements[3][2] = eye.z;
}

/* At a place in the space of m, which may itself lie in the space of the car; turned as ang says. */
static void put(RwMatrix* to, const RwMatrix* m, const MotorBody* car, V3 at, V3 ang) {
    if (m) at = (V3){ m->right.x * at.x + m->up.x * at.y + m->at.x * at.z + m->pos.x, m->right.y * at.x + m->up.y * at.y + m->at.y * at.z + m->pos.y, m->right.z * at.x + m->up.z * at.y + m->at.z * at.z + m->pos.z };
    memset(to, 0, sizeof *to); YXZ_angles_to_MKMATRIX((const Vec*)&ang, to);
    to->pos.x = car->pos.x + car->right[0] * at.x + car->up[0] * at.y + car->ahead[0] * at.z;
    to->pos.y = car->pos.y + car->right[1] * at.x + car->up[1] * at.y + car->ahead[1] * at.z;
    to->pos.z = car->pos.z + car->right[2] * at.x + car->up[2] * at.y + car->ahead[2] * at.z;
}

void motorfx_load(void) {
    int size = 0;
    memset(&e, 0, sizeof e); weather = 0;
    e.noises = arena_block("MOTOR_NOISES", &size); for (int i = 0; e.noises && i * 12 < size && e.noises[i * 3] != -1; i++) e.roads++;
    if ((e.dust = arena_block("MOTOR_DUST", &size))) e.dusts = size / (12 * 2 * MOTOR_KARTS);
}

void motorfx_kart(int i, const MotorKind* kind, int which, MkObj* car, const V3 wheels[2]) {
    static const char* const pipes[10] = {"klrjet", "kxsteam", "klbjet", "kyjet", "kxdsmk", "kmjet", "kxpink", "kbjet", "kxfire", "kxice"};
    unsigned int pipe = effect(pipes[which], 0); MkPfx* p = pipe ? pfx_from_handle(pipe) : 0;
    if (car == 0) return;
    if (p) {        /* made once for each driver, and shown at each of his kart's pipes */
        fx_reset(pipe); fx_resume_emit(pipe); p->flag_bits.skip_translucent_sort = 1;
        for (int k = 0; k < (kind->flags & 8 ? 1 : 2); k++) {
            PfxClone* c = pfx_create_clone(p);
            if (c) { c->bind_hdr = &car->hdr; c->bind_inst = car->hdr.instance; c->matrix_copy = &e.kart[i].pipe[k]; }
        }
    }
    for (int k = 0; k < 2; k++) { e.kart[i].wheel[k] = (V3){ wheels[k].x + kind->uF0.x, wheels[k].y + kind->uF0.y, wheels[k].z + kind->uF0.z }; 
        for (int d = 0; d < e.dusts && d < DUSTS; d++) hang(&e.kart[i].dust[d][k], effect(e.dust[(d * MOTOR_KARTS + i) * 2 + k], 0), car);
    }
    hang(&e.kart[i].sparks, effect("ksp%d", i + 1), car);
    hang(&e.kart[i].flash, i < MOTOR_VIEWS ? effect("KFSHY%d", i + 1) : 0, car);
    hang(&e.kart[i].struck, effect("KFSHW%d", i + 1), car); hang(&e.kart[i].boost, effect("kxspb%d", i + 1), car);
    static const char* const taken[3] = {"kpug%d", "kpuy%d", "kpur%d"}; for (int k = 0; k < 3; k++) hang(&e.kart[i].took[k], effect(taken[k], i + 1), car);
    if (!e.zap) { e.zap = effect("krdn_zap", 0); if (e.zap) fx_reset(e.zap); }
    if (which == 7) hang(&e.zzt, effect("krdn_zzt", 0), car);
    if ((p = e.zap ? pfx_from_handle(e.zap) : 0) && (e.kart[i].zapped = pfx_create_clone(p))) { PfxClone* c = e.kart[i].zapped; c->bind_hdr = &car->hdr; c->bind_inst = car->hdr.instance; c->matrix_copy = &e.kart[i].zap; e.kart[i].zap.pos.y = -10000; }
}
static void again(Given* g) { turn_on(g, 0); turn_on(g, 1); }
/* The cloud around who takes a koin is red, as the original's koins are: here it has the koin's own colour. particles.c asks for each effect. */
const unsigned char* motorfx_dye(const PfxVm* vm) {
    static const unsigned char colour[KOIN_KINDS][3] = {[KOIN_PLATINUM] = {150, 155, 170}, [KOIN_ONYX] = {26, 20, 36}, [KOIN_SAPPHIRE] = {30, 80, 255}, [KOIN_JADE] = {20, 220, 50}, [KOIN_GOLD] = {255, 170, 20}};
    if (!motor_on()) return 0;
    for (int i = 0; i < MOTOR_VIEWS; i++) if (e.koin[i] != KOIN_RUBY) { const MkPfx* p = e.kart[i].took[PICK_KOIN].handle ? pfx_from_handle(e.kart[i].took[PICK_KOIN].handle) : 0; if (p && &p->vm == vm) return colour[e.koin[i]]; }
    return 0;
}

/* Into the water, the lava or whatever there is under this track. */
static void splash(int track, V3 at, float ground) {
    static const struct { int track; const char* what[3]; } all[] = {{0x2B, {"splash", "splash_2", "splash_bubbles"}}, {0x2C, {"lsplash", "lava_fire"}}, {0x2D, {"splash", "splash_2", "splash_bubbles"}}};
    V3 none = { 0, 0, 0 }; at.y = ground; for (int i = 0; i < 3; i++) if (all[i].track == track) for (int k = 0; k < 3 && all[i].what[k]; k++) begin(all[i].what[k], at, none);
}
extern int motorwreck_black(const Kart* k);
void motorfx_show(int i, const MotorWorld* w, const Race* r, const MotorKind* kind, const RwMatrix* shell) {
    const Kart* k = &r->kart[i]; V3 turned = k->body.ang;
    for (int p = 0; p < 2; p++) { put(&e.kart[i].pipe[p], shell, &k->car, kind->smoke[p], k->shadow_ang); }
    int dusty = k->rolling > 0 && k->speed > 0 && k->surface > 0 && k->surface <= e.roads ? e.noises[(k->surface - 1) * 3 + 2] : -1;
    for (int d = 0; d < e.dusts && d < DUSTS; d++) for (int p = 0; p < 2; p++) { put(&e.kart[i].dust[d][p].at, shell, &k->car, e.kart[i].wheel[p], k->shadow_ang); turn_on(&e.kart[i].dust[d][p], d == dusty); }
    if (k->speed < 0) turned.y += 3.1415927f;
    put(&e.kart[i].sparks.at, 0, &k->car, kind->spark[k->scrape_right], turned);
    turn_on(&e.kart[i].sparks, k->scraping);
    Given* flash = &e.kart[i].flash;
    put(&flash->at, 0, &k->car, kind->hit[k->spins_left != k->pushed], k->body.ang);
    for (int s = 0; s < r->said_count; s++) if (r->said[s].what == SAY_RAM && r->said[s].how == 0 && r->said[s].kart == i && k->here) again(flash);
    V3 none = { 0, 0, 0 }; Given* struck = &e.kart[i].struck; put(&struck->at, 0, &k->car, kind->u138, k->body.ang);
    int boosted = 0, sparkles = 0; for (int j = 0; j < r->shots; j++) if (r->shot[j].owner == i) { boosted |= r->shot[j].number == WEAPON_BOOST; sparkles |= r->shot[j].number == WEAPON_LIGHTNING; }
    put(&e.kart[i].boost.at, 0, &k->car, kind->flame, k->body.ang); turn_on(&e.kart[i].boost, boosted);
    for (int j = 0; j < 3; j++) { Given* g = &e.kart[i].took[j]; put(&g->at, 0, &k->body, none, k->body.ang); }
    for (int s = 0; s < r->said_count; s++) if (r->said[s].kart == i) {
        const MotorSaid* m = &r->said[s];
        if (m->what == SAY_PICK && m->other == PICK_KOIN && i < MOTOR_VIEWS) e.koin[i] = (int)m->how % KOIN_KINDS;
        if (m->what == SAY_PICK && m->other < 3) again(&e.kart[i].took[m->other]);
        if (m->what == SAY_HIT && m->other != 0xFF && (m->how == WEAPON_BLADE || m->how == WEAPON_BLADE_BACK)) again(struck);
        if (m->what == SAY_HIT && m->other != 0xFF && m->how == WEAPON_ICE) { begin("kihit", k->car.pos, none); if (!e.kart[i].mist) e.kart[i].mist = begin("kimist", k->car.pos, none); }
        if (m->what == SAY_LAVA && (m->how == 1 || m->how == 3)) splash(w->track->id, m->how == 3 ? k->driver.pos : k->car.pos, 0.2f + k->body.ground);
    }
    if (e.kart[i].mist) { if (k->spin_b) move(e.kart[i].mist, k->car.pos, k->car.ang); else end(&e.kart[i].mist); }
    if (motorwreck_black(k)) { if (!e.kart[i].trail) e.kart[i].trail = begin("lbtrail", k->body.pos, k->body.ang); move(e.kart[i].trail, k->body.pos, k->body.ang); } else end(&e.kart[i].trail);
    if (k->does == DOES_SHOCK) put(&e.kart[i].zap, 0, &k->car, none, k->car.ang); else e.kart[i].zap.pos.y = -10000;
    if (k->kind == 7) { put(&e.zzt.at, 0, &k->car, none, k->car.ang); turn_on(&e.zzt, sparkles); }
}

/* What flies and what goes off, and the columns of lava. */
void motorfx_step(const MotorWorld* w, const Race* r) {
    int zapped = 0; V3 none = { 0, 0, 0 }; for (int i = 0; i < r->count; i++) zapped |= r->kart[i].does == DOES_SHOCK;
    if (e.zap && zapped != e.zapping) { e.zapping = zapped; if (zapped) fx_resume_emit(e.zap); else fx_reset_emit(e.zap); }
    for (int i = 0; i < MOTOR_SHOTS; i++) if (e.shot[i].serial) { int there = 0; for (int j = 0; j < r->shots; j++) there |= r->shot[j].serial == e.shot[i].serial && r->shot[j].number; if (!there) { end(&e.shot[i].handle); e.shot[i].serial = 0; } }
    for (int j = 0; j < r->shots; j++) {
        const MotorShot* m = &r->shot[j]; if (m->number != WEAPON_GOO && m->number != WEAPON_ICE) continue;
        const MotorBody* on = m->number == WEAPON_ICE ? &m->model : &m->frame;       // the goo's is on what flies, which is lower than what is seen of it
        int at = -1, room = -1; for (int i = 0; i < MOTOR_SHOTS; i++) { if (e.shot[i].serial == m->serial) at = i; else if (!e.shot[i].serial && room < 0) room = i; }
        if (at < 0 && (at = room) >= 0) { char goo[12]; snprintf(goo, sizeof goo, "kjcgg%d", m->owner + 1); e.shot[at].serial = m->serial; e.shot[at].was = *on; e.shot[at].handle = begin(m->number == WEAPON_ICE ? "ksz_icetrail" : goo, on->pos, on->ang); }
        if (at >= 0) { move(e.shot[at].handle, e.shot[at].was.pos, e.shot[at].was.ang); e.shot[at].was = *on; }       // where it is drawn: a tick behind, see put_late
    }
    for (int s = 0; s < r->said_count; s++) if (r->said[s].what == SAY_FIRE) {
        int number = r->said[s].other; const MotorShot* m = 0; for (int j = 0; j < r->shots; j++) if (r->shot[j].number == number && r->shot[j].owner == r->said[s].kart) m = &r->shot[j];
        if (m && number == WEAPON_BLAST) { begin("kbomb", m->frame.pos, m->frame.ang); begin("kbsmk", m->frame.pos, m->frame.ang); }
        if (m && number == WEAPON_QUAKE) begin("kgndp", m->frame.pos, m->frame.ang);
    }
    const MotorLava* l = w->track->lava; if (!l) return;
    for (int i = 0; i < MOTOR_COLUMNS; i++) {
        const MotorColumn* c = &r->column[i]; V3 low = c->spot >= 0 ? w->track->spot[c->spot].at : none, top = low; top.y = c->high; low.y -= 0.5f;
        int on = c->spot >= 0, out = on && c->timer >= l->warns;
        if (on && c->timer < l->rises) { if (!e.column[i].mist) e.column[i].mist = begin("lmist", low, none); } else end(&e.column[i].mist);
        if (out) { if (!e.column[i].cap) e.column[i].cap = begin("lcap", top, none); move(e.column[i].cap, top, none); } else end(&e.column[i].cap);
        low.y += 0.5f; if (out && c->timer < l->ends) { if (!e.column[i].spray) e.column[i].spray = begin("lsplatr", low, none); } else end(&e.column[i].spray);
    }
}
