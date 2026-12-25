/* What moves on Motor Kombat's tracks, as it is seen: the jungle's heavy things, the desert's stone and the signs that tell which way it comes,
   the gong and its icicles, what is left of a fence. Where all of it is comes from the race (src/motordanger.c); nothing here changes it. */
#include "game/game_info.h"
#include "math/mk_math.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_plugins.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern MkObj* load_arena_model(const char* name, int type);
extern unsigned int motorfx_begin(const char* name, V3 to, V3 ang);
extern void motorfx_end(unsigned int* handle), motorfx_stands(const char* name, const MotorSpot* at, int count);

enum { SCENE = 0x7440, HEAVIES = 12, WAYS = 3, SCRAPS = 24, FENCES = 4, FENCE_PIECES = 0xE75 };
enum { BY_ITSELF = 0x400, BY_TRACK = 1 };        /* its own dim blue light, from everywhere; and the track's lamps */
enum { SHAKES = 1, POUNDS = 3 };
#define OWN(o) (w->track->own[(o) / 4])
/* A fence that a kart went through: every part of it flies by itself, bounces once, lies there and fades. */
typedef struct Scrap { MkSobj* s; V3 pos, vel, ang, turn; int bounced, still; } Scrap;
typedef struct Fence { MkObj* o; Scrap scrap[SCRAPS]; int scraps, on, lies, alpha; float ground; } Fence;
static struct {
    MkObj *heavy[HEAVIES], *mark[MOTOR_HEAVY], *sign[WAYS * 2], *stone, *cap, *gong, *icicle[MOTOR_ICICLES]; int heavies;
    Fence fence[FENCES]; int next; uint32_t broken, dice; unsigned int trail[MOTOR_ICICLES];
} s;
static const V3 none = { 0, 0, 0 };

static float either_way(float most) { s.dice = s.dice * 1103515245u + 12345u; return most * ((float)(s.dice >> 16) / 32768 - 1); }
static void show(MkObj* o, int on) { if (o) { if (on) unhide_obj(o); else hide_obj(o); } }
static void put(MkObj* o, V3 pos, V3 ang) {
    if (!o) return;
    memcpy(&o->pos.value, &pos, 12); memcpy(&o->ang, &ang, 12); o->flags.transform_dirty = 1; o->flags.bit08_7 = 1; update_mkobj(o);
}
static MkObj* model(const char* name, int* id, unsigned int lit) { MkObj* o = load_arena_model(name, SCENE + (*id)++); if (o) { o->light_flags = lit; put(o, none, none); } return o; }
static MkObj* on_ground(const char* name, int* id, float y) { MkObj* o = model(name, id, BY_TRACK); put(o, (V3){ 0, y, 0 }, none); return o; }
/* In front of the ground. */
static void over(MkObj* o, int priority) {
    if (!o) return;
    obj_create_sobjs(o);
    for (MkPtr* p = first_mkptr(&o->sobj_list); p; p = next_mkptr(p)) sobj_set_priority((MkSobj*)p->hdr, priority);
}

/* Fences that are whole again when a new race begins. */
static void mend(void) { for (int i = 0; i < 32; i++) if (s.broken >> i & 1) unhide_sobj_by_sobj_id(g_game_info.bgnd_obj, FENCE_PIECES + (unsigned int)i); s.broken = 0; }

/* The flames of a track: a picture on each, one of sixteen after another, always turned to the camera. */
enum { FLAMES = 50, PICTURES = 16 };
extern RwTexture* motorhud_picture(const char* name);
static struct { RpMaterial* on[FLAMES]; int began[FLAMES], count; RwTexture* picture[PICTURES]; int lit; } fire;
static void light_fires(int track) {
    static const struct { int track, first, last; const char* name; } all[] = { { TRACK_LINKUEI, 3401, 3418, "MTR_LK_FIRE" }, { TRACK_VOLCANO, 3401, 3407, "VT_FIRE" }, { TRACK_JUNGLE, 3101, 3150, "JT_FIRE" }, { TRACK_MOTORTOWN, 3101, 3119, "BT_FIRE" } };
    memset(&fire, 0, sizeof fire); fire.lit = 1;
    for (int i = 0; i < PICTURES; i++) { char name[24]; snprintf(name, sizeof name, "KART_SINGLEFIRE_%03d", i); if (!(fire.picture[i] = motorhud_picture(name))) return; }
    for (unsigned k = 0; k < sizeof all / sizeof *all; k++) if (all[k].track == track) for (int id = all[k].first; id <= all[k].last; id++) {
        MkSobj* q = obj_create_sobjs_by_id(g_game_info.bgnd_obj, id); if (!q || !q->atomic->geometry) continue;
        RpMaterialList* m = &q->atomic->geometry->matList; q->flags.bit09_5 = 1; sobj_set_priority(q, 0x2D);
        for (int i = 0; i < m->numMaterials && fire.count < FLAMES; i++) if (m->materials[i]->texture && !strcasecmp(m->materials[i]->texture->name, all[k].name)) { fire.began[fire.count] = (int)(either_way(1) + 1) * 3 / 2; fire.on[fire.count++] = m->materials[i]; }
    }
    if (getenv("MKD_MOTOR")) printf("motor: %d flames\n", fire.count);
}
static void burn(int track, uint32_t tick) {
    if (!fire.lit) light_fires(track);       /* the pictures lie with the display's, which is read after the track */
    for (int i = 0; i < fire.count; i++) fire.on[i]->texture = fire.picture[((int)((float)(tick % 1600) * 0.3f) + fire.began[i]) & (PICTURES - 1)];
}

/* The red strips on the road, where it is dangerous to leave it, fade and come back all the time. */
static MkObj* strips;
void motorscene_strips(MkObj* o) { strips = o; if (o) { o->pos.value.y = 0.02f; o->flags.transform_dirty = 1; } }
static void pulsate(int track, uint32_t tick) {
    enum { STAYS = 30, FAINT = 10, LEAST = 100, FADES = 6, COMES = 5 };
    if (!strips) return;
    int most = track == TRACK_JUNGLE || track == TRACK_MOTORTOWN ? 200 : 255, down = (most - LEAST + FADES - 1) / FADES, up = (most - LEAST) / COMES, t = (int)(tick % (uint32_t)(STAYS + down + FAINT + up)), a = most;
    if ((t -= STAYS) >= 0) { a = most - FADES * t; if ((t -= down) >= 0) { a = LEAST; if ((t -= FAINT) >= 0) a = LEAST + COMES * t; } }
    obj_for_all_atomics_set_material_alpha(strips, (unsigned int)a);
}

void motorscene_load(const MotorWorld* w, const Race* r) {
    const MotorTrack* t = w->track; int id = 0; memset(&s, 0, sizeof s); fire.lit = 0; s.dice = 0x53434E45;
    switch (t->id) {
    case TRACK_DESERT: {
        static const char* const signs[WAYS * 2] = { "SSA", "SSB", "SSC", "SSD", "SSE", "SSF" };        /* each way's sign, dark and lit */
        on_ground("SSX", &id, 0.02f); for (int i = 0; i < WAYS * 2; i++) { s.sign[i] = on_ground(signs[i], &id, 0.02f); show(s.sign[i], i < WAYS); }
        s.stone = model("RPIN", &id, BY_TRACK); s.cap = model("RPCAP", &id, BY_TRACK); break; }
    case TRACK_JUNGLE:
        s.heavies = t->posts[POSTS_HEAVY] < HEAVIES ? t->posts[POSTS_HEAVY] : HEAVIES;
        for (int i = 0; i < s.heavies; i++) over(s.heavy[i] = model("POUNDER", &id, BY_ITSELF), 0x2B);
        for (int i = 0; i < MOTOR_HEAVY; i++) { over(s.mark[i] = model("PNDRDZ", &id, BY_ITSELF), 0x2B); put(s.mark[i], (V3){ 0, -1000, 0 }, none); }
        motorfx_stands("qsandg", t->post[POSTS_SAND], t->posts[POSTS_SAND]);
        break;
    case TRACK_MOTORTOWN: on_ground("SLUDGE", &id, 0.01f); break;
    case TRACK_LINKUEI:
        motorfx_begin("mist", (V3){ 270, -30, 350 }, none); motorfx_begin("foam", (V3){ 270, -30, 350 }, none);        /* where the falls end */
        motorfx_begin("mist2", (V3){ -280, -40, 350 }, none); motorfx_begin("foam2", (V3){ -285, -40, 350 }, none);
        s.gong = model("GONG", &id, BY_ITSELF);
        for (int i = 0; i < MOTOR_ICICLES; i++) { s.icicle[i] = model("ICES", &id, BY_ITSELF); show(s.icicle[i], 0); }
        for (int i = 0; i < FENCES; i++) {
            Fence* f = &s.fence[i]; f->o = model("FENCEB", &id, BY_ITSELF); if (!f->o) continue;
            obj_create_sobjs(f->o); show(f->o, 0);
            for (MkPtr* p = first_mkptr(&f->o->sobj_list); p && f->scraps < SCRAPS; p = next_mkptr(p)) f->scrap[f->scraps++].s = (MkSobj*)p->hdr;
        }
        break;
    default: break;
    }
    (void)r;
}

static void show_heavies(const MotorWorld* w, const Race* r) {
    const MotorSpot* spot = w->track->post[POSTS_HEAVY]; float low = spot[0].at.y, high[HEAVIES];
    for (int i = 0; i < s.heavies; i++) high[i] = OWN(0x18) + low;
    for (int i = 0; i < MOTOR_HEAVY; i++) if (r->heavy[i].state && r->heavy[i].spot < s.heavies) high[r->heavy[i].spot] = r->heavy[i].high;
    for (int i = 0; i < s.heavies; i++) put(s.heavy[i], (V3){ spot[i].at.x, high[i], spot[i].at.z }, none);
    for (int i = 0; i < r->said_count; i++) {
        const MotorSaid* m = &r->said[i]; if (m->what != SAY_WARNS && m->what != SAY_POUNDS) continue;
        V3 at = spot[r->heavy[m->other].spot].at; at.y = low + 0.1f;
        if (m->what == SAY_WARNS) put(s.mark[m->other], at, none); else { put(s.mark[m->other], (V3){ 0, -1000, 0 }, none); at.y = low; motorfx_begin("jt_stomp_dust", at, none); }
    }
}

static void show_stone(const Race* r) {
    const MotorRoller* b = &r->roller; put(s.stone, b->at, none); put(s.cap, b->at, (V3){ 0, 0, b->turned });
    for (int i = 0; i < WAYS; i++) { show(s.sign[i], i != b->path); show(s.sign[i + WAYS], i == b->path); }
}

static void show_ice(const MotorWorld* w, const Race* r) {
    const MotorSpot* g = &w->track->post[POSTS_GONG][0]; float yaw; memcpy(&yaw, &g->u10, 4);
    put(s.gong, g->at, (V3){ r->swing.at, yaw, 0 });
    for (int i = 0; i < MOTOR_ICICLES; i++) { const MotorIcicle* c = &r->icicle[i]; show(s.icicle[i], c->state == 1); if (c->state == 1) put(s.icicle[i], c->at, none); }
    for (int i = 0; i < r->said_count; i++) {
        const MotorSaid* m = &r->said[i]; if (m->what != SAY_ICICLES && m->what != SAY_SHATTERS) continue;
        V3 at = r->icicle[m->other].at; unsigned int* trail = &s.trail[m->other];
        if (m->what == SAY_ICICLES) { at.y += 2.5f; motorfx_end(trail); *trail = motorfx_begin("icicle_break_trail", at, none); continue; }
        motorfx_end(trail); at.y = 12.7f; motorfx_begin("ice_piece_shards_fall", at, none); at.y = 10; motorfx_begin("icicle_break_mist", at, none);
    }
}

static void breaks(const Kart* k, int which) {
    s.broken |= 1u << which; hide_sobj_by_sobj_id(g_game_info.bgnd_obj, FENCE_PIECES + (unsigned int)which);
    Fence* f = &s.fence[s.next++ % FENCES]; const float *a = k->body.ahead, v = k->speed; if (!f->o) return;
    f->on = 1; f->lies = 0; f->alpha = 255; f->ground = k->body.ground; show(f->o, 1);
    for (int i = 0; i < f->scraps; i++) {
        Scrap* c = &f->scrap[i]; c->bounced = c->still = 0;
        c->pos = (V3){ k->body.pos.x + a[0] * 8 * v, k->body.pos.y + a[1] * 8 * v + k->body.up[1], k->body.pos.z + a[2] * 8 * v }; c->ang = (V3){ 0, k->heading, 0 };
        c->vel = (V3){ a[0] * 0.5f * v + either_way(0.3f), a[1] * 0.5f * v + either_way(0.3f), a[2] * 0.5f * v + either_way(0.3f) }; c->turn = (V3){ either_way(0.05f), either_way(0.05f), either_way(0.05f) };
    }
}
static void fly(Fence* f) {
    if (!f->on) return;
    int still = 0;
    for (int i = 0; i < f->scraps; i++) {
        Scrap* c = &f->scrap[i];
        if (!c->still) {
            c->vel.y -= 0.007f; c->pos = (V3){ c->pos.x + c->vel.x, c->pos.y + c->vel.y, c->pos.z + c->vel.z }; c->ang = (V3){ c->ang.x + c->turn.x, c->ang.y + c->turn.y, c->ang.z + c->turn.z };
            if (c->pos.y - 0.05f < f->ground && c->vel.y < 0) {
                if (c->bounced++) { c->still = 1; c->pos.y = f->ground + 0.05f; } else { c->vel = (V3){ c->vel.x * 0.15f, c->vel.y * -0.15f, c->vel.z * 0.15f }; c->turn = (V3){ c->turn.x * 0.15f, c->turn.y * 0.15f, c->turn.z * 0.15f }; }
            }
        }
        still += c->still; memcpy(&c->s->pos, &c->pos, 12); memcpy(&c->s->ang, &c->ang, 12); c->s->flags.pos_dirty = c->s->flags.ang_dirty = 1; update_mksobj(c->s);
    }
    if (still == f->scraps && ++f->lies > 90) f->alpha -= 4;
    if (f->alpha <= 0) { f->on = 0; show(f->o, 0); return; }
    obj_for_all_atomics_set_material_alpha(f->o, f->alpha);
}

void motorscene_step(const MotorWorld* w, const Race* r) {
    burn(w->track->id, r->tick); pulsate(w->track->id, r->tick);
    if (s.broken & ~r->broken) mend();
    switch (w->track->id) {
    case TRACK_JUNGLE: show_heavies(w, r); break;
    case TRACK_DESERT: show_stone(r); break;
    case TRACK_LINKUEI:
        show_ice(w, r); for (int i = 0; i < r->said_count; i++) if (r->said[i].what == SAY_FENCE) breaks(&r->kart[r->said[i].kart], (int)r->said[i].how);
        for (int i = 0; i < FENCES; i++) fly(&s.fence[i]);
        break;
    default: break;
    }
}
