/* Motor Kombat's flames, sparks and dust: the original's own effects (tools/armageddon.py writes them into the track's file) on the karts'
   pipes, wheels and sides. Everything a kart gives off moves along with it, as in the original. */
#include "math/mk_math.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_particle.h"
#include "motor.h"
#include "motorgame.h"
#include <stdio.h>
#include <string.h>

extern unsigned int fx_by_owner(const char* name, unsigned int owner);
extern MkPfx* pfx_from_handle(unsigned int handle);
extern PfxClone* pfx_create_clone(MkPfx* pfx);
extern void pfx_bind_render_to_obj(MkPfx* pfx, MkObj* obj, int flag), fx_reset_emit(unsigned int handle), fx_reset(unsigned int handle), fx_resume_emit(unsigned int handle);
extern void* arena_block(const char* name, int* size);

enum { DUSTS = 4 };
typedef struct Given { unsigned int handle; RwMatrix at; int on; } Given;      /* an effect and where it is */
static struct {
    const int32_t* noises; int roads;                   /* for each surface: skidding on it, rolling on it, its dust or -1 */
    const char (*dust)[12]; int dusts;                  /* the names of each kind of dust, two for each kart; the lava track has none */
    struct { RwMatrix pipe[2]; V3 wheel[2]; Given dust[DUSTS][2], sparks, flash; } kart[MOTOR_KARTS];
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
    memset(&e, 0, sizeof e);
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
}

void motorfx_show(int i, const Race* r, const MotorKind* kind, const RwMatrix* shell) {
    const Kart* k = &r->kart[i]; V3 turned = k->body.ang;
    for (int p = 0; p < 2; p++) { put(&e.kart[i].pipe[p], shell, &k->car, kind->smoke[p], k->shadow_ang); }
    int dusty = k->rolling > 0 && k->speed > 0 && k->surface > 0 && k->surface <= e.roads ? e.noises[(k->surface - 1) * 3 + 2] : -1;
    for (int d = 0; d < e.dusts && d < DUSTS; d++) for (int p = 0; p < 2; p++) { put(&e.kart[i].dust[d][p].at, shell, &k->car, e.kart[i].wheel[p], k->shadow_ang); turn_on(&e.kart[i].dust[d][p], d == dusty); }
    if (k->speed < 0) turned.y += 3.1415927f;
    put(&e.kart[i].sparks.at, 0, &k->car, kind->spark[k->scrape_right], turned);
    turn_on(&e.kart[i].sparks, k->scraping);
    Given* flash = &e.kart[i].flash;
    put(&flash->at, 0, &k->car, kind->hit[k->spins_left != k->pushed], k->body.ang);
    for (int s = 0; s < r->said_count; s++) if (r->said[s].what == SAY_RAM && r->said[s].how == 0 && r->said[s].kart == i && k->here) { turn_on(flash, 0); flash->on = 0; turn_on(flash, 1); }
}
