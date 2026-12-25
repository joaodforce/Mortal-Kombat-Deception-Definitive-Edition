/* What Motor Kombat's drivers take, throw and leave behind, as it is seen: the pickups on the track, each weapon's model, the columns of
   lava. Where all of it is comes from the race (src/motorarms.c); nothing here changes it. */
#include "math/mk_math.h"
#include "rw/rphanim.h"
#include "rw/rpskin.h"
#include "runtime/light.h"
#include "runtime/mk_obj.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern MkObj* arena_model_from(unsigned char* file, const char* name, int type, int fighters_lamps);
extern MkObj* load_arena_model(const char* name, int type);
extern void arena_pose(MkObj* object, const RwMatrix* bones);
extern RpHAnimHierarchy* arena_skeleton(MkObj* object, RpSkin** skin);

enum { THING = 0x7340, BONES = 32, SHOWN = 24 };
#define RULE(o) (w->rules->u218[((o) - 0x218) / 4])

/* A model of which one bone or many are placed by hand. Bones that nothing is said of are out of sight. */
typedef struct Thing { MkObj* o; int bones, tag[BONES]; RwMatrix bone[BONES]; } Thing;
typedef struct Shown { Thing t; int number, serial, part, old; V3 pos, ang, size; } Shown;       /* part: 0 the thing itself, 1 what goes with it: the spear's rope, the bomb's shadow, the ring around the lightning */
static struct {
    unsigned char* file;
    Thing pickup[2], koin[KOIN_KINDS]; MkObj* lava[MOTOR_COLUMNS];
    Shown shot[SHOWN]; int shots;
    struct { Shown shadows; float apart; } kart[MOTOR_KARTS];
    uint32_t dice;
    RwTexture* bolt[8]; MkObj* glow; int glows, flickers;
} s;

static unsigned int chance(unsigned int of) { s.dice = s.dice * 1103515245u + 12345u; return (s.dice >> 16) % of; }
static void nowhere(RwMatrix* m) { memset(m, 0, sizeof *m); m->pos.y = -10000; }
static void at(RwMatrix* m, V3 pos, V3 ang, float size) {
    memset(m, 0, sizeof *m); YXZ_angles_to_MKMATRIX((const Vec*)&ang, m);
    float* f[3] = { &m->right.x, &m->up.x, &m->at.x }; for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) f[i][k] *= size;
    m->pos.x = pos.x; m->pos.y = pos.y; m->pos.z = pos.z;
}
static void put(MkObj* o, V3 pos, V3 ang, V3 size) {
    if (!o) return;
    memcpy(&o->pos.value, &pos, 12); memcpy(&o->ang, &ang, 12); obj_set_scale(o, (Vec*)&size);
    o->flags.transform_dirty = 1; o->flags.bit08_7 = 1; update_mkobj(o);
}
static void show(MkObj* o, int on) { if (o) { if (on) unhide_obj(o); else hide_obj(o); } }
/* The original draws a weapon where it was a tick ago, and nothing of it in its first: its numbers reckon with that, so most lead by a kart's speed. */
static void put_late(Shown* q, V3 pos, V3 ang, V3 size) {
    if (q->old) put(q->t.o, q->pos, q->ang, q->size);
    show(q->t.o, q->old); q->pos = pos; q->ang = ang; q->size = size; q->old = 1;
}

/* As the original's models are lit, by its own flags: what lies on the track and what lava is by nothing but the colours painted on it, what
   flies by the track's lamps as well, and what has bones by the karts'. */
enum { BY_PAINT = 0, BY_TRACK = 1, BY_KARTS = 0x1004 };
static Thing thing(const char* name, int id, int from_track, unsigned int lit) {
    Thing t = { from_track ? load_arena_model(name, id) : arena_model_from(s.file, name, id, 0) };
    if (!t.o) return t;
    RpSkin* skin = 0; RpHAnimHierarchy* h = arena_skeleton(t.o, &skin);
    t.bones = h && skin ? h->numNodes < BONES ? h->numNodes : BONES : 0;
    if (getenv("MKD_MOTOR")) { printf("motor: %s has %d bones:", name, t.bones); for (int i = 0; i < t.bones; i++) printf(" %x", h->pNodeInfo[i].nodeID); printf("\n"); }
    for (int i = 0; i < t.bones; i++) t.tag[i] = h->pNodeInfo[i].nodeID & 0xFFF;
    obj_create_sobjs(t.o); t.o->light_flags = lit;
    if (getenv("MKD_MOTOR")) for (MkPtr* p = first_mkptr(&t.o->sobj_list); p; p = next_mkptr(p)) { MkSobj* b = (MkSobj*)p->hdr; printf("motor: %s part %x, %d corners, flags %x\n", name, b->id_flags, b->atomic->geometry->numVertices, b->atomic->geometry->flags); }
    return t;
}
/* The bones are numbered from 1, in whatever order they lie. */
static RwMatrix* bone(Thing* t, int number) { static RwMatrix none; for (int i = 0; i < t->bones; i++) if (t->tag[i] == number) return &t->bone[i]; return &none; }
static void poses(Thing* t) { for (int i = 0; i < BONES; i++) nowhere(&t->bone[i]); if (t->o && t->bones) { arena_pose(t->o, t->bone); V3 zero = { 0, 0, 0 }, one = { 1, 1, 1 }; put(t->o, zero, zero, one); } }

/* The disc's koin is red. What is red in its picture gets another kind's colour, as light and dark as it was; the rim's grey metal stays. */
static void dye(const Thing* t, int kind) {
    static const float colour[KOIN_KINDS][2][3] = {         /* of where it is dark, and of where it shines */
        [KOIN_PLATINUM] = {{150, 154, 162}, {250, 252, 255}}, [KOIN_ONYX] = {{34, 32, 36}, {112, 108, 116}}, [KOIN_SAPPHIRE] = {{20, 40, 190}, {110, 160, 255}},
        [KOIN_JADE] = {{10, 130, 30}, {110, 240, 120}}, [KOIN_GOLD] = {{190, 120, 8}, {255, 218, 90}}};
    if (!t->o || kind == KOIN_RUBY) return;
    for (MkPtr* p = first_mkptr(&t->o->sobj_list); p; p = next_mkptr(p)) {
        RpGeometry* g = ((MkSobj*)p->hdr)->atomic->geometry;
        for (int i = 0; i < g->matList.numMaterials; i++) {
            RwTexture* x = g->matList.materials[i]->texture; if (!x || !x->raster || !x->raster->unk04) continue;
            unsigned char* c = x->raster->unk04;
            for (int n = x->raster->unk0C * x->raster->unk10; n-- > 0; c += 4) {
                int grey = c[1] < c[2] ? c[1] : c[2]; float red = (c[0] - grey) / 255.0f, white = grey / 255.0f; if (c[0] < 24 || c[0] - grey < c[0] / 4) continue;
                float shine = fminf(1, white * 3), all = red + white;
                for (int k = 0; k < 3; k++) c[k] = (unsigned char)fminf(255, all * (colour[kind][0][k] + (colour[kind][1][k] - colour[kind][0][k]) * shine));
            }
        }
    }
}

void motorthings_load(unsigned char* file, const MotorWorld* w, const Race* r) {
    static const char* const lies[2] = { "RBOLT", "RSTAR" };
    static const struct { int number, part, most; const char* name; } models[] = { { WEAPON_BLADE, 0, 2, "BBLADE" }, { WEAPON_BLADE_BACK, 0, 2, "BBLADE" }, { WEAPON_PUDDLE, 0, 2, "GRNGOO" }, { WEAPON_VOMIT, 0, 1, "VOMITP" },
        { WEAPON_BOMB, 0, 1, "CBOMB" }, { WEAPON_BOMB, 1, 1, "CBSHDW" }, { WEAPON_FANS, 0, 1, "KSHIELD" }, { WEAPON_LIGHTNING, 0, 1, "ESHIELD" }, { WEAPON_LIGHTNING, 1, 1, "ERING" },
        { WEAPON_SPEAR, 0, 1, "SPEAR" }, { WEAPON_SPEAR, 1, 1, "SROPE" }, { WEAPON_PULL, 0, 1, "SPEAR" }, { WEAPON_PULL, 1, 1, "SROPE" }, { WEAPON_ICE, 0, 2, "ICEBALL" } };
    static const int whose[] = { 0, 0, 3, 1, 2, 2, 5, 7, 7, 8, 8, 8, 8, 9 };
    memset(&s, 0, sizeof s); s.file = file; s.dice = 0x4B415254; int id = THING, tried = getenv("MKD_MOTOR_FIRE") != 0;       /* a test may have the first driver fire what is somebody else's */
    for (int i = 0; i < 2; i++) { s.pickup[i] = thing(lies[i], id++, 0, BY_PAINT); poses(&s.pickup[i]); }
    for (int i = 0; i < KOIN_KINDS; i++) { s.koin[i] = thing("RKOIN", id++, 0, BY_PAINT); dye(&s.koin[i], i); poses(&s.koin[i]); }
    for (size_t m = 0; m < sizeof models / sizeof *models; m++) for (int i = 0; i < r->count; i++) if (r->kart[i].kind == whose[m] || (tried && i == 0)) for (int n = 0; n < models[m].most && s.shots < SHOWN; n++) {
        Shown* q = &s.shot[s.shots++]; q->t = thing(models[m].name, id++, 0, models[m].number == WEAPON_PUDDLE || models[m].number == WEAPON_VOMIT ? BY_KARTS : BY_TRACK); q->number = models[m].number; q->part = models[m].part; show(q->t.o, 0);
        int over = models[m].number; if (over == WEAPON_BLADE || over == WEAPON_BLADE_BACK || over == WEAPON_FANS || over == WEAPON_LIGHTNING) for (MkPtr* p = first_mkptr(&q->t.o->sobj_list); p; p = next_mkptr(p)) { sobj_set_priority((MkSobj*)p->hdr, 0x2D); if (over == WEAPON_LIGHTNING) ((MkSobj*)p->hdr)->flags.bit09_7 = 1; }      /* these are drawn over flames and smoke */
        if (models[m].number == WEAPON_VOMIT) {      /* of the karts' lamps the strongest does not reach it in the original: what the two others and the ambient light leave, 0.29 of each colour */
            poses(&q->t);
            for (MkPtr* p = first_mkptr(&q->t.o->sobj_list); p; p = next_mkptr(p)) { RpGeometry* g = ((MkSobj*)p->hdr)->atomic->geometry; for (int i = 0; i < g->matList.numMaterials; i++) { RwRGBA* c = &g->matList.materials[i]->color; c->red = 91; c->green = 96; c->blue = 112; } }
        }
    }
    for (int i = 0; i < r->count; i++) if (r->kart[i].kind == 6) { s.kart[i].shadows.t = thing("MBSHDW", id++, 0, BY_KARTS); poses(&s.kart[i].shadows.t); }
    if (w->track->lava) { 
        for (int i = 0; i < MOTOR_COLUMNS; i++) { s.lava[i] = load_arena_model("LAVA", id++); show(s.lava[i], 0); }
    }
}

static void show_pickups(const MotorWorld* w, const Race* r) {
    int n[3] = { 0, 0, 0 }; for (int i = 0; i < KOIN_KINDS; i++) show(s.koin[i].o, 0);
    for (int i = 0; i < w->track->pickups; i++) {
        const MotorPickup* p = &w->track->pickup[i]; Thing* t = 0; float size = 1; int number = ++n[p->kind];
        if (p->kind != PICK_KOIN) t = &s.pickup[p->kind];
        else for (int k = 0; k < KOIN_KINDS; k++) {        /* a model for each kind, with a bone for every spot */
            const MotorKoin* c = &r->koin[number - 1]; if (number > r->koins || c->kind != k) { nowhere(bone(&s.koin[k], number)); continue; }
            t = &s.koin[k]; show(t->o, 1); size = fminf(1, fminf((float)(r->tick - c->since), (float)(int)(c->until - r->tick)) / KOIN_GROWS);
        }
        if (!t) continue;
        V3 to = p->at, ang = { 0, r->picks_turn, 0 }; to.y += r->picks_high; at(bone(t, number), to, ang, fmaxf(size, 0.01f));
    }
}

/* The model for a shot: the one it had before, or the next free one. */
static Shown* shown_for(const MotorShot* m, int part) {
    Shown* free = 0;
    for (int i = 0; i < s.shots; i++) { Shown* q = &s.shot[i]; if (q->number != m->number || q->part != part) continue; if (q->serial == m->serial) return q; if (!q->serial && !free) free = q; }
    if (free) { free->serial = m->serial; free->old = 0; }
    return free;
}
static V3 ahead_of(const float* a, V3 p, float by) { return (V3){ p.x + a[0] * by, p.y + a[1] * by, p.z + a[2] * by }; }
static void show_rope(const MotorWorld* w, const Race* r, const MotorShot* m, Shown* q) {
    const Kart* k = &r->kart[m->owner]; V3 from = ahead_of(k->body.ahead, k->car.pos, k->speed + k->push + (m->returning ? 1 : 0)), to = ahead_of(m->model.ahead, m->model.pos, -RULE(0x324)), v = { to.x - from.x, to.y - from.y, to.z - from.z };
    float flat = sqrtf(v.x * v.x + v.z * v.z); V3 ang = { -atan2f(v.y, flat), atan2f(v.x, v.z), 0 }, size = { 1, 1, RULE(0x320) * flat }; put_late(q, from, ang, size);
}
static void show_shots(const MotorWorld* w, const Race* r) {
    for (int i = 0; i < s.shots; i++) { int there = 0; for (int j = 0; j < r->shots; j++) there |= r->shot[j].serial == s.shot[i].serial && r->shot[j].number == s.shot[i].number; if (!there) s.shot[i].serial = 0; }
    for (int j = 0; j < r->shots; j++) {
        const MotorShot* m = &r->shot[j]; const MotorWeapon* x = &w->weapons[m->number]; Shown *q = shown_for(m, 0), *with = shown_for(m, 1); if (!q) continue;
        V3 size = { m->model.size.x * x->scale, m->model.size.y * x->scale, m->model.size.z * x->scale }, one = { 1, 1, 1 }, still = { 0, 0, 0 };
        switch (m->number) {
        case WEAPON_VOMIT: {
            const MotorPuddle* p = r->puddle[m->owner]; put(q->t.o, m->model.pos, still, one); show(q->t.o, 1);
            for (int k = 0; k < MOTOR_PUDDLES; k++) if (k < m->count && p[k].size > 0) at(bone(&q->t, k + 1), p[k].at, still, p[k].size); else nowhere(bone(&q->t, k + 1));
            break; }
        case WEAPON_FANS: case WEAPON_LIGHTNING:
            put_late(q, m->model.pos, m->model.ang, size);
            if (with) put_late(with, m->model.pos, m->model.ang, one);
            break;
        default:
            put_late(q, m->model.pos, m->model.ang, size);
            if (with && m->number == WEAPON_BOMB) put_late(with, (V3){ m->model.pos.x, m->ground, m->model.pos.z }, m->shadow_ang, one); else if (with) show_rope(w, r, m, with);
        }
        if (m->number == WEAPON_PUDDLE) obj_for_all_atomics_set_material_alpha(q->t.o, m->alpha);
    }
    for (int i = 0; i < s.shots; i++) if (!s.shot[i].serial) show(s.shot[i].t.o, 0);
}

/* Raiden's dome is made of lightning: eight pictures that each of its six parts goes through from another one on. For who plays alone it also lights up what is around him, on and off. */
extern MkPtr* point_light_list;
extern RwTexture* motorhud_picture(const char* name);
extern void arena_glow_shines(MkObj* object, float bright);
static void show_lightning(const MotorWorld* w, const Race* r) {
    int lit = 0;
    for (int j = 0; j < r->shots; j++) {
        const MotorShot* m = &r->shot[j]; if (m->number != WEAPON_LIGHTNING) continue;
        Shown* q = shown_for(m, 0); if (!q || !q->t.o) continue;
        if (!s.bolt[0]) for (int i = 0; i < 8; i++) { char name[24]; snprintf(name, sizeof name, "KART_RAIDEN_BOLT_%03d", i); s.bolt[i] = motorhud_picture(name); }
        for (MkPtr* p = first_mkptr(&q->t.o->sobj_list); p; p = next_mkptr(p)) {
            MkSobj* b = (MkSobj*)p->hdr; RpGeometry* g = b->atomic->geometry; int part = b->id_flags & 0xFFF; if (part < 1 || part > 6) continue;
            RwTexture* t = s.bolt[((int)((float)(r->tick % 8000) * RULE(0x2F8)) + part * 5 % 3) & 7]; if (t) for (int i = 0; i < g->matList.numMaterials; i++) g->matList.materials[i]->texture = t;
        }
        const Kart* k = &r->kart[m->owner]; if (!k->here || r->views > 1) continue;
        if (!s.glow) { struct LightDefPoint lamp = { {2, 0, 3, {1, 1, 1, 1}}, RULE(0x300), {0, 0, 0} }; s.glow = load_light((LightDef*)&lamp.def, &point_light_list, 0); s.flickers = 0; if (!s.glow) continue; }
        const MotorBody* c = &k->car; V3 to = { c->pos.x - c->ahead[0], c->pos.y - c->ahead[1] + 1, c->pos.z - c->ahead[2] }; memcpy(&s.glow->pos.value, &to, 12); update_mkobj(s.glow); lit = 1;
        if (s.flickers-- <= 0) { s.flickers = 2 + (int)chance(5); s.glows = !s.glows; arena_glow_shines(s.glow, (float)s.glows); }
    }
    if (s.glow && !lit) { s.glow->hdr.typed_vtbl->destroy(&s.glow->hdr); s.glow = 0; }
}

/* Mileena's shadow karts come out of her own, one behind the other, and go back into it. */
static void show_shadows(const MotorWorld* w, const Race* r, int i) {
    const Kart* k = &r->kart[i]; Shown* q = &s.kart[i].shadows; Thing* t = &q->t; float* apart = &s.kart[i].apart; if (!t->o) return;
    int on = 0, back = 0; for (int j = 0; j < r->shots; j++) if (r->shot[j].number == WEAPON_SHADOWS && r->shot[j].owner == i) { on = 1; back = r->shot[j].ending; }
    if (!on || k->does) *apart = 0; else if (!back) *apart = fminf(*apart + RULE(0x2E8), RULE(0x2E4)); else *apart = *apart + RULE(0x2EC);
    if (!(on && *apart > 0 && !k->does)) { show(t->o, 0); q->old = 0; return; }
    put_late(q, k->car.pos, k->body.ang, (V3){ 1, 1, 1 });
    for (int b = 0; b < 4; b++) at(b ? bone(t, b) : &t->bone[0], (V3){ 0, 0, -*apart * (float)b }, (V3){ 0, 0, 0 }, 1);
}

static void show_lava(const MotorWorld* w, const Race* r) {
    V3 still = { 0, 0, 0 }, one = { 1, 1, 1 };
    for (int i = 0; i < MOTOR_COLUMNS && s.lava[i]; i++) { const MotorColumn* c = &r->column[i]; show(s.lava[i], c->spot >= 0); if (c->spot < 0) continue; V3 p = w->track->spot[c->spot].at; p.y = c->high; put(s.lava[i], p, still, one); }
}

void motorthings_step(const MotorWorld* w, const Race* r) {
    show_pickups(w, r); show_shots(w, r); show_lightning(w, r); show_lava(w, r);
    for (int i = 0; i < r->count; i++) show_shadows(w, r, i);
}
