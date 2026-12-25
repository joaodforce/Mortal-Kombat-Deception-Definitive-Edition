/* What moves in Deadly Alliance's stages. tools/deadly_alliance.py made each into a file like those of Deception's own arenas, so arena.c loads it
   as one of them; what those arenas have in their scripts was in that game's program, and is here: skies that scroll, flames, banners and ghosts,
   the lightning, the hail and the souls, the ship on its waves, statues and spires that break, acid, snow and lava. The numbers are that program's. */
#include "assets.h"
#include "runtime/plyr_pdata.h"
#include "game/settings.h"
#include "runtime/anim_api.h"
#include "runtime/anim_pdata.h"
#include "runtime/anim_transition.h"
#include "runtime/image.h"
#include "runtime/mk_cmdscript.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_pebble.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_struct.h"
#include "runtime/asset.h"
#include "runtime/mk_fileinfo.h"
#include "game/bgnd.h"
#include "game/collision.h"
#include "game/constrain.h"
#include "runtime/cam.h"
#include "runtime/mk_obj_bone.h"
#include "game/bgnd_types.h"
#include "game/game_info.h"
#define random game_random      /* the system has one too */
#include "runtime/utils.h"
#undef random
#include "scene.h"
#include "native.h"
#include "stages.h"
#include "files.h"
#include "online.h"
#include "runtime/outlive.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned char* picture_file(const char* name, int* width, int* height); extern void* picture_room(size_t size);
extern RwRaster* RwRasterCreate(int width, int height, int depth, int flags);
extern NativeMesh* native_mesh(RpGeometry* geometry);
extern MslSoundHandle bgnd_music_ptr1; extern unsigned int mt[]; extern int mti;      /* the game's own chance */
extern int exec_tick_ctr, adjust_player_life(int side, float amount);
extern int reaction_xfer_him(int reaction, float damage_scale, int block_type);
extern void set_arena_obstacle_callback(ArenaObstacleCallback callback);
extern MkObj *camera_obj, *load_arena_model(const char* name, int type);
extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);
extern void sound_of_setting(int which, float share), mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
typedef struct LensFlareDefinition { float at; const char* name; } LensFlareDefinition;      /* game/src/game/fx.c */
typedef struct LensflarePdata { MkHdr hdr; Vec* sun; const LensFlareDefinition* rings; void* walls; int count; } LensflarePdata;
extern float lensflare_proc(void);
extern void people_in_scenery(void);
extern void* arena_block(const char* name, int* size);
enum { ART = 0x2001E };         /* where arena.c keeps an arena's pictures in a fight */

static void* bank;              /* the stage's sounds */

/* ---- chance, apart from the game's own ---- */
extern int sky_in_haze, painted_ground;         /* arena.c */
static unsigned int dice = 1;
static float part(void) { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / 16777216.0f; }
static int chance(int n) { return (int)(part() * n); }

typedef struct Thunder { MkHdr hdr; int which, waited; } Thunder;

/* ---- the scenery's parts, by their numbers ---- */
static MkObj* place(void) { return g_game_info.bgnd_obj; }
static MkSobj* piece(MkObj* o, int id) {
    MkSobj* s = obj_find_sobj_by_id(o, id);
    return s ? s : obj_create_sobjs_by_id(o, id);
}
static void nearer(float by, const int* ids) { for (; *ids >= 0; ids++) { MkSobj* s = piece(place(), *ids); if (s) s->z_offset = by; } }     /* less is nearer */
#define NEARER(by, ...) nearer(by, (const int[]){__VA_ARGS__, -1})

static struct MorphState* morph(MkObj* o, int id, const char* name, int keys, int how) {
    static MorphScript scripts[16];
    static int next;
    MorphScript* s = &scripts[next++ & 15];
    s->frame_count = keys; s->frame_table = get_data_table_by_name(name);
    return o && s->frame_table ? obj_start_morph(o, id, s, how) : 0;
}

/* A flame's picture is one of a row; every flame begins at another. */
static MkSobj* flame(int id, int n, float rate, float rate_more) {
    MkSobj* s = piece(place(), id);
    AniTextureControl* a = s ? replace_sobj_texture_with_named_wiff(s, ART, "FLAMES", s->atomic->geometry->matList.materials[0]->texture->name) : 0;
    if (a) { set_ani_texture_frame(a, a->numframes / 4 * n % a->numframes); set_ani_texture_framerate(a, rate + rate_more * n); }
    return s;
}

/* ---- what is in the air ---- */
enum { HAIL = 700, SPLASHES = 530, SOULS = 30, TAIL = 11, MOTES = 2400, FLYERS = 60, TRAIL = 15, DROPS = 1200, RINGS = 210, FLAKES = 950, MELTING = 60 };
typedef struct Stone { int age; float x, y, z; int frame; } Stone;
typedef struct Splash { int age; float at[3], speed[3]; int frame; float bright, first[3]; int jumps; } Splash;
typedef struct Soul { int here; float away, in, up, angle, age; } Soul;
typedef struct Mote { int kind, age; float at[3], v[3]; float size; int turn, count; } Mote;     /* smoke, spray, splinters and dust */
enum { SMOKE = 1, SPRAY, SHARD, DUST, ICE, POWDER, FALLS, MIST, FUMES, JET, ROCK, BURST, BLOB, ACID, SPLAT, FIZZ, CLOUD, CASCADE, FOAM, SAND, PUFF, BONE, VAPOR, SCRAP, EMBER, MOTE_KINDS };
typedef struct Flyer { int here, orbits; float age, at[3], v[3], trail[TRAIL][3]; } Flyer;
typedef struct Drop { int age, fill; float at[3]; } Drop;
typedef struct Ring { int age; float at[3]; } Ring;
typedef struct Vent { int spot, on, off; } Vent;       /* where fire comes out of the lava */
static struct {
    MkProc* proc; unsigned int life;
    int palace, rains, torches, spray; float wind[3]; int wind_age, wind_next, calls;
    int snows, lava, bubbles, thrown, splashed;
    RwTexture *drop, *splash, *smoke, *spray_picture, *shards, *dust, *flake, *melt, *ice, *rock, *burst, *blob, *acid, *splat, *fizz, *cloud, *cascade, *foam, *sand, *puff, *bones, *vapor, *scraps, *ember;
    int clouds, cloud_rate, cloud_wait; float cloud_z; int cascades, sands, sand_count, puffs; int portal, vapors, vapor_wait; float vapor_x;
    Drop flakes[FLAKES]; float drift[FLAKES][3]; Ring melting[MELTING]; Vent vents[3];
    int spits, stream; float spit[3];       /* the head in the Acid Bath that spits, for how long yet, and which way */
    int burnt[2];
    Mote motes[MOTES]; Flyer flyers[FLYERS]; Drop drops[DROPS]; Ring rings[RINGS];
    int hails, souls;
    RwTexture *stone, *soul, *tail;
    Stone stones[HAIL]; Splash splashes[SPLASHES]; Soul high[SOULS], low[SOULS];
} air;

/* What comes down does so in front of the camera, wherever that is. */
static void before_camera(float at[3], float x, float z) {
    float s = sinf(camera_obj->ang.y), c = cosf(camera_obj->ang.y);
    at[0] = camera_obj->pos.value.x + z * s + x * c; at[2] = camera_obj->pos.value.z + z * c - x * s;
}
static void hail(void) {
    int fresh = 7, thrown = 3;
    for (int i = 0; i < HAIL; i++) {
        Stone* s = &air.stones[i];
        if (s->age) {
            s->y -= 0.0025f * s->age++;
            s->frame = (s->frame + 1) & 15;
            if (s->y > 0) continue;
            s->age = 0;
        }
        if (fresh == 0) continue;
        fresh--;
        float at[3];
        before_camera(at, part() * 14 - 7, 2 + part() * 7);
        *s = (Stone){1, at[0], 7 + part(), at[2], chance(16)};
    }
    /* Those that hit the ground jump, lower each time, and lie there until their three seconds are over. */
    for (int i = 0; i < SPLASHES; i++) {
        Splash* s = &air.splashes[i];
        if (s->age) {
            if (++s->age <= 180) {
                int low = s->at[1] <= 0.07f;
                if (low && s->jumps == 0) continue;
                if (low) for (int k = 0; k < 3; k++) s->speed[k] = s->first[k] * powf(0.7f, s->jumps); else s->speed[1] -= 0.008f;
                for (int k = 0; k < 3; k++) s->at[k] += s->speed[k];
                s->frame = (s->frame + 1) & 15;
                if (low) s->jumps = s->at[1] <= 0.07f ? 0 : s->jumps + 1;       /* 0: too weak to come up again */
                continue;
            }
            s->age = 0;
        }
        if (thrown == 0) continue;
        thrown--;
        float z = 1 + part() * 13;
        *s = (Splash){1, {0, 0, 0}, {part() * 0.1f - 0.05f, 0.05f + part() * 0.05f, part() * 0.1f - 0.05f}, chance(16), z < 3 ? 0.8f : z > 9 ? 0.4f : 0.8f - (z - 3) / 15};
        before_camera(s->at, part() * 14 - 7, z);
        memcpy(s->first, s->speed, sizeof s->first); s->jumps = 1; s->at[1] = 0.071f;
        if (s->at[0] * s->at[0] + s->at[2] * s->at[2] > 10.7f * 10.7f) s->at[1] = -1000, s->jumps = 0;       /* outside of the arena none is seen */
    }
}

/* Souls fly to the top of the palace from far away, and low over the ground to its door. */
static void souls(void) {
    for (int i = 0; i < SOULS; i++) {
        Soul *a = &air.high[i], *b = &air.low[i];
        if (a->here) { a->away += a->in; a->age++; if (a->away < 3) a->here = 0; }
        if (b->here) { b->away += b->in; b->age++; if (b->away < 1) b->here = 0; }
    }
    if (chance(10) == 0) for (int i = 0; i < SOULS; i++) if (!air.high[i].here) { air.high[i] = (Soul){1, 1000, -0.5f - part() * 0.4f, 60 + part() * 50, 85.3333f + part() * 384, 0}; break; }
    if (chance(30) == 0) for (int i = 0; i < SOULS; i++) if (!air.low[i].here) {
        air.low[i] = (Soul){1, 374, -0.3f - part() * 0.6f, 2 + part() * 50, part() * 384, 0};
        if (air.low[i].angle < 146.29f) { air.low[i].angle = 252 + part() * 8; air.low[i].up = 1 + part() * 4; }     /* a hill is in the way there */
        break;
    }
}
static void soul_at(const Soul* s, int low, float before, float at[3]) {
    const float turn = 6.2831853f / 1024;
    float away = s->away - s->in * before, age = s->age - before, a = s->angle * turn, w = age * -8 * s->in * turn, wide = low ? 2.5f : 5;
    at[0] = (low ? -42 : -168) + away * sinf(a) + wide * sinf(w);
    at[2] = (low ? -2 : 6) + away * cosf(a) + wide * cosf(w);
    if (!low) { at[1] = 0.001f * (1000 - away) * s->up; return; }
    at[1] = 1 + away * 0.0026738f * s->up;
    if (away < 41) at[1] += 3 * (1 + sinf((768 + 614.4f * (1 - away * 0.02439f)) * turn));
}

/* In the palace souls fly in over one's head, and others circle in the great light behind and rise in it. */
static unsigned int play(int id, float volume);
enum { FIRST_OWN_SOUND = 3 };
static void flyers(void) {
    for (int i = 0; i < FLYERS; i++) {
        Flyer* f = &air.flyers[i];
        if (!f->here) continue;
        memmove(f->trail[1], f->trail[0], sizeof f->trail - sizeof f->trail[0]); memcpy(f->trail[0], f->at, sizeof f->at);
        if (f->orbits) {
            if (f->age > 150) { f->here = 0; continue; }
            float away = f->v[2] - 4 * f->age / 150, a = f->age * f->v[0] * 6.2831853f / 1024;      /* v: how fast round, -, how far out */
            f->at[0] = cosf(a) * away; f->at[1] /= 0.999f; f->at[2] = -20 + sinf(a) * away;
        } else {
            if (f->at[2] < -20) { f->here = 0; continue; }
            float left = (f->at[2] + 20) / 120, near = left < 0 ? 0 : left;
            f->at[1] += f->v[1];
            f->at[2] += f->v[2] * (1 + 7 * (1 - left * left));
            f->at[0] = -7 * (1 - sqrtf(near)) + 20 * sinf(3.1415927f * (1 - left)) * sinf(f->age * 6.2831853f / 1024);
            float x = f->at[0] - camera_obj->pos.value.x, y = f->at[1] - camera_obj->pos.value.y, z = f->at[2] - camera_obj->pos.value.z;
            if (f->age > 20 && f->v[0] == 0 && x * x + y * y + z * z < 100 && air.calls < 20) { f->v[0] = 1; air.calls++; play(FIRST_OWN_SOUND + chance(2), 0.24f); }
        }
        f->age++;
    }
    for (int orbits = 0; orbits < 2; orbits++) if (chance(orbits ? 20 : 30) == 0) for (int i = orbits * 30; i < orbits * 30 + 30; i++) if (!air.flyers[i].here) {
        Flyer* f = &air.flyers[i];
        *f = (Flyer){1, orbits};
        if (orbits) { f->v[0] = 2 + part() * 2; f->v[2] = 6 + part() * 3; f->at[0] = f->v[2]; f->at[1] = 2 + part() * 18; f->at[2] = -20; }
        else { f->at[1] = 1 + part() * 2; f->at[2] = 101 - part() * 2; f->v[1] = part() * 0.01f; f->v[2] = -0.02f - part() * 0.05f; }
        for (int t = 0; t < TRAIL; t++) memcpy(f->trail[t], f->at, sizeof f->at);
        break;
    }
}

/* Rain as the hail: before the camera, wherever it is; and where it lands. Ten more drops land on the fighters. */
static void rain(void) {
    int fresh[2] = {7, 5}, thrown = 8;
    for (int i = 0; i < DROPS; i++) {
        Drop* d = &air.drops[i];
        if (d->age) {
            d->at[1] -= 0.006f * d->age++;
            if (d->at[1] > 0) continue;
            d->age = 0;
        }
        d->fill = i >= 700;
        if (fresh[d->fill] == 0) continue;
        fresh[d->fill]--;
        before_camera(d->at, part() * 14 - 7, d->fill ? 2 + part() * 2 : 4 + part() * 4);
        d->at[1] = d->fill ? 5 : 7; d->age = 1;
    }
    for (int i = 0; i < RINGS; i++) {
        Ring* r = &air.rings[i];
        int on = i >= RINGS - 10;
        if (r->age) { if (r->age++ < (on ? 16 : 25)) continue; r->age = 0; }
        if (on) {
            MkObj* who = i & 1 ? g_game_info.plyr1.mirror_a : g_game_info.plyr0.mirror_a;
            Vec at;
            if (who == 0) continue;
            get_bone_world_pos(who, chance(16), &at);
            r->at[0] = at.x + part() * 0.1f - 0.05f; r->at[1] = at.y + 0.08f; r->at[2] = at.z + part() * 0.1f - 0.05f; r->age = 1;
        } else if (thrown) { thrown--; before_camera(r->at, part() * 10 - 5, 1 + part() * 11); r->at[1] = 0.15f; r->age = 1; }
    }
}

static Mote* mote(int kind, float x, float y, float z, float vx, float vy, float vz) {
    static int next;
    for (int n = 0; n < MOTES; n++) {
        Mote* m = &air.motes[next = (next + 1) % MOTES];
        if (m->kind) continue;
        *m = (Mote){kind, 0, {x, y, z}, {vx, vy, vz}, 1, chance(16)};
        return m;
    }
    return 0;
}
/* Snow in a box before the camera, the last 200 flakes near it; and what melts on the fighters. */
static void snow(void) {
    int fresh[2] = {12, 6};
    for (int i = 0; i < FLAKES; i++) {
        Drop* d = &air.flakes[i];
        if (d->age) {
            d->age++; air.drift[i][1] -= 0.0001f;
            for (int k = 0; k < 3; k++) d->at[k] += air.drift[i][k];
            if (d->at[1] > 0) continue;
            d->age = 0;
        }
        d->fill = i >= 750;
        if (fresh[d->fill] == 0) continue;
        fresh[d->fill]--;
        before_camera(d->at, part() * 18 - 9, d->fill ? 1.5f + part() * 5 : 6 + part() * 10);
        d->at[1] = 1.5f + part() * (d->fill ? 6 : 18); d->age = 1;
        air.drift[i][0] = part() * 0.08f - 0.04f; air.drift[i][1] = -0.05f - part() * 0.05f; air.drift[i][2] = part() * 0.08f - 0.04f;
    }
    int more = 1;
    for (int i = 0; i < MELTING; i++) {
        Ring* r = &air.melting[i];
        if (r->age) { if (r->age++ < 112) continue; r->age = 0; }
        MkObj* who = i & 1 ? g_game_info.plyr1.mirror_a : g_game_info.plyr0.mirror_a;
        Vec at;
        if (more == 0 || who == 0) continue;
        more--;
        get_bone_world_pos(who, chance(16), &at);
        r->at[0] = at.x + part() * 0.1f - 0.05f; r->at[1] = at.y + 0.08f; r->at[2] = at.z + part() * 0.1f - 0.05f; r->age = 1;
    }
}

/* The waterfalls of ice behind the Lin Kuei Temple. */
static void mist(void) {
    Mote* m;
    float c = cosf(-0.4f), s = sinf(-0.4f);
    for (int i = 0; i < 3; i++) {
        float x = part() * 2 - 1, z = part() * 5 - 1.5f, vx = -0.12f - part() * 0.01f, vz = part() * 0.02f - 0.01f;
        if ((m = mote(FALLS, 66 + x * c + z * s, 28 + part(), -4.5f - x * s + z * c, vx * c + vz * s, part() * -0.01f, -vx * s + vz * c))) m->size = 1.1f;
    }
    if ((m = mote(MIST, 30.5f + part() * 3, part() - 0.5f, -20.5f + part() * 5, part() * 0.02f - 0.01f, 0.01f + part() * 0.04f, part() * 0.02f - 0.01f))) m->size = 2;
}

/* Lava Shrine: smoke, fire out of the lava, rocks that fall into it, and its bubbles. */
static unsigned int play(int id, float volume);
static float from_camera(float x, float z) { float a = camera_obj->pos.value.x - x, b = camera_obj->pos.value.z - z; return sqrtf(a * a + b * b); }
static void lava(void) {
    static const float spots[12][2] = {{-10.08f, -3.17f}, {-7.09f, -9.61f}, {-0.3f, -13.46f}, {6.25f, -9.91f}, {10.52f, -1.6f}, {8.97f, 9.45f}, {0.17f, 9.84f}, {-8.88f, 4.62f}, {-5.41f, -3.95f}, {4.39f, -4.55f}, {4.95f, 4.88f}, {-1.01f, 2.04f}};
    Mote* m;
    if ((m = mote(FUMES, part() * 4 - 2, part() * 5 - 1, 20 + part() * 4, part() * 0.02f - 0.01f, 0.01f + part() * 0.04f, part() * 0.02f - 0.01f))) m->size = 1.5f;
    for (int i = 0; i < 3; i++) {
        Vent* v = &air.vents[i];
        if (v->on == 0) {
            if (v->off-- > 0) continue;
            v->spot = chance(12); v->on = 30 + chance(21); v->off = 30;
            if (from_camera(spots[v->spot][0], spots[v->spot][1]) < 7) play(3, 0.28f);
        }
        v->on--;
        for (int n = 0; n < 3; n++) mote(JET, spots[v->spot][0] + part() * 0.1f - 0.05f, 0, spots[v->spot][1] + part() * 0.1f - 0.05f, part() * 0.002f - 0.001f, 0.01f + part() * 0.05f, part() * 0.002f - 0.001f);
    }
    for (int front = 0; front < 2; front++) if (chance(40) == 0) {
        float z = front ? 31.4f + part() * 10 : -155 + part() * 125;
        if ((m = mote(ROCK, part() * 60 - 15, front ? 35 : 40, z, 0, -0.08f, 0))) { m->size = 2.5f * (1 + part() * 0.5f) - (front ? 0.6f : 0); m->count = front; }
        if (z > -80 && z < 35) play(9 + air.thrown++ % 3, 0.28f * fmaxf(0.2f, 1 - from_camera(0, z) / 90));
    }
    if (air.bubbles-- <= 0) { play(4 + chance(3), 0.3f); air.bubbles = 90 + chance(181); }
}
static void into_lava(const Mote* m) {
    Mote* b = mote(BURST, m->at[0], m->at[1] + 2, m->at[2], 0, 0.1f, 0);
    if (b) { b->size = m->size * 3; b->turn = 0; }
    for (int i = 0; i < 6; i++) if ((b = mote(BLOB, m->at[0] + part() * 2 - 1, m->at[1] + 0.5f, m->at[2] + part() * 2 - 1, part() * 0.3f - 0.15f, 0.2f + part() * 0.2f, part() * 0.3f - 0.15f))) b->turn = chance(12);
    if (m->at[2] > -80 && m->at[2] < 35) play(7 + air.splashed++ % 2, 0.28f * fmaxf(0.2f, 1 - from_camera(m->at[0], m->at[2]) / 90));
}

/* Clouds that stream over the Dragonfly, the waterfalls of Lung Hai, the sand of the Drum Arena and what its great drum throws up. */
static const float portal_lamps[8][2] = {{8.63f, -12.12f}, {12.19f, -8.46f}, {12.19f, 8.46f}, {8.63f, 12.12f}, {-8.63f, 12.12f}, {-12.19f, 8.46f}, {-12.19f, -8.46f}, {-8.63f, -12.12f}};
static int shown(const MkSobj* s);
static void surroundings(void) {
    Mote* m;
    if (air.clouds) {
        if (air.cloud_wait > 0) { if (--air.cloud_wait == 0) { air.cloud_rate = 10 + chance(10); air.cloud_z = part() * 24 - 12; } }
        else {
            for (int i = 0; i < 4; i++) if ((m = mote(CLOUD, -50, 1 + part() - 0.5f, air.cloud_z + part() * 4 - 2, 0.4f + part() * 0.2f, part() * 0.02f - 0.01f, part() * 0.02f - 0.01f))) m->size = 1.5f;
            if (air.cloud_rate-- <= 0) air.cloud_wait = 10 + chance(10);
        }
    }
    for (int side = -1; air.cascades && side < 2; side += 2) for (int i = 0; i < 4; i++) {
        if ((m = mote(CASCADE, 32.7f + part() * 0.1f - 0.05f, 9.1f + part() * 0.1f - 0.05f, 14.5f * side + part() * 0.1f - 0.05f, -0.13f - part() * 0.03f, part() * 0.01f, part() * 0.04f - 0.02f))) m->size = 1.1f;
        float a = part() * 6.2831853f, v = 0.08f + part() * 0.02f;
        if ((m = mote(FOAM, 19.5f + part() * 1.5f, -1.5f + part() * 0.5f, 14.5f * side + part() - 0.5f, v * sinf(a), 0.03f + part() * 0.04f, v * cosf(a)))) m->turn = 0;
    }
    if (air.sands && chance(10) == 0) for (int i = 0; i < 15 && air.sand_count < 300; i++) {      /* a gust: some of it creeps, some is four times as fast */
        const float c = 0.92106f, s = 0.38942f;     /* how the wind stands */
        float x = part() * 2 - 1, z = part() * 16 - 8, vx = -0.025f - part() * 0.075f, vz = part() * 0.002f - 0.001f;
        if (!(m = mote(SAND, 10 + x * c + z * s, 0, -4 - x * s + z * c, vx * c + vz * s, part() * 0.001f, -vx * s + vz * c))) break;
        m->size = 1.5f; air.sand_count++;
    }
    if (air.portal) {
        if (air.vapors > 0) {
            air.vapors--;
            for (int i = 0; i < 3; i++) mote(VAPOR, air.vapor_x - 1 + part() * 2, 0.5f + part(), 30, part() * 0.002f - 0.001f, 0, -0.3f - part() * 0.2f);
        } else if (--air.vapor_wait <= 0) { air.vapors = 5 + chance(3); air.vapor_wait = 10 + chance(10); air.vapor_x = part() * 30 - 15; }
        int scraps = 0;
        for (int i = 0; i < MOTES; i++) scraps += air.motes[i].kind == SCRAP;
        for (int i = 0; i < 10 && scraps < 500; i++, scraps++) {
            float away = 25 + part() * 100, a = part() * 6.2831853f;
            mote(SCRAP, away * cosf(a), away * sinf(a), 100 - part() * 250, 0, 0, -0.5f - part() * 0.5f);
        }
        for (int i = 0; i < 8; i++) if (chance(10) == 0 && shown(piece(place(), 4 + i))) mote(EMBER, portal_lamps[i][0], 1.5f, portal_lamps[i][1], 0, 0, -0.01f - part() * 0.05f);
    }
    if (air.puffs > 0) { air.puffs--; for (int i = 0; i < 2; i++) if ((m = mote(PUFF, -14 + part() * 0.4f - 0.2f, 1.95f, 0.18f + part() * 1.2f - 0.6f, part() * 0.02f - 0.01f, part() * 0.03f, part() * 0.02f - 0.01f))) m->size = 0.25f; }
}

static const float torches[8][4] = {{-5.427f, 1.731f, -14.036f, 0.25f}, {-8.027f, 1.731f, -19.535f, 0.25f}, {-5.383f, 6.846f, -26.259f, 0.5f}, {-2.337f, 2.941f, -21.293f, 0.25f},
    {5.5f, 1.731f, -14.036f, 0.25f}, {8.05f, 1.731f, -19.535f, 0.25f}, {5.65f, 6.846f, -26.259f, 0.5f}, {2.25f, 2.941f, -21.293f, 0.25f}};
static void motes(void) {
    static const int lives[MOTE_KINDS] = {0, 200, 180, 180, 120, 900, 60, 500, 300, 360, 40, 900, 50, 40, 150, 340, 60, 200, 200, 50, 1200, 50, 180, 180, 700, 60};
    if (air.torches) {
        if (air.wind_age++ >= air.wind_next) {      /* the draught there */
            float more = part() * 0.002f;
            air.wind[0] += air.wind[0] > 0.002f ? -more : air.wind[0] < -0.002f ? more : part() * 0.004f - 0.002f;
            air.wind_age = 0; air.wind_next = chance(300);
        }
        for (int i = 0; i < 8; i++) if (chance(5) == 0) {
            const float* t = torches[i];
            Mote* m = mote(SMOKE, t[0] - 0.01f + part() * 0.02f, t[1] + part() * 0.02f, t[2] - 0.01f + part() * 0.02f, part() * 0.0002f - 0.0001f, 0.01f + part() * 0.01f, part() * 0.0002f - 0.0001f);
            if (m) m->size = t[3];
        }
    }
    if (air.spray > 0) { air.spray--; for (int i = 0; i < 5; i++) mote(SPRAY, 55 - part() * 30, 1 + part() * 2, -18 + part() * 4, 0.02f + part() * 0.04f, 0.2f + part() * 0.1f, -part() * 0.06f); }
    for (int i = 0; i < MOTES; i++) {
        Mote* m = &air.motes[i];
        if (m->kind == 0) continue;
        if (m->age++ >= lives[m->kind]) { m->kind = 0; continue; }
        if (m->kind == SPRAY) { m->v[1] -= 0.006f; m->v[0] -= 0.005f; }
        if (m->kind == CASCADE) { m->v[1] -= 0.003f; if (m->at[1] < -10) { m->kind = 0; continue; } }
        if (m->kind == FOAM) m->v[1] -= 0.003f;
        if (m->kind == SCRAP && m->at[2] <= -200) { m->kind = 0; continue; }
        if (m->kind == SAND && (m->at[0] - 10) * 0.92106f - (m->at[2] + 4) * 0.38942f < -20) { m->kind = 0; air.sand_count--; continue; }
        if (m->kind == SHARD || m->kind == BONE) {
            m->v[0] *= 0.99f; m->v[1] -= 0.003f; m->v[2] *= 0.99f;
            if (m->at[1] < m->size * 0.5f && m->v[1] < 0) m->v[1] = m->v[1] < -0.02f ? m->v[1] * -0.3f : 0;
            else m->turn++;
        }
        if (m->kind == ICE) {       /* jumps a few times and lies there until it is gone */
            if (m->count < 0) { if (--m->count < -60) m->kind = 0; continue; }
            m->v[1] -= 0.003f; m->turn++;
            if (m->at[1] < 0.05f && m->v[1] < 0) { m->v[1] *= -0.3f; m->v[0] *= 0.6f; m->v[2] *= 0.6f; if (--m->count == 0) m->count = -1; }
        }
        if (m->kind == FALLS) { m->v[1] -= 0.003f; if (m->at[1] < 11 && m->v[1] < 0) { m->v[1] *= -0.275f; m->v[0] *= 0.75f; m->v[2] -= 0.01f; } }
        if (m->kind == ROCK) { m->v[1] -= 0.01f; m->turn++; if (m->at[1] < (m->count ? -3 : -0.75f)) { Mote was = *m; m->kind = 0; into_lava(&was); continue; } }
        if (m->kind == BLOB) m->v[1] -= 0.015f;
        if (m->kind == ACID) {
            m->v[1] -= 0.002f; if (m->size < 0.3f) m->size *= 1.06f;
            if (m->at[1] <= 0) { m->kind = 0; continue; }
        }
        if (m->kind == SPLAT && m->size < 0.675f) m->size = fminf(m->size * 1.5f, 0.675f);
        if (m->kind == DUST) { m->v[0] *= 0.99f; m->v[1] *= 0.99f; m->v[2] *= 0.99f; }
        for (int k = 0; k < 3; k++) m->at[k] += m->v[k] + (m->kind == SMOKE ? air.wind[k] : 0);
    }
}

static float p_air(void) {
    if (camera_obj == 0) return 1;
    if (air.palace) flyers();
    if (air.rains) rain();
    motes();
    if (air.snows) { snow(); mist(); }
    if (air.lava) lava();
    surroundings();
    if (air.hails) hail();
    if (air.souls) souls();
    return 1;
}
static void start_air(void) {
    void* data;
    air.proc = _create_mkproc_generic_nostack(0x3022, 0x1C, p_air, sizeof(MkHdr), &data);
    if (air.proc == 0) return;
    air.life = air.proc->hdr.instance;
    mk_insert(&air.proc->hdr, &place()->child_list);         /* gone with the stage */
    air.stone = load_named_tga_from_slot(ART, "HAIL"); air.soul = load_named_tga_from_slot(ART, "SOUL"); air.tail = load_named_tga_from_slot(ART, "SOUL_TAIL");
    air.drop = load_named_tga_from_slot(ART, "DROP"); air.splash = load_named_tga_from_slot(ART, "SPLASH"); air.smoke = load_named_tga_from_slot(ART, "SMOKE");
    air.spray_picture = load_named_tga_from_slot(ART, "SPRAY"); air.shards = load_named_tga_from_slot(ART, "SHARDS"); air.dust = load_named_tga_from_slot(ART, "DUST");
    struct { RwTexture** to; const char* name; } more[] = {{&air.flake, "SNOW"}, {&air.melt, "MELT"}, {&air.ice, "ICE"}, {&air.rock, "ROCK"}, {&air.burst, "BURST"}, {&air.blob, "BLOB"}, {&air.acid, "ACID"}, {&air.splat, "SPLAT"}, {&air.fizz, "FIZZ"},
        {&air.cloud, "CLOUD"}, {&air.cascade, "WATERFALL"}, {&air.foam, "FOAM"}, {&air.sand, "SAND"}, {&air.puff, "PUFF"}, {&air.bones, "BONES"}, {&air.vapor, "VAPOR"}, {&air.scraps, "SCRAPS"}, {&air.ember, "EMBER"}};
    for (int i = 0; i < 18; i++) *more[i].to = load_named_tga_from_slot(ART, more[i].name);
    for (int i = 0; i < 1500; i++) { if (air.souls) souls(); if (air.hails && i < 200 && camera_obj) hail(); if (air.rains && i < 60 && camera_obj) rain(); if (air.torches && i < 200) motes(); if (air.snows && camera_obj && i < 500) { snow(); mist(); motes(); } if (((air.clouds || air.cascades || air.sands) && i < 300) || (air.portal && i < 600)) { surroundings(); motes(); } if (air.lava && camera_obj && i < 360) { void* quiet = bank; bank = 0; lava(); motes(); bank = quiet; } if (air.palace && camera_obj) { air.calls = 99; flyers(); } }
    air.calls = 0;        /* as if it had been so for a while */
}

static void dot(RwTexture* picture, const float at[3], float size, const float uv[4], const unsigned char color[4]) {
    float s = sinf(camera_obj->ang.y), c = cosf(camera_obj->ang.y), ps = sinf(camera_obj->ang.x), pc = cosf(camera_obj->ang.x);
    float side[3] = {-c, 0, s}, up[3] = {s * ps, pc, c * ps};
    SpriteVertex q[4];
    for (int k = 0; k < 4; k++) {
        int right = k >= 2, low = k == 1 || k == 2;
        float a = (right - 0.5f) * size, b = (0.5f - low) * size;
        for (int n = 0; n < 3; n++) q[k].pos[n] = at[n] + side[n] * a + up[n] * b;
        q[k].uv[0] = uv[0] + right * uv[2]; q[k].uv[1] = uv[1] + low * uv[3];
        memcpy(q[k].color, color, 4);
    }
    sprite_add(0, picture, 5, 6, q);
}
static int least(int a, float b) { return a > b ? a : (int)b; }
static int shown(const MkSobj* s) { return s && s->atomic->object.flags & 4; }
/* one of the pictures on a sheet */
static void frame(RwTexture* sheet, int n, float w, float h, const float at[3], float size, int r, int g, int b, float a) {
    if (sheet == 0 || a <= 0) return;
    float wide = sheet->raster->unk0C, high = sheet->raster->unk10;
    int across = (int)(wide / w);
    dot(sheet, at, size, (float[]){n % across * w / wide, n / across * h / high, w / wide, h / high}, (unsigned char[]){r, g, b, a > 255 ? 255 : (int)a});
}
static void draw_motes(void) {
    for (int i = 0; i < MOTES; i++) {
        const Mote* m = &air.motes[i];
        float t = m->age, cell[4] = {(m->turn / 2 & 3) / 4.0f, m->turn / 2 % 12 / 4 * 85 / 256.0f, 0.25f, 85 / 256.0f};
        const float whole[4] = {0, 0, 1, 1};
        switch (m->kind) {
        case SMOKE:
            if (air.smoke && shown(piece(place(), 15)))      /* gone with the wall they are on */
                dot(air.smoke, m->at, m->size * (1 + 4 * t / 201), whole, (unsigned char[]){least(75, 255 * (1 - t / 67)), least(75, 220 * (1 - t / 67)), 75, (int)(128 * (1 - t / 201))});
            break;
        case SPRAY:
            for (int back = 0; back < 2 && air.spray_picture; back++) {
                int n = m->age / 15 % 6;
                dot(air.spray_picture, (float[]){m->at[0], m->at[1], back ? -m->at[2] : m->at[2]}, 3 + 4 * t / 181, (float[]){n % 3 * 42 / 128.0f, n / 3 / 2.0f, 42 / 128.0f, 0.5f}, (unsigned char[]){222, 195, 162, (int)(255 * (1 - t / 181))});
            }
            break;
        case SHARD: if (air.shards) dot(air.shards, m->at, m->size, cell, (unsigned char[]){142, 135, 130, (int)(255 * (1 - t / 181))}); break;
        case ICE: frame(air.ice, m->turn / 3 % 12, 32, 42, m->at, m->size, 255, 255, 255, m->count < 0 ? 255 + m->count * 4 : 255); break;
        case POWDER: if (air.smoke) dot(air.smoke, m->at, m->size, whole, (unsigned char[]){255, 255, 255, (int)(128 * (1 - t / 61))}); break;
        case FALLS: if (air.smoke) dot(air.smoke, m->at, m->size, whole, (unsigned char[]){255, 255, 255, 255}); break;
        case MIST: if (air.smoke) dot(air.smoke, m->at, m->size, whole, (unsigned char[]){255, 255, 255, (int)(128 * (1 - t / 301))}); break;
        case FUMES: if (air.smoke && t < 181) dot(air.smoke, m->at, m->size, whole, (unsigned char[]){255 * (1 - t / 181), 110 * (1 - t / 181), 22 * (1 - t / 181), (int)(200 * (1 - t / 361))}); break;
        case JET: if (air.smoke) dot(air.smoke, m->at, 0.4f * t / 40, whole, (unsigned char[]){255, 110, 22, (int)(128 * (1 - t / 41))}); break;
        case ROCK: frame(air.rock, m->turn / 5 % 12, 32, 42, m->at, m->size, 100, 100, 100, 255); break;
        case BURST: frame(air.burst, least(11, t / 5) > (int)(t / 5) ? (int)(t / 5) : 11, 32, 42, m->at, m->size, 235, 197, 123, 255 * (1 - t / 51)); break;
        case BLOB: frame(air.blob, (m->turn + m->age / 5) % 12, 16, 16, m->at, 1, 255, 225, 200, 200 * (1 - t / 41)); break;
        case ACID: if (air.acid) dot(air.acid, m->at, m->size, whole, (unsigned char[]){255, 255, 255, 175}); break;
        case SPLAT: frame(air.splat, (m->turn + m->age / 2) % 4, 32, 32, m->at, m->size, 255, 255, 255, t < 180 ? 255 : 255 * (1 - (t - 180) / 161)); break;
        case FIZZ: frame(air.fizz, m->age / 7 % 16, 16, 16, m->at, 0.3f + t / 600, 100 + 155 * t / 61, 255, 100 + 155 * t / 61, 255 * (1 - t / 61)); break;
        case CLOUD: if (air.cloud) dot(air.cloud, m->at, m->size, whole, (unsigned char[]){255, 255, 255, (int)(40 * sinf(3.1415927f * t / 201))}); break;
        case CASCADE: if (air.cascade) dot(air.cascade, m->at, m->size, whole, (unsigned char[]){240, 240, 240, 255}); break;
        case FOAM: frame(air.foam, least(5, t / 8), 42, 64, m->at, 1.3f + t / 50, 200, 200, 200, 255 * (1 - t / 51)); break;
        case SAND: if (air.sand) dot(air.sand, m->at, m->size, whole, (unsigned char[]){255, 255, 255, least(252, t * 2.52f)}); break;
        case PUFF: if (air.puff) dot(air.puff, m->at, m->size * (1 + t / 12), whole, (unsigned char[]){190, 170, 150, (int)(110 * (1 - t / 51))}); break;
        case VAPOR: if (air.vapor) dot(air.vapor, m->at, 1.5f, whole, (unsigned char[]){150, 180, 200, (int)(200 * fminf(1, fminf(t / 21, (181 - t) / 21)))}); break;
        case SCRAP: frame(air.scraps, (m->turn + m->age) / 3 % 16, 16, 16, m->at, 3, 255, 255, 255, 255); break;
        case EMBER: if (air.ember) dot(air.ember, m->at, 1.5f * (1 - t / 61), whole, (unsigned char[]){255, 255, 255, (int)(255 * (1 - t / 61))}); break;
        case BONE: frame(air.bones, m->turn / 2 % 12, 64, 85, m->at, m->size, 200, 200, 180, 255 * (1 - t / 181)); break;
        case DUST: if (air.dust) dot(air.dust, m->at, m->size * (1 + t / 60), whole, (unsigned char[]){142, 135, 130, (int)(128 * (1 - t / 121))}); break;
        }
    }
}
void stage_draw(void) {
    if (camera_obj == 0 || air.proc == 0 || air.proc->hdr.instance != air.life) return;
    draw_motes();
    if (air.rains && air.drop && air.splash) {
        for (int i = 0; i < DROPS; i++) if (air.drops[i].age) {
            const Drop* d = &air.drops[i];
            dot(air.drop, d->at, d->fill ? 0.7f : 1, (float[]){0, 0, 1, 1}, d->fill ? (unsigned char[]){130, 130, 130, 95} : (unsigned char[]){165, 165, 165, 76});
        }
        for (int i = 0; i < RINGS; i++) if (air.rings[i].age) {
            int on = i >= RINGS - 10, n = (int)((air.rings[i].age - 1) / (on ? 1 : 1.6f)) & 15;
            dot(air.splash, air.rings[i].at, on ? 0.14f : 0.3f, (float[]){(n & 3) / 4.0f, (n >> 2) / 4.0f, 0.25f, 0.25f}, (unsigned char[]){255, 255, 255, on ? 255 : 100});
        }
    }
    if (air.snows && air.flake) {
        for (int i = 0; i < FLAKES; i++) if (air.flakes[i].age) {
            const Drop* d = &air.flakes[i];
            dot(air.flake, d->at, d->fill ? 0.08f : 0.18f, (float[]){0, 0, 1, 1}, (unsigned char[]){255, 255, 255, (int)fminf(d->age * 16, d->fill ? 176 : 255)});
        }
        for (int i = 0; i < MELTING; i++) if (air.melting[i].age) frame(air.melt, (air.melting[i].age - 1) / 7, 16, 16, air.melting[i].at, 0.1f, 255, 255, 255, 200);
    }
    if (air.palace && air.soul && air.tail) for (int below = 1; below >= 0; below--) for (int i = 0; i < FLYERS; i++) {       /* and in the floor */
        const Flyer* f = &air.flyers[i];
        const float whole[4] = {0, 0, 1, 1};
        if (!f->here || (below && f->orbits)) continue;
        for (int t = TRAIL; t >= 0; t--) {
            const float* p = t ? f->trail[t - 1] : f->at;
            dot(t ? air.tail : air.soul, (float[]){p[0], below ? -p[1] : p[1], p[2]}, 1.5f - t / 11.0f, whole, (unsigned char[]){255, 255, 255, 255 - 255 * t / 16});
        }
    }
    if (air.hails && air.stone) {
        for (int i = 0; i < HAIL; i++) if (air.stones[i].age) {
            const Stone* s = &air.stones[i];
            dot(air.stone, (float[]){s->x, s->y, s->z}, 0.14f, (float[]){(s->frame & 3) / 4.0f, (s->frame >> 2) / 4.0f, 0.25f, 0.25f}, (unsigned char[]){255, 255, 255, 190});
        }
        for (int i = 0; i < SPLASHES; i++) if (air.splashes[i].age) {
            const Splash* s = &air.splashes[i];
            dot(air.stone, s->at, 0.14f, (float[]){(s->frame & 3) / 4.0f, (s->frame >> 2) / 4.0f, 0.25f, 0.25f}, (unsigned char[]){255, 255, 255, (int)(210 * s->bright)});
        }
    }
    if (air.souls && air.soul && air.tail) for (int low = 0; low < 2; low++) for (int i = 0; i < SOULS; i++) {
        const Soul* s = &(low ? air.low : air.high)[i];
        const float whole[4] = {0, 0, 1, 1};
        float at[3];
        if (!s->here) continue;
        for (int t = TAIL - 1; t > 0; t--) if (s->age > t) {
            soul_at(s, low, t, at);
            dot(air.tail, at, 1.5f - t / 11.0f, whole, (unsigned char[]){255, 255, 255, 255 - 255 * t / 11});
        }
        soul_at(s, low, 0, at);
        dot(air.soul, at, 1.5f, whole, (unsigned char[]){255, 255, 255, 255});
    }
}

/* ---- sounds: a stage's bank has the tune, the one while the loser may be finished, the one at the end, and then what else is heard there ---- */
enum { TUNE, TUNE_FINISH, TUNE_END, SURROUNDINGS, SURROUNDINGS_0 = SURROUNDINGS, SURROUNDINGS_1 };
static unsigned int play(int id, float volume) {
    enum { MUSIC, AROUND };
    int which = id < SURROUNDINGS ? MUSIC : AROUND;
    if (bank == 0) return 0;
    sound_of_setting(which, volume);
    return mslBankPlayVolPanPitch(bank, id, which == MUSIC ? 0 : -1, 0x40, volume * game_settings.volume[which], 0, 1, 0);       /* one tune at a time, and anything else beside it */
}
unsigned int stage_sound(int id) { return play(id, id < SURROUNDINGS ? 0.55f : 0.24f); }
static float p_thunder(void) {      /* some time after the flash */
    Thunder* t = (Thunder*)apdata;
    if (t == 0) return -1;
    if (t->waited++ == 0) return 180;
    play(SURROUNDINGS + t->which, 0.4f);
    return -1;
}
static void thunder(int which) {
    Thunder* t = 0;
    MkProc* p = _create_mkproc_generic_nostack(0x3008, 0x21, p_thunder, sizeof *t, &t);
    if (p && t) { t->which = which; t->waited = 0; mk_insert(&p->hdr, &place()->child_list); }
}

/* ---- the stages ---- */

/* One of the ghosts in the House of Pekara rises out of the floor, stays for a while and goes down again. */
typedef struct Rise { MkHdr hdr; MkObj* ghost; unsigned int life; int tick; } Rise;
static float p_rise(void) {
    Rise* r = (Rise*)apdata;
    MkObj* o = r ? MK_HDR_LIVE(r->ghost, r->life) : 0;
    if (o == 0) return -1;
    int t = r->tick++ % 1382;           /* 300 below, 361 up, 360 there, 360 down */
    float up = t < 300 ? 0 : t < 661 ? (t - 300) / 360.0f : t < 1021 ? 1 : (1381 - t) / 360.0f;
    o->pos.value.y = -3 + 6 * sinf(1.5707963f * up);
    return 1;
}
static int in_haze;
static MkObj* ghost(const char* name, float x, float y, float z, float turn) {
    MkObj* o = load_arena_model(name, in_haze ? 0x3039 : 0x3038);         /* arena.c fades the former into the fog */
    if (o == 0) return 0;
    o->light_flags = 0;
    o->pos.value.x = x; o->pos.value.y = y; o->pos.value.z = z; o->ang.y = turn;
    o->flags.bit08_7 = 1; o->flags.airborne = 1; o->flags.angular_velocity_enabled = 1;      /* place and turn */
    insert_fgnd_mkobj(o);
    return o;
}
static void cruins(void) {
    static const float slide[3][3] = {{1, -0.001f, -0.001f}, {2, 0, 0.001f}, {16, 0.001f, 0}};
    for (int i = 0; i < 3; i++) start_sobj_uv_scroll(place(), (int)slide[i][0], slide[i][1], slide[i][2], 0, 0);
    NEARER(1000, 1); NEARER(1500, 2); NEARER(1600, 14, 15, 13); NEARER(800, 12); NEARER(500, 11); NEARER(300, 10, 18); NEARER(-100, 16); NEARER(-200, 17);
    MkObj* o = ghost("GHOST_1", 0, 3, 18, -0.785398f);
    if (o) {
        Rise* r = 0;
        MkProc* p = _create_mkproc_generic_nostack(0x3022, 0x1C, p_rise, sizeof *r, &r);
        morph(o, 0, "morph_0", 2, 2);
        if (p && r) { r->ghost = o; r->life = o->hdr.instance; r->tick = 0; mk_insert(&p->hdr, &o->child_list); }
    }
    morph(ghost("GHOST_2", -10, 4.5f, -21.5f, 2.541f), 0, "morph_0", 2, 2);
    morph(ghost("GHOST_3", 10, 4.5f, -21.5f, 1.78f), 0, "morph_1", 5, 0);
    air.hails = chance(4) != 0;
    if (air.hails) { start_air(); g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS; }
}

static void canvastraining(void) {
    for (int i = 0; i < 4; i++) {
        MkSobj* s = flame(1 + i, i, 0.25f, 0.05f);
        if (s) { s->flags.ang_enabled = 1; s->flags.bit09_5 = 1; }
    }
    for (int i = 5; i <= 8; i++) morph(place(), i, i < 7 ? "morph_0" : "morph_1", i < 7 ? 24 : 64, i < 7 ? 0 : 2);
    NEARER(1000, 11, 17, 18, 19, 20); NEARER(1097, 1, 2, 3, 4); NEARER(1200, 10); NEARER(1297, 7, 8); NEARER(2000, 12, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30); NEARER(2993, 9);
}

/* Lightning behind the clouds: how bright, and for how many ticks. */
typedef struct Flash { MkHdr hdr; int part, step; const int* now; } Flash;
static const int* flashes[7];
static float p_flash(void) {
    Flash* f = (Flash*)apdata;
    MkSobj* s = f && g_game_info.sky ? piece(g_game_info.sky, f->part) : 0;
    if (s == 0) return -1;
    if (f->now == 0) { f->now = flashes[chance(7)]; f->step = 0; if (f->now == 0) return -1; }
    s->z_offset = -1000;
    int bright = f->now[f->step * 2], ticks = f->now[f->step * 2 + 1];
    if (bright < 0) { f->now = 0; thunder(chance(2)); return 300 + chance(121) - 60; }
    RpGeometry* g = s->atomic->geometry;
    for (int i = 0; i < g->matList.numMaterials; i++) g->matList.materials[i]->color = (RwRGBA){255, 255, 255, bright};
    f->step++;
    return ticks;
}
static void shangentrance(void) {
    static const struct { int id; float x, y, z; } walls[15] = {{50, -1}, {51, 0, 0, -1}, {52, 0, 0, -1}, {53, 0, 0, 1}, {54, 0, 0, 1}, {55, -1}, {70, 1}, {20, 0, 0, -1}, {21, 0, 0, 1}, {22, -1}, {23, -1}, {26, 0, 0, -1}, {27, 0, 0, 1}, {28, -1}, {29, -1}};
    static const int bright[4] = {90, 100, 105, 110};
    MkSobj* s;
    if (g_game_info.sky) obj_create_sobjs(g_game_info.sky);
    start_sobj_uv_scroll(place(), 3, 0.0002f, 0, 0, 0); start_sobj_uv_scroll(place(), 6, 0.005f, 0.005f, 0, 0);
    NEARER(2000, 3); NEARER(1000, 60, 61); NEARER(1497, 7); NEARER(500, 80); NEARER(-50, 70);
    if ((s = piece(place(), 5))) s->flags.bit09_7 = 1;
    for (int i = 0; i < 7; i++) { char name[12]; snprintf(name, sizeof name, "flash_%d", i); flashes[i] = get_data_table_by_name(name); }
    for (int i = 0; i < 2; i++) {
        Flash* f = 0;
        MkProc* p = _create_mkproc_generic_nostack(0x204A, 0xE, p_flash, sizeof *f, &f);
        if (p && f) { f->part = 41 + i; f->now = 0; f->step = 0; mk_insert(&p->hdr, &place()->child_list); }
    }
    for (int i = 0; i < 6; i++) if ((s = flame(20 + i, i, 0.45f, 0.03f))) { s->flags.bit09_7 = 1; s->z_offset = -50; s->flags.bit09_5 = i < 4; }
    for (int i = 0; i < 5; i++) if ((s = piece(place(), 26 + i))) { s->flags.bit09_7 = 1; s->z_offset = -51; s->flags.bit09_5 = i < 4; }      /* their glow */
    g_game_info.wall_hider = 0;
    bgnd_start_wall_hider(0);
    if (g_game_info.wall_hider) {
        g_game_info.wall_hider->hide_distance = 196;
        for (int i = 0; i < 15; i++) { bgnd_add_new_normal_check_for_hider(walls[i].x, walls[i].y, walls[i].z, 0.75f); bgnd_add_wall_to_hide(walls[i].id); }
    }
    for (int i = 0; i < 4; i++) if ((s = piece(place(), bright[i]))) {
        s->z_offset = -50;
        if (s->atomic->geometry->matList.numMaterials > 1) s->atomic->geometry->matList.materials[1]->surface.ambient *= 1.5f;
    }
    air.souls = 1; start_air();
}

static void shang_palace(void) {
    MkSobj* s;
    piece(place(), 1);
    start_sobj_uv_scroll(place(), 1, 0.004f, -0.003f, 0.004f, -0.005f);
    if ((s = piece(place(), 2))) s->flags.bit09_7 = 1;
    for (int i = 1; i < 3; i++) morph(place(), i, "morph_0", 9, 2);
    NEARER(1000, 2, 4, 5); NEARER(100, 50); NEARER(0, 20); NEARER(-1000, 30);
    for (int i = 3; i < 7; i++) flame(i, 0, 1, 0);
    air.palace = 1; start_air();
}

/* The four statues in the Lost Tomb rock when somebody walks into them, and break when hit, or when somebody is thrown at them. Of each there is
   the whole one (5) and what falls off it (2); they are 50, 60, 70 and 80, and what stands in the way there has 11 more. */
typedef struct Fall { MkHdr hdr; int id, part, ticks; float push[3], ang[3]; } Fall;
static unsigned int rocks[4];
static void burst(const Vec* at, const float push[3], float dust) {
    for (int i = 0; i < 75; i++) {
        Mote* m = mote(SHARD, at->x - 0.3f + part() * 0.6f, at->y - 0.2f + part() * 1.2f, at->z - 0.3f + part() * 0.6f,
                       push[0] * 0.05f + part() * 0.1f - 0.05f, part() * 0.15f - 0.05f, push[2] * 0.05f + part() * 0.1f - 0.05f);
        if (m) m->size = 0.1f + part() * 0.1f;
    }
    for (int i = 0; i < 20; i++) {
        Mote* m = mote(DUST, at->x - 0.3f + part() * 0.6f, at->y - 0.2f + part() * 1.2f, at->z - 0.3f + part() * 0.6f, push[0] * 0.005f + part() * 0.002f, part() * 0.03f, push[2] * 0.005f + part() * 0.002f);
        if (m) m->size = dust;
    }
    shake_camera_y(3, 0.03f);
}
static float p_statue_top(void) {       /* flies off, turning, and breaks on the ground */
    Fall* f = (Fall*)apdata;
    MkSobj* s = f ? piece(place(), f->id + 2) : 0;
    if (s == 0) return -1;
    s->pos_vel.y -= 0.004f;
    if (s->pos.y > 0.1f) return 1;
    hide_sobj(s);
    s->flags.pos_vel_enabled = s->flags.angular_velocity_enabled = 0;
    play(SURROUNDINGS_1, 0.4f);
    burst(&s->pos, f->push, 0.5f);
    return -1;
}
static float p_rock(void) {
    Fall* f = (Fall*)apdata;
    MkSobj* s = f ? piece(place(), f->id + 5) : 0;
    if (!shown(s)) return -1;
    float a = f->ticks++ < 90 ? 0.05f * expf(f->ticks / -22.0f) * sinf(f->ticks * 0.3f) : 0;
    s->flags.ang_enabled = 1;
    s->ang.x = f->ang[0] + f->push[2] * a; s->ang.z = f->ang[2] - f->push[0] * a;
    return a == 0 ? -1 : 1;
}
static int statue_hit(BgndObstacleEventData* e) {
    int id = (int)e->event_id - 11, n = id / 10 - 5, state = e->player_pdata ? e->player_pdata->state : 0;
    if (n < 0 || n > 3 || id % 10 || e->impact_vector == 0) return 0;
    MkSobj *s = piece(place(), id + 5), *top = piece(place(), id + 2);
    float x = e->impact_vector->x, z = e->impact_vector->z, l = sqrtf(x * x + z * z);
    Fall* f = 0;
    if (s == 0 || top == 0) return 0;
    if (l > 0) { x /= l; z /= l; }
    if (e->flag_bits.player_side) { x = -x; z = -z; }        /* there it is the way the fighter is sent back */
    if (e->flag_bits.player_side && state != 0x602 && state != 0x609) {
        MkProc* old = find_mkproc_pid(0x3050 + n);
        if (old && old->hdr.instance == rocks[n]) return 0;
        MkProc* p = _create_mkproc_generic_nostack(0x3050 + n, 0x1B, p_rock, sizeof *f, &f);
        if (p == 0 || f == 0) return 0;
        rocks[n] = p->hdr.instance;
        f->id = id; f->ticks = 0; f->push[0] = x; f->push[1] = 0; f->push[2] = z; memcpy(f->ang, &s->ang, sizeof f->ang);
        mk_insert(&p->hdr, &place()->child_list);
        return 0;
    }
    float push[3] = {x, 0, z};
    hide_sobj(s); toggle_danger_zone(n);
    play(SURROUNDINGS_0, 0.4f);
    burst(&top->pos, push, 1);
    unhide_sobj(top);
    top->flags.pos_vel_enabled = 1; top->flags.angular_velocity_enabled = 1;
    top->pos_vel = (Vec){x * 0.05f, 0.1f, z * 0.05f}; top->ang_vel = (Vec){z * 0.05f, 0, -x * 0.05f};
    MkProc* p = _create_mkproc_generic_nostack(0x3054, 0x1B, p_statue_top, sizeof *f, &f);
    if (p && f) { f->id = id; memcpy(f->push, push, sizeof push); mk_insert(&p->hdr, &place()->child_list); }
    PlyrPdata* he = e->player_pdata ? e->player_pdata->his_plyr_pdata : 0;
    if (!e->flag_bits.player_side && he && e->player_pdata->his_obj && he->state & 0x1000) {      /* who is thrown about right next to it falls */
        float dx = -6 + (n & 1) * 12 - e->player_pdata->his_obj->pos.value.x, dz = -6 + (n >> 1) * 12 - e->player_pdata->his_obj->pos.value.z;
        if (dx * dx + dz * dz < 5.94579f) reaction_xfer_him(0xE3, 0.05f, 2);
    }
    return 1;
}
static void losttomb(void) {
    MkSobj* s;
    start_sobj_uv_scroll(place(), 10, -0.0025f, 0, 0, 0); start_sobj_uv_scroll(place(), 11, 0, 0.0025f, 0, 0); start_sobj_uv_scroll(place(), 12, 0.0025f, 0, 0, 0);
    start_sobj_uv_scroll(place(), 13, -0.0025f, 0, 0, 0); start_sobj_uv_scroll(place(), 30, -0.005f, 0, 0, 0);
    if ((s = piece(place(), 21))) { s->flags.angular_velocity_enabled = 1; s->ang_vel.y = 0; s->ang_vel.z = 0.001f; }
    flame(25, 0, 0.5f, 0); flame(26, 1, 0.5f, 0);
    NEARER(500, 21, 22); NEARER(200, 25, 26); NEARER(1000, 1, 2, 3, 4, 5, 6); NEARER(2000, 20); NEARER(80, 100);
    for (int id = 50; id < 90; id += 10) for (int i = 0; i < 3; i++) { MkSobj* broken = obj_find_sobj_by_id(place(), id + i) ? piece(place(), id + i) : 0; if (broken) hide_sobj(broken); }
    static const struct { int id; float far; } walls[4] = {{15, 0.75f}, {16, 0.5f}, {25, 0.75f}, {26, 0.75f}};
    g_game_info.wall_hider = 0;
    bgnd_start_wall_hider(0);
    if (g_game_info.wall_hider) {
        g_game_info.wall_hider->hide_distance = 196;
        for (int i = 0; i < 4; i++) { bgnd_add_new_normal_check_for_hider(0, 0, 1, walls[i].far); bgnd_add_wall_to_hide(walls[i].id); }
    }
    initialize_background_danger_zones();
    for (int id = 50; id < 90; id += 10) if ((s = piece(place(), id + 5))) {
        s->z_offset = 0;
        BackgroundDangerZone* z = add_background_danger_zone(s->atomic, 1, 1);
        if (z) set_danger_zone_properties(z, 1.5f, 0);
    }
    set_arena_obstacle_callback(statue_hit);
    air.torches = 1; start_air();
}

/* The Nethership rides the waves: it is the sky and the water that rock, and what hangs on it swings. Now and then it creaks, and when it does not rain
   a wave breaks on it. */
typedef struct Ride { MkHdr hdr; MkObj* water; unsigned int life; int swing[21]; float sails[3]; int turn, creak, splash; } Ride;
static const int hangs[21] = {1, 2, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 25, 26, 27};
static float p_ride(void) {
    Ride* r = (Ride*)apdata;
    MkObj *water = r ? MK_HDR_LIVE(r->water, r->life) : 0, *sky = g_game_info.sky;
    const float whole = 6.2831853f / 1024;
    if (r == 0) return -1;
    if (r->creak-- <= 0) { play(SURROUNDINGS_0 + 1 + chance(3), 0.24f); r->creak = 30 + chance(300); }
    float a = r->turn * whole, c = cosf(a), roll = 0.1f * sinf(a);
    if (water) { water->ang.z = roll; water->ang.x = 0.05f * c; }
    if (sky) { sky->ang.z = roll; sky->ang.x = 0.05f * c; }
    if (r->splash > 0) r->splash--;
    if (roll >= 0.08f && r->splash == 0 && !air.rains) { r->splash = 340; air.spray = 40; play(SURROUNDINGS_0 + 4, 0.4f); }
    for (int i = 0; i < 21; i++) {
        MkSobj* s = piece(place(), hangs[i]);
        float b = (r->turn + r->swing[i]) * whole;
        if (s == 0) continue;
        s->flags.ang_enabled = 1;
        if (i < 18) { s->flags.pos_enabled = 1; s->ang.z = 0.2f * sinf(b); s->ang.x = 0.1f * cosf(b); }
        else s->ang.y = r->sails[i - 18] - 0.05f * sinf(b);
    }
    r->turn = (r->turn + 3) & 1023;
    return 1;
}
static void ship(void) {
    MkObj* water = load_arena_model("WATER", 0x3038);
    MkSobj* s;
    if (g_game_info.sky) { obj_create_sobjs(g_game_info.sky); g_game_info.sky->flags.airborne = 1; g_game_info.sky->flags.angular_velocity_enabled = 1; }
    if (water) {
        water->flags.airborne = 1; water->flags.angular_velocity_enabled = 1;
        insert_fgnd_mkobj(water);
        morph(water, 0, "morph_0", 4, 0);
        start_sobj_uv_scroll(water, 0, 0.001f, 0, 0, 0);
    }
    NEARER(100, 1, 2, 65, 41); NEARER(1000, 40); NEARER(-20, 25, 26, 27); NEARER(-50, 50, 51, 70);
    if ((s = piece(place(), 60))) s->flags.bit08_0 = 0;
    initialize_background_danger_zones();
    for (int i = 0; i < 3; i++) if ((s = piece(place(), i < 2 ? 50 + i : 70))) {
        BackgroundDangerZone* z = add_background_danger_zone(s->atomic, 1, 1);
        if (z && i < 2) set_danger_zone_properties(z, 1.5f, 0);
        if (i == 2) s->flags.bit08_0 = 0;
    }
    Ride* r = 0;
    MkProc* p = _create_mkproc_generic_nostack(0x3022, 0xE, p_ride, sizeof *r, &r);
    if (p && r) {
        r->water = water; r->life = water ? water->hdr.instance : 0; r->turn = 0; r->creak = 60; r->splash = 0;
        for (int i = 0; i < 21; i++) r->swing[i] = i < 18 ? chance(201) - 100 : chance(101) - 50;
        for (int i = 0; i < 3; i++) { s = piece(place(), 25 + i); r->sails[i] = (i == 0 ? 0.35f : 0) + (s ? s->ang.y : 0); }
        mk_insert(&p->hdr, &place()->child_list);
    }
    air.rains = chance(4) != 0 && !getenv("MKD_DRY");        /* MKD_DRY: for tests */
    if (air.rains) g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
    start_air();
}

/* Four Buddhas in the Acid Bath spit acid at who stands before them, and it burns; one at a time. */
typedef struct Bath { MkHdr hdr; int bubble, second; float a, b, da, db; UvScrollControl* belly; } Bath;
static MkObj* fighter(int side) { return side ? g_game_info.plyr1.mirror_a : g_game_info.plyr0.mirror_a; }
static int fighting(void) { return g_game_info.flag_bits.lens_flare_enabled; }        /* a round is on */
static float p_bath(void) {
    Bath* b = (Bath*)apdata;
    int splats = 0;
    if (b == 0 || camera_obj == 0) return b ? 1 : -1;
    if (b->belly) {         /* what is in the great belly goes about */
        b->a += b->da; b->b += b->db;
        if (fabsf(b->a) > 1.5707963f) b->da = -b->da;
        if (fabsf(b->b) > 1.5707963f) b->db = -b->db;
        b->belly->rateU1 = 0.007f * cosf(b->a); b->belly->rateV1 = 0.007f * sinf(b->b);
    }
    if (fighting()) {
        if (b->bubble-- <= 0) {
            int n = chance(3);
            play(SURROUNDINGS + n, 0.4f * fminf(from_camera(0, 0) / 12, 1)); b->bubble = n ? 60 : 45;
        }
        if (chance(500) == 0) play(SURROUNDINGS + 3, 0.4f);
    }
    if (b->second > 0 && --b->second == 0) play(SURROUNDINGS + 5, 0.4f);
    for (int i = 0; i < MOTES; i++) splats += air.motes[i].kind == SPLAT || air.motes[i].kind == ACID;
    for (int head = 0; head < 4; head++) {
        float sx = head & 1 ? 1 : -1, sz = head & 2 ? 1 : -1;
        for (int side = 0; side < 2 && fighting(); side++) {
            MkObj* o = fighter(side);
            if (o == 0) continue;
            float x = o->pos.value.x, z = o->pos.value.z, x1 = x - 3.92f * sx, z1 = z - 9 * sz, x2 = x - 5.35f * sx, z2 = z - 11.75f * sz;
            if (fminf(x1 * x1 + z1 * z1, x2 * x2 + z2 * z2) > 2.25f) continue;
            if (air.stream == 0 && splats == 0) {
                float d[3] = {(3.92f - 6.359f) * sx, -2.598f, (9 - 14.513f) * sz}, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                for (int k = 0; k < 3; k++) air.spit[k] = d[k] / l;
                air.spits = head; air.stream = 180; b->second = 30; splats = 1;
                play(SURROUNDINGS + 4, 0.4f);
            } else if (air.stream && air.spits == head && exec_tick_ctr % 3 == 0) {
                adjust_player_life(side, -0.005f);
                air.burnt[side] = 12;
            }
        }
    }
    if (air.stream) {
        float sx = air.spits & 1 ? 1 : -1, sz = air.spits & 2 ? 1 : -1;
        air.stream--;
        for (int i = 0; i < 6 && air.stream > 55; i++) {
            float r = 0.9f + part() * 0.05f, j = 1.1f - r;
            Mote* m = mote(ACID, 6.359f * sx + part() * 0.1f - 0.05f, 2.598f + part() * 0.1f - 0.05f, 14.513f * sz + part() * 0.1f - 0.05f, 0.15f * air.spit[0] * (1 + j * (2 * part() - 1)),
                           0.15f * air.spit[1] * (1 + j * (2 * part() - 1)) + 0.02f, 0.15f * air.spit[2] * (1 + j * (2 * part() - 1)));
            if (m) m->size = 0.125f * r;
        }
        if (air.stream < 145 && air.stream > 20) {
            float a = part() * 6.2831853f, r = part();
            Mote* m = mote(SPLAT, 6.359f * sx + 6 * air.spit[0] + r * cosf(a), 0.1f, 14.513f * sz + 6 * air.spit[2] + r * sinf(a), 0, 0, 0);
            if (m) m->size = 0.1f;
        }
    }
    for (int side = 0; side < 2; side++) if (air.burnt[side] > 0) {
        MkObj* o = fighter(side);
        Vec at;
        air.burnt[side]--;
        if (o == 0) continue;
        get_bone_world_pos(o, chance(16), &at);
        mote(FIZZ, at.x + part() * 0.2f - 0.1f, at.y + part() * 0.1f, at.z + part() * 0.2f - 0.1f, 0, 0.01f, 0);
    }
    return 1;
}
static void danger(int id, float wide) {      /* gone while the camera is in it */
    MkSobj* s = piece(place(), id);
    BackgroundDangerZone* z = s ? add_background_danger_zone(s->atomic, 1, 1) : 0;
    if (z) set_danger_zone_properties(z, wide, 0);
}
static void acidbath(void) {
    Bath* b = 0;
    NEARER(1000, 1, 10); NEARER(500, 12, 13, 14, 15, 20, 21, 22, 23, 24, 25, 26); NEARER(125, 2, 3, 30, 31); NEARER(60, 6);
    MkSobj* trees = piece(place(), 21);
    if (trees) { MK_ATOMIC_PLUGIN(trees->atomic)->flags |= 0x80000000; trees->priority = 0x12; }      /* see-through, like the others */
    flame(2, 0, 0.5f, 0); flame(3, 2, 0.45f, 0.05f);
    initialize_background_danger_zones();
    for (int i = 0; i < 4; i++) danger(40 + i, i < 2 ? 1.5f : 1.6f);
    start_sobj_uv_scroll(place(), 5, 0, 0.003f, 0, 0); start_sobj_uv_scroll(place(), 6, 0, 0.005f, 0, 0);
    MkProc* p = _create_mkproc_generic_nostack(0x3022, 0x1C, p_bath, sizeof *b, &b);
    if (p && b) {
        b->bubble = 60; b->second = 0; b->a = -0.785f; b->b = 1.57f; b->da = b->db = 0.0174533f;
        b->belly = start_sobj_uv_scroll(place(), 4, 0.01f, 0.0001f, 0, 0);
        mk_insert(&p->hdr, &place()->child_list);
    }
    start_air();
}

/* The Lin Kuei Temple's six spires of ice break: of each there is the whole one (21 to 26) and its top, which falls (41 to 46). */
static const float spires[6][2] = {{3.42f, -6.4f}, {7.07f, 0.34f}, {2.02f, -1.4f}, {3.27f, 7.02f}, {-5.24f, 6.11f}, {-6.45f, -1.54f}};
static void ice_burst(const float at[3], const float push[3], int shards, float size, int jumps) {
    for (int i = 0; i < shards; i++) {
        Mote* m = mote(ICE, at[0] + part() * 0.6f - 0.3f, at[1] + part() * 1.2f - 0.6f, at[2] + part() * 0.6f - 0.3f, push[0] * 0.05f + part() * 0.1f - 0.05f, part() * 0.1f - 0.05f, push[2] * 0.05f + part() * 0.1f - 0.05f);
        if (m) { m->size = 0.2f * (0.2f + part() * 1.3f) * size; m->count = jumps; m->turn = chance(36); }
    }
    for (int i = 0; i < 15; i++) {
        Mote* m = mote(POWDER, at[0] + part() * 0.6f - 0.3f, at[1] + part() * 2 - 1, at[2] + part() * 0.6f - 0.3f, push[0] * 0.005f, part() * 0.03f - 0.02f, push[2] * 0.005f);
        if (m) m->size = 1.5f * size;
    }
    shake_camera_y(3, 0.03f);
}
static float p_spire_top(void) {
    Fall* f = (Fall*)apdata;
    MkSobj* s = f ? piece(place(), f->id + 20) : 0;
    if (s == 0) return -1;
    s->pos_vel.y -= 0.004f;
    if (s->pos.y > 0.1f) return 1;
    hide_sobj(s);
    s->flags.pos_vel_enabled = s->flags.angular_velocity_enabled = 0;
    play(SURROUNDINGS_1, 0.4f);
    ice_burst((float[]){s->pos.x, 0.4f, s->pos.z}, f->push, 50, 0.5f, 3);
    return -1;
}
static int spire_hit(BgndObstacleEventData* e) {
    int n = (int)e->event_id - 61, state = e->player_pdata ? e->player_pdata->state : 0;
    if (n < 0 || n > 5 || e->impact_vector == 0) return 0;
    if (e->flag_bits.player_side && state != 0x602 && state != 0x609) return 0;       /* only walked into */
    MkSobj *s = piece(place(), 21 + n), *top = piece(place(), 41 + n);
    float x = e->impact_vector->x, z = e->impact_vector->z, l = sqrtf(x * x + z * z);
    Fall* f = 0;
    if (!shown(s) || top == 0) return 0;
    if (l > 0) { x /= l; z /= l; }
    if (e->flag_bits.player_side) { x = -x; z = -z; }
    float push[3] = {x, 0, z};
    hide_sobj(s);
    play(SURROUNDINGS_0, 0.4f);
    ice_burst((float[]){spires[n][0], 1.5f, spires[n][1]}, push, 50, 1, 4);
    unhide_sobj(top);
    top->flags.pos_vel_enabled = 1; top->flags.angular_velocity_enabled = 1;
    top->pos_vel = (Vec){x * 0.01f, 0.05f, z * 0.01f}; top->ang_vel = (Vec){z * 0.05f, 0, -x * 0.05f};
    MkProc* p = _create_mkproc_generic_nostack(0x3054, 0x1B, p_spire_top, sizeof *f, &f);
    if (p && f) { f->id = 21 + n; memcpy(f->push, push, sizeof push); mk_insert(&p->hdr, &place()->child_list); }
    PlyrPdata* he = e->player_pdata ? e->player_pdata->his_plyr_pdata : 0;
    if (!e->flag_bits.player_side && he && e->player_pdata->his_obj && he->state & 0x1000) {      /* who is thrown about right next to it falls */
        float dx = spires[n][0] - e->player_pdata->his_obj->pos.value.x, dz = spires[n][1] - e->player_pdata->his_obj->pos.value.z;
        if (dx * dx + dz * dz < 5.94579f) reaction_xfer_him(0xE3, 0.05f, 2);
    }
    return 1;
}
/* What the ice mirrors turns with the camera, and icebergs go by. */
typedef struct Mirrors { MkHdr hdr; UvScrollControl* on[6]; float from[6]; } Mirrors;
static float p_mirrors(void) {
    Mirrors* m = (Mirrors*)apdata;
    if (m == 0) return -1;
    if (camera_obj == 0) return 1;
    for (int i = 0; i < 6; i++) if (m->on[i]) m->on[i]->mtx2.pos.x = 0.5f - camera_obj->ang.y / 6.2831853f - m->from[i];
    for (int i = 10; i < 17; i++) { MkSobj* s = piece(place(), i); if (s && s->pos.x > 100) s->pos.x = -150; }
    return 1;
}
static void icepalace(void) {
    static const float slide[8][3] = {{2, 0, -0.006f}, {6, 0, 0.0005f}, {7, 0, 0.001f}, {5, 0, -0.004f}, {19, 0, 0.006f}, {17, 0.002f, 0}, {1, 0.00025f, 0.00075f}, {9, 0, 0.0015f}}, speed[7] = {0.03f, 0.03f, 0.01f, 0.01f, 0.02f, 0.01f, 0.01f};
    MkSobj* s;
    Mirrors* m = 0;
    if (g_game_info.sky) obj_create_sobjs(g_game_info.sky);
    for (int i = 0; i < 8; i++) start_sobj_uv_scroll(place(), (int)slide[i][0], slide[i][1], slide[i][2], 0, 0);
    NEARER(-50, 20); NEARER(750, 2); NEARER(500, 6); NEARER(250, 5, 7); NEARER(1000, 47, 48, 49, 50, 51, 52);
    for (int i = 0; i < 7; i++) if ((s = piece(place(), 10 + i))) { s->flags.pos_enabled = 1; s->flags.pos_vel_enabled = 1; s->pos_vel = (Vec){speed[i], 0, 0}; }
    MkProc* p = _create_mkproc_generic_nostack(0x3022, 0x1C, p_mirrors, sizeof *m, &m);
    if (p && m) mk_insert(&p->hdr, &place()->child_list); else m = 0;
    initialize_background_danger_zones();
    for (int i = 0; i < 6; i++) {
        if ((s = piece(place(), 21 + i))) {
            const NativeMesh* mesh = native_mesh(s->atomic->geometry);
            s->z_offset = -10;
            UvScrollControl* u = start_sobj_uv_scroll(place(), 21 + i, 0, 0, 0.03f, 0);
            if (u) u->rateU2 = 0;
            if (m) { m->on[i] = u; m->from[i] = mesh && mesh->vertex_count ? mesh->vertices[0].uv2[0] : 0; }
        }
        for (int part = 31; part <= 41; part += 10) if ((s = piece(place(), part + i))) { s->z_offset = -10; hide_sobj(s); }
        danger(47 + i, 1.25f);
    }
    set_arena_obstacle_callback(spire_hit);
    air.snows = 1; start_air();
}

/* The Lava Shrine's creature in its egg lies still, moves a little, turns about and lies still again. */
typedef struct Embryo { MkHdr hdr; int step; MkHdr* now; unsigned int life; } Embryo;
static float p_embryo(void) {
    static const struct { const char* name; int keys, how, ticks; } steps[4] = {{"morph_2", 4, 2, 240}, {"morph_3", 12, 0, 480}, {"morph_4", 8, 2, 160}, {"morph_1", 4, 2, 600}};
    Embryo* e = (Embryo*)apdata;
    if (e == 0) return -1;
    int n = e->step++;
    if (n == 0) return 600;
    n = (n - 1) & 3;
    MkHdr* old = MK_HDR_LIVE(e->now, e->life);
    if (old) old->typed_vtbl->destroy(old);
    e->now = (MkHdr*)morph(place(), 7, steps[n].name, steps[n].keys, steps[n].how); e->life = e->now ? e->now->instance : 0;
    return steps[n].ticks;
}
static void lavashrine(void) {
    static const float slide[14][5] = {{3, 0, 0.0025f, 0, 0.001f}, {4, 0, 0.00375f, 0, 0.0015f}, {15, 0, 0.00375f, 0, 0.0015f}, {16, 0, 0.005f, 0, 0.002f}, {21, 0, 0.005f, 0, 0.002f}, {17, 0, 0.005f, 0, 0.002f}, {2, 0, 0.005f}, {8, 0, 0.005f}, {22, 0, 0.005f},
        {9, 0, 0.0035f}, {10, 0, 0.0035f}, {11, 0, 0.0035f}, {12, 0, 0.0035f}, {13, 0, 0.0035f}};
    static const struct { int id; float x, z, far; } walls[7] = {{16, 0.7071f, -0.7071f, 0.6f}, {18, 0.7071f, -0.7071f, 0.6f}, {21, 0.7071f, 0.7071f, 0.6f}, {19, 0.7071f, 0.7071f, 0.6f}, {8, 0.7071f, -0.7071f, 0.6f}, {22, 0.7071f, 0.7071f, 0.6f}, {20, 1, 0, 0.5f}};
    MkSobj* s = piece(place(), 1);
    Embryo* e = 0;
    AniTextureControl* a = s ? replace_sobj_texture_with_named_wiff(s, ART, "CRACKS", "ls_crack_ph") : 0;
    if (a) set_ani_texture_framerate(a, 0.6f);
    start_sobj_uv_scroll(place(), 1, 0.004f, 0, 0, 0);
    for (int i = 0; i < 14; i++) start_sobj_uv_scroll(place(), (int)slide[i][0], slide[i][1], slide[i][2], slide[i][3], slide[i][4]);
    if (s) s->flags.bit08_0 = 0;
    NEARER(10, 2); NEARER(0, 8, 22);
    g_game_info.wall_hider = 0;
    bgnd_start_wall_hider(0);
    if (g_game_info.wall_hider) for (int i = 0; i < 7; i++) { bgnd_add_new_normal_check_for_hider(walls[i].x, 0, walls[i].z, walls[i].far); bgnd_add_wall_to_hide(walls[i].id); }
    MkHdr* first = (MkHdr*)morph(place(), 7, "morph_0", 6, 2); morph(place(), 16, "morph_5", 17, 0); morph(place(), 21, "morph_5", 17, 0); morph(place(), 17, "morph_6", 17, 0);
    MkProc* p = _create_mkproc_generic_nostack(0x3022, 0x1C, p_embryo, sizeof *e, &e);
    if (p && e) { e->step = 0; e->now = first; e->life = first ? first->instance : 0; mk_insert(&p->hdr, &place()->child_list); }
    air.lava = 1; air.bubbles = 90; start_air();
}

/* ---- people and things that move by themselves ---- */
static const int as_people[19] = {17, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0, 0};
static AnimScript* clip_of(const char* name) {
    char whole[32];
    snprintf(whole, sizeof whole, "MOVES_%s", name);
    return arena_block(whole, 0);
}
static MkObj* lit(MkObj* o) { if (o) o->light_flags = 1; return o; }        /* by the scenery's lamps */
static AnimPdata* moves(MkObj* o, const char* how, const int* bones, float rate, float from) {
    AnimScript* clip = o ? clip_of(how) : 0;
    AnimPdata* a = clip ? animate_obj(o, clip, bones, 0, 0, rate, 0) : 0;
    if (a) a->frame = from;
    return a;
}
static MkSobj* only(MkObj* o) {       /* the one part of what has no more */
    if (o == 0) return 0;
    obj_create_sobjs(o);
    RpAtomic* a = obj_get_1st_atomic(o);
    return a ? MK_ATOMIC_PLUGIN(a)->sobj : 0;
}
static MkSobj* look(MkObj* o, float z) {
    MkSobj* s = only(o);
    if (s) s->z_offset = z;
    return s;
}
static void lens_flare(Vec* sun, const LensFlareDefinition* rings, void* walls, int n) {
    LensflarePdata* l = 0;
    MkProc* p = _create_mkproc_generic_tinystack(0x3019, 0x20, lensflare_proc, sizeof *l, &l);
    if (p == 0 || l == 0) return;
    l->sun = sun; l->rings = rings; l->walls = walls; l->count = n;
    mk_insert(&p->hdr, &place()->child_list);
}
static void* every_tick(float (*what)(void), unsigned int size) {
    void* data = 0;
    MkProc* p = _create_mkproc_generic_nostack(0x3022, 0x1C, what, size, &data);
    if (p == 0 || data == 0) return 0;
    memset((char*)data + sizeof(MkHdr), 0, size - sizeof(MkHdr));
    mk_insert(&p->hdr, &place()->child_list);
    return data;
}
typedef struct Wall { int id; float x, z, far; } Wall;
static void hide_walls(const Wall* w, int n) {     /* those that come between the camera and the fighters */
    g_game_info.wall_hider = 0;
    bgnd_start_wall_hider(0);
    if (g_game_info.wall_hider == 0) return;
    g_game_info.wall_hider->hide_distance = 196;
    for (int i = 0; i < n; i++) { bgnd_add_new_normal_check_for_hider(w[i].x, 0, w[i].z, w[i].far); bgnd_add_wall_to_hide(w[i].id); }
}

/* The Dragonfly flies: it is the mountains and clouds that go by, and they and the torches rise and fall with the beat of its wings. */
typedef struct Flight { MkHdr hdr; AnimPdata* wings; unsigned int life; MkObj *hills[10], *torch[2], *bird; int beat, cried; } Flight;
static const struct { int model; float x, y, z, turn; } hills[10] = {{7, 5200, -154, -20}, {9, 4500, -154, -650}, {6, 4600, -154, 550}, {9, 3450, -154, 650}, {6, 3450, -154, -550},
    {3, 2650, -154, -193}, {5, 1150, -154, 0}, {4, 0, -254, 175}, {8, 0, -154, -1000}, {8, 2200, -154, 1000, 3.1415927f}};
static float p_flight(void) {
    Flight* f = (Flight*)apdata;
    AnimPdata* w = f ? MK_HDR_LIVE(f->wings, f->life) : 0;
    if (f == 0) return -1;
    float now = w ? w->frame : f->beat, a = 0.0209440f * now - 2.35619f;
    f->beat = (f->beat + 1) % 300;
    for (int i = 0; i < 10; i++) if (f->hills[i]) {
        Vec* at = &f->hills[i]->pos.value;
        at->x += 0.75f; if (at->x > 2475) at->x -= 6000;
        at->y = hills[i].y + 20 * sinf(a);
    }
    for (int i = 0; i < 2; i++) if (f->torch[i]) f->torch[i]->ang.z = 0.10472f * sinf(a);
    if (f->bird) {
        Vec* at = &f->bird->pos.value;
        at->x += 1; at->y = 6 + 4 * sinf(a);
        if (at->x > 300) { at->x -= 600; at->z = part() * 160 - 80; f->cried = 0; }
        if (!f->cried && at->x > -20 && fabsf(at->z) < 20) { f->cried = 1; play(SURROUNDINGS_1, 0.24f); }
    }
    return 1;
}
static void dragonfly(void) {
    static const Wall walls[16] = {{2, 1, 0, 0.75f}, {3, 0.866f, 0.5f, 0.6f}, {4, 0.707f, 0.707f, 0.6f}, {5, 0.5f, 0.866f, 0.6f}, {6, 0, 1, 0.75f}, {7, -0.5f, 0.866f, 0.6f}, {8, -0.707f, 0.707f, 0.6f}, {9, -0.866f, 0.5f, 0.6f},
        {10, -1, 0, 0.75f}, {11, -0.866f, -0.5f, 0.6f}, {12, -0.707f, -0.707f, 0.6f}, {13, -0.5f, -0.866f, 0.6f}, {14, 0, -1, 0.75f}, {15, 0.5f, -0.866f, 0.6f}, {16, 0.707f, -0.707f, 0.6f}, {17, 0.866f, -0.5f, 0.6f}};
    int wing_bones[51], smoke_bones[8] = {6, 1, 2, 3, 4, 5, 0, 0};
    Flight* f = every_tick(p_flight, sizeof *f);
    MkObj* o;
    MkSobj* s;
    wing_bones[0] = 49; for (int i = 1; i < 49; i++) wing_bones[i] = i; wing_bones[49] = wing_bones[50] = 0;
    if (g_game_info.sky) { obj_create_sobjs(g_game_info.sky); look(g_game_info.sky, 3500); sky_in_haze = 1; }
    painted_ground = 1;
    if ((o = ghost("WINGS", -0.5f, -2.95f, 0.05f, 0))) {
        o->flags.scale_active = 1; o->scale = (Vec){1.435f, 1.435f, 1.435f};
        AnimPdata* a = moves(o, "WINGSKELETON", wing_bones, 1, 0);
        if (f && a) { f->wings = a; f->life = a->hdr.instance; }
    }
    NEARER(500, 1);
    for (int i = 0; i < 10; i++) {
        char name[16];
        snprintf(name, sizeof name, "MOUNTAIN_%d", hills[i].model);
        o = ghost(name, hills[i].x, hills[i].y, hills[i].z, hills[i].turn);
        if (f) f->hills[i] = o;
        if (o == 0) continue;
        if (hills[i].model == 5) for (int k = 1; k < 4; k++) { if ((s = piece(o, k))) s->z_offset = k == 1 ? 3000 : k == 2 ? 2000 : 500; }
        else look(o, 2500);
    }
    for (int i = 0; i < 2; i++) {
        o = ghost(i ? "TORCH_1" : "TORCH_0", -18.5f, 8.3f, i ? 20 : -20, 0);
        if (f) f->torch[i] = o;
        if ((s = look(o, 200))) { s->flags.bit09_7 = 1; AniTextureControl* a = replace_sobj_texture_with_named_wiff(s, ART, "FIRE", "firetrail01"); if (a) set_ani_texture_framerate(a, 0.65f); }
        o = ghost(i ? "SMOKE_1" : "SMOKE_0", -18.5f, 8.3f, i ? 20 : -20, 0);
        moves(o, "SMOKEY", smoke_bones, 1, 275);
        if ((s = look(o, 150))) { s->flags.bit09_7 = 1; AniTextureControl* a = replace_sobj_texture_with_named_wiff(s, ART, "FUMES", "smokey01"); if (a) set_ani_texture_framerate(a, 1); }
    }
    o = ghost("BIRD", 0, 6, 0, 0); morph(o, 0, "morph_0", 4, 0);
    if (f) f->bird = o;
    hide_walls(walls, 16);
    g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
    air.clouds = 1; air.cloud_wait = 1; start_air();
}

/* Drum Arena: thirteen who watch, each with one of the ways to sit, stand or walk; two who drum, and the big one, whose beats shake his drum. */
typedef struct Watcher { MkHdr hdr; AnimPdata* a; unsigned int life; int pose; } Watcher;
static const char* const ways[7] = {"P_CROWD4_B", "P_CROWD4_D", "P_CROWD4_E", "P_CROWD1_B", "P_CROWD2_C", "P_CROWD1_A", "P_CROWD5"};
static AnimScript* way(int pose) { return clip_of(ways[pose == 2 ? 6 : pose * 3 + chance(3)]); }
static float p_watcher(void) {
    Watcher* w = (Watcher*)apdata;
    AnimPdata* a = w ? MK_HDR_LIVE(w->a, w->life) : 0;
    if (a == 0) return -1;
    if (a->frame >= a->high_frame - 10) { transition_to_anim_script(a, way(w->pose), 1, 0.025f); a->step = 0.25f; }
    return 1;
}
typedef struct Drummer { MkHdr hdr; AnimPdata* a; unsigned int life; int step, wait; float shake; int tuned; } Drummer;
static float p_drummer(void) {
    /* which hand, how fast, and how long the sticks are then up */
    static const struct { char right; float rate; int up; } beats[9] = {{1, 0.25f, 32}, {0, 0.25f, 1}, {1, 0.25f, 25}, {0, 0.75f, 0}, {1, 0.75f, 17}, {0, 0.25f, 32}, {1, 0.25f, 1}, {0, 0.25f, 15}, {1, 0.25f, 16}};
    enum { DOWN, BACK, UP };
    Drummer* d = (Drummer*)apdata;
    AnimPdata* a = d ? MK_HDR_LIVE(d->a, d->life) : 0;
    MkSobj* drum = piece(place(), 20);
    if (a == 0) return -1;
    if (drum) { drum->flags.pos_enabled = 1; drum->pos.y += -d->shake; d->shake = fabsf(d->shake) < 0.002f ? 0 : d->shake * -0.9f; drum->pos.y += d->shake; }
    if (!d->tuned && bgnd_music_ptr1) {      /* the tune begins with his first beat, and is as long as five of his rows */
        d->tuned = 1; d->step = DOWN;
        set_anim_script(a, clip_of("DRUM1_RHAND"), 1); a->step = 0.25f; a->frame = 4;
    }
    int beat = d->step / 3 % 9, what = d->step % 3;
    if (what == DOWN && a->frame >= 4) {
        if (drum) drum->pos.y -= d->shake;
        d->shake = 0.1f; if (drum) drum->pos.y += d->shake;
        air.puffs = 20; d->step++;
    } else if (what == BACK && a->frame >= a->high_frame) {
        d->step++; d->wait = beats[beat].up;
        if (d->wait) { transition_to_anim_script(a, clip_of("DRUM1_LOOP"), 1, 0.33f); a->step = 0.25f; return 1; }
        what = UP;
    }
    if (what == UP && --d->wait <= 0) {
        d->step++; beat = d->step / 3 % 9;
        set_anim_script(a, clip_of(beats[beat].right ? "DRUM1_RHAND" : "DRUM1_LHAND"), 1); a->step = beats[beat].rate;
    }
    return 1;
}
static void near_one(MkObj* o, float wide) {
    BackgroundDangerZone* z = o ? add_background_danger_zone(only(o)->atomic, 1, 1) : 0;
    if (z) set_danger_zone_properties(z, wide, 0);
}
static void drum_arena(void) {
    static const struct { char model, pose; float x, y, z, turn; } people[13] = {{0, 1, -12.13f, 0, 13.94f, 2.0944f}, {1, 2, -12, 0, 8.02f, 2.0944f}, {0, 1, -3.92f, 0, 15.6f, 3.14159f}, {1, 1, -2.89f, 0, 15.57f, 3.14159f},
        {0, 0, 3.8f, 0, 16.01f, 3.14159f}, {1, 0, 4.8f, 0, 15.94f, 3.14159f}, {1, 0, 3.4f, 1.75f, 18.05f, 3.14159f}, {0, 0, -2.34f, 1.75f, 18.72f, 3.14159f}, {1, 1, 2.25f, 0, 16.2f, 3.14159f}, {0, 0, -0.4f, 0.8f, 16.9f, 3.14159f},
        {0, 1, 1.42f, 2.67f, 19.08f, 3.14159f}, {0, 1, 6.41f, 1.75f, 18.2f, 3.14159f}, {0, 1, 7.3f, 0.04f, 15.47f, 3.14159f}};
    static const Wall walls[7] = {{14, 0.5f, 0.86f, 0.5f}, {11, -0.28f, 0.96f, 0.5f}, {12, -0.94f, -0.34f, 0.53f}, {40, -0.866f, 0.5f, 0.707f}, {41, -0.98f, -0.208f, 0.707f}, {20, 1, 0, 0.5f}, {13, 0, -1, 0.5f}};
    static Vec sun = {-1166.3f, 703.9f, -1773.6f};
    static const LensFlareDefinition rings[] = {{-0.65f, "FLARE_2"}, {-0.5f, "FLARE_1"}, {-0.35f, "FLARE_0"}, {-0.08f, "FLARE_6"}, {0.19f, "FLARE_6"}, {0.5f, "FLARE_3"}, {0.75f, "FLARE_4"}, {1, "FLARE_5"}, {0, 0}};
    MkObj* o;
    people_in_scenery();
    look(ghost("HILL_0", 980, 150, 0, -0.13f), 2500); look(ghost("HILL_1", 1431.5f, 408, -770, 0.26f), 5000);
    morph(lit(ghost("BANNER_0", -8.931f, 4.488f, -7.9f, 6.155f)), 0, "morph_0", 25, 0); morph(lit(ghost("BANNER_1", 4.85f, 4.478f, -12.175f, 0.05f)), 0, "morph_1", 24, 0);
    morph(lit(ghost("TARP_0", 4.74f, 5.569f, 16.87f, 0)), 0, "morph_2", 10, 0); morph(lit(ghost("TARP_1", -3, 5.56f, 17.56f, 0)), 0, "morph_3", 11, 0);
    hide_walls(walls, 7);
    initialize_background_danger_zones();
    for (int i = 0; i < 13; i++) {
        o = lit(ghost(people[i].model ? "PEASANT_1" : "PEASANT_0", people[i].x, people[i].y, people[i].z, people[i].turn));
        AnimScript* clip = way(people[i].pose);
        AnimPdata* a = o && clip ? animate_obj(o, clip, as_people, 0, 0, 0.25f, 0) : 0;
        if (a == 0) continue;
        a->frame = chance(20);
        Watcher* w = every_tick(p_watcher, sizeof *w);
        if (w) { w->a = a; w->life = a->hdr.instance; w->pose = people[i].pose; }
    }
    for (int i = 0; i < 2; i++) { o = lit(i ? ghost("DRUMMER", 13.05f, 0.6f, 6.8f, 1.4f) : ghost("DRUMMER", 13, 0.6f, -8.75f, 2.2f)); moves(o, "DRUM2_A", as_people, 0.5f, i * 0.5f); near_one(o, 2); }       /* there a step of 1, but only every other tick */
    if ((o = lit(ghost("DRUMMER", -14.5f, 0, 0, 1.5708f)))) {
        o->flags.scale_active = 1; o->scale = (Vec){2.15f, 2.15f, 2.15f};
        AnimPdata* a = moves(o, "DRUM1_RHAND", as_people, 0.25f, 0);
        Drummer* d = a ? every_tick(p_drummer, sizeof *d) : 0;
        if (d) { d->a = a; d->life = a->hdr.instance; }
        near_one(o, 2);
    }
    lens_flare(&sun, rings, 0, 0);
    g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
    air.sands = 1; start_air();
}

/* Lung Hai Temple stands on a boat on a great beast's back, so the sky and all around tilt, slowly; four row it. */
typedef struct Beast { MkHdr hdr; MkObj* around; float a, b; int down_a, down_b, now; float before[50][2]; } Beast;
static void tilt(float* a, int* down, float most) {
    float by = 0.0006f * (most - fabsf(*a)) / most;
    if (by < 0.00006f) by = 0.00006f;
    if (*a > most) *down = 1; else if (*a < -most) *down = 0;
    *a += *down ? -by : by;
}
static float p_beast(void) {
    Beast* b = (Beast*)apdata;
    if (b == 0) return -1;
    MkObj* sky = g_game_info.sky;
    b->before[b->now][0] = b->a; b->before[b->now][1] = b->b;
    tilt(&b->a, &b->down_a, 0.05f); tilt(&b->b, &b->down_b, 0.04f);
    if (b->around) { b->around->ang.z = b->a; b->around->ang.x = b->b; }
    int then = (b->now + 20) % 50;          /* the sky a little later */
    if (sky) { sky->ang.z = b->before[then][0]; sky->ang.x = b->before[then][1]; }
    b->now = (b->now + 1) % 50;
    return 1;
}
static void sb_center(void) {
    static const char* const fires[3] = {"sb_fire_ph_A", "sb_fire_ph_B", "sb_fire_ph_C"};
    static const float rowers[4][3] = {{12, 12, 0.78f}, {-12, 12, 5.495f}, {-12, -12, -2.35f}, {12, -12, 2.35f}};
    static const struct { int id, table, keys, how; } shapes[6] = {{6, 0, 25, 0}, {7, 1, 24, 0}, {4, 2, 64, 2}, {9, 2, 64, 2}, {10, 2, 64, 2}, {2, 3, 5, 2}};
    static const float back[8][2] = {{4, 100}, {8, 750}, {30, 500}, {31, 750}, {32, 1000}, {9, 50}, {10, 50}};
    Beast* b = every_tick(p_beast, sizeof *b);
    people_in_scenery();
    MkObj* o = lit(ghost("OUTSIDE", 0, 0, 0, 0));
    MkSobj* s;
    if (g_game_info.sky) { obj_create_sobjs(g_game_info.sky); look(g_game_info.sky, 3000); g_game_info.sky->flags.airborne = 1; g_game_info.sky->flags.angular_velocity_enabled = 1; }
    if (o) {
        obj_create_sobjs(o);
        for (int i = 0; i < 7; i++) if ((s = piece(o, (int)back[i][0]))) { s->z_offset = back[i][1]; if (i > 4) s->flags.bit08_0 = 0; }
        if ((s = piece(o, 5))) hide_sobj(s);
        start_sobj_uv_scroll(o, 4, 0, 0.000625f, 0, 0);
        for (int i = 0; i < 6; i++) { char name[12]; snprintf(name, sizeof name, "morph_%d", shapes[i].table); morph(o, shapes[i].id, name, shapes[i].keys, shapes[i].how); }
        if ((s = piece(o, 1))) for (int i = 0; i < 3; i++) {
            AniTextureControl* a = replace_sobj_texture_with_named_wiff(s, ART, "FLAMES", fires[i]);
            if (a) { set_ani_texture_frame(a, a->numframes / 3 * i); set_ani_texture_framerate(a, 0.45f + 0.05f * i); }
        }
    }
    if (b) b->around = o;
    initialize_background_danger_zones();
    for (int i = 1; i < 9; i++) if ((s = piece(place(), i))) { s->z_offset = -50; danger(i, 1.5f); }
    for (int i = 0; i < 4; i++) {
        o = lit(ghost("ROWER", rowers[i][0], 0.25f, rowers[i][1], rowers[i][2]));
        if (o == 0) continue;
        o->flags.scale_active = 1; o->scale = (Vec){1.3f, 1.3f, 1.3f};
        moves(o, "ROWING", as_people, 0.25f, i * 0.25f);       /* a step of 0.5 every other tick */
    }
    air.rains = chance(4) != 0 && !getenv("MKD_DRY");
    if (air.rains) g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
    air.cascades = 1; start_air();
}

/* Sarna Ruins: a tornado goes by behind them and comes again; sand blows, and a dust devil gets up now here, now there. */
extern void morph_begin(struct MorphState* shape, MorphScript* script, unsigned int how);     /* game/src/runtime/mk_anim.c */
extern int morph_over(struct MorphState* shape);
typedef struct Storm { MkHdr hdr; MkObj *tornado, *foot, *low, *top; struct MorphState *shape_low, *shape_top; int leg, wait, act, left, spot; } Storm;
static float p_storm(void) {
    static const float path[4][2] = {{-50, -45}, {-20, -45}, {-8, -37}, {75, -37}};
    static const struct { float x, z, vx, vz; int ticks; } spots[2] = {{18.96f, 2.99f, 0.015f, 0.015f, 300}, {19.45f, 19.71f, 0, -0.02f, 180}};
    static MorphScript acts[5];         /* its top gets up, turns and falls, its foot gets up and falls */
    static const char keys[5] = {3, 1, 3, 1, 1};
    enum { TOP_UP, TOP_ON, TOP_DOWN, LOW_UP, LOW_DOWN };
    Storm* t = (Storm*)apdata;
    if (t == 0) return -1;
    if (t->tornado) {
        Vec* at = &t->tornado->pos.value;
        if (t->wait > 0) { if (--t->wait == 0) { at->x = path[0][0]; at->z = path[0][1]; t->leg = 1; } }
        else {
            float dx = path[t->leg][0] - at->x, dz = path[t->leg][1] - at->z, l = sqrtf(dx * dx + dz * dz);
            if (l > 0.05f) { at->x += dx / l * 0.05f; at->z += dz / l * 0.05f; }
            else if (++t->leg == 4) t->wait = 60;
        }
        t->tornado->flags.hidden = t->wait > 0;
        if (t->foot) { t->foot->flags.hidden = t->wait > 0; get_bone_world_pos(t->tornado, 6, &t->foot->pos.value); }
    }
    if (t->shape_low == 0 || t->shape_top == 0) return 1;
    for (int i = 0; i < 5; i++) { char name[12]; snprintf(name, sizeof name, "morph_%d", 2 + i); acts[i].frame_count = keys[i]; acts[i].frame_table = get_data_table_by_name(name); if (acts[i].frame_table == 0) return 1; }
    for (int i = 0; i < 2; i++) { MkObj* o = i ? t->low : t->top; o->pos.value.x += spots[t->spot].vx; o->pos.value.z += spots[t->spot].vz; }
    if (t->act == 0) {
        t->spot = chance(2); t->act = 1;
        for (int i = 0; i < 2; i++) { MkObj* o = i ? t->low : t->top; o->pos.value = (Vec){spots[t->spot].x, i ? 1.25f : 1, spots[t->spot].z}; o->ang.y = 4.7124f; }
        morph_begin(t->shape_low, &acts[LOW_UP], 3);
        morph_begin(t->shape_top, &acts[TOP_UP], 3);
    } else if (t->act == 1) {
        if (!morph_over(t->shape_top)) return 1;
        morph_begin(t->shape_top, &acts[TOP_ON], 2);
        t->left = spots[t->spot].ticks; t->act = 2;
    } else if (t->act == 2) {
        if (t->left-- > 0) return 1;
        morph_begin(t->shape_low, &acts[LOW_DOWN], 3);
        morph_begin(t->shape_top, &acts[TOP_DOWN], 3);
        t->act = 3;
    } else if (morph_over(t->shape_top)) t->act = 0;
    return 1;
}
static MkObj* blows(const char* name, float x, float y, float z, float nearer, float u, float v) {
    MkObj* o = ghost(name, x, y, z, 0);
    MkSobj* s = look(o, nearer);
    if (s == 0) return 0;
    s->flags.bit09_7 = 1; start_sobj_uv_scroll(o, s->id_flags & 0xFFF, u, v, 0, 0);
    return o;
}
static void temple(void) {
    static const Wall walls[4] = {{1, 0, 1, 0.75f}, {2, 0, -1, 0.75f}, {3, 1, 0, 0.75f}, {4, 1, 0, 0.75f}};
    static const int funnel[10] = {1, 2, 3, 4, 5, 6, 7, 8, 0, 0}, sand[8] = {7, 1, 2, 3, 4, 5, 6, 0};
    static Vec sun = {-250, 56, 66};
    static const LensFlareDefinition rings[] = {{-0.65f, "FLARE_2"}, {-0.5f, "FLARE_1"}, {-0.35f, "FLARE_0"}, {-0.08f, "FLARE_6"}, {0.19f, "FLARE_6"}, {0.5f, "FLARE_3"}, {0.75f, "FLARE_4"}, {1, "FLARE_5"}, {0, 0}};
    static struct { int across; float at; Vec from, to; } ruins[3] = {{0, -15, {-15, 0, -2.8f}, {-15, 8, 2.8f}}, {0, -39.8f, {-39.8f, 0, 0.1f}, {-39.8f, 12, 9}}, {0, -39.8f, {-39.8f, 10, 1.6f}, {-39.8f, 14, 7.5f}}};
    Storm* t = every_tick(p_storm, sizeof *t);
    MkObj *tornado = blows("TORNADO", -50, 64, -45, 700, -0.016f, 0.08f), *foot = blows("TORNADO_FOOT", 0, 0, 0, 680, -0.012f, 0);
    if (g_game_info.sky) { obj_create_sobjs(g_game_info.sky); look(g_game_info.sky, 1500); }
    painted_ground = 1;
    if (tornado) tornado->fallback_bone_index = 7;       /* where its bones begin: the last in the list, unlike in all else that moves */
    moves(tornado, "TORNADO", funnel, 0.5f, 0);
    blows("SAND_0", 0, 0, 0, -400, -0.016f, 0); blows("SAND_1", 0, 0, 0, 1000, -0.016f, 0); blows("SAND_3", 0, 0, 0, 0, -0.016f, 0);
    moves(blows("SAND_2", -26.6f, 3.356f, 0, -3000, -0.012f, 0), "SANDBLO8", sand, 1, 0);
    MkObj* face = ghost("FACE", 0, 0, 0, 0);
    look(face, 500); morph(face, 0, "morph_0", 12, 2);
    MkObj *top = blows("DEVIL_TOP", 0, 0, 0, 500, -0.016f, 0.02f), *low = blows("DEVIL_LOW", 0, 0, 0, 490, -0.016f, 0);
    if (t) {
        t->tornado = tornado; t->foot = foot; t->leg = 1; t->top = top; t->low = low;
        t->shape_top = top ? morph(top, 0, "morph_1", 7, 0) : 0; t->shape_low = low ? morph(low, 0, "morph_5", 1, 3) : 0;
    }
    hide_walls(walls, 4);
    lens_flare(&sun, rings, ruins, 3);
    g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
}

/* Moloch's Lair: its four columns break when somebody is thrown at them, and the skull on top falls off and takes the foot with it. */
static const float columns[4][2] = {{4, -4}, {-4, -4}, {-4, 4}, {4, 4}};
static float p_skull(void) {
    Fall* f = (Fall*)apdata;
    MkSobj* s = f ? piece(place(), f->id + 8) : 0;
    if (s == 0) return -1;
    s->pos_vel.y -= 0.004f;
    if (s->pos.y > 1) return 1;
    MkSobj* stump = piece(place(), f->id + 4);
    if (stump) hide_sobj(stump);
    hide_sobj(s);
    s->flags.pos_vel_enabled = s->flags.angular_velocity_enabled = 0;
    play(SURROUNDINGS, 0.4f);
    burst(&s->pos, f->push, 0.5f);
    for (int i = 0; i < 40; i++) {
        Mote* m = mote(BONE, s->pos.x + part() * 0.6f - 0.3f, s->pos.y + part() * 0.6f - 0.3f, s->pos.z + part() * 0.6f - 0.3f, f->push[0] * 0.03f + part() * 0.1f - 0.05f, part() * 0.12f, f->push[2] * 0.03f + part() * 0.1f - 0.05f);
        if (m) { m->size = 0.1f + part() * 0.15f; m->turn = chance(24); }
    }
    return -1;
}
static int column_hit(BgndObstacleEventData* e) {
    int n = (int)e->event_id - 61, state = e->player_pdata ? e->player_pdata->state : 0;
    if (n < 0 || n > 3 || e->impact_vector == 0) return 0;
    if (e->flag_bits.player_side && state != 0x602 && state != 0x609) return 0;       /* only walked into */
    MkSobj *s = piece(place(), 37 + n), *skull = piece(place(), 45 + n);
    float x = e->impact_vector->x, z = e->impact_vector->z, l = sqrtf(x * x + z * z);
    Fall* f = 0;
    if (!shown(s) || skull == 0) return 0;
    if (l > 0) { x /= l; z /= l; }
    if (e->flag_bits.player_side) { x = -x; z = -z; }
    float push[3] = {x, 0, z};
    hide_sobj(s); toggle_danger_zone(n);
    play(SURROUNDINGS, 0.4f);
    burst(&(Vec){columns[n][0], 1.88f, columns[n][1]}, push, 1);
    skull->flags.pos_vel_enabled = 1; skull->flags.angular_velocity_enabled = 1;
    skull->pos_vel = (Vec){x * 0.05f, 0.05f, z * 0.05f}; skull->ang_vel = (Vec){z * 0.05f, 0, -x * 0.05f};
    MkProc* p = _create_mkproc_generic_nostack(0x3054, 0x1B, p_skull, sizeof *f, &f);
    if (p && f) { f->id = 37 + n; memcpy(f->push, push, sizeof push); mk_insert(&p->hdr, &place()->child_list); }
    PlyrPdata* he = e->player_pdata ? e->player_pdata->his_plyr_pdata : 0;
    if (!e->flag_bits.player_side && he && e->player_pdata->his_obj && he->state & 0x1000) {      /* who is thrown about right next to it falls */
        float dx = columns[n][0] - e->player_pdata->his_obj->pos.value.x, dz = columns[n][1] - e->player_pdata->his_obj->pos.value.z;
        if (dx * dx + dz * dz < 5.94579f) reaction_xfer_him(0xE3, 0.05f, 2);
    }
    return 1;
}
static void molochlair(void) {
    static const char from[11] = {0, 8, 4, 12, 0, 8, 4, 12, 0, 8, 4};
    static const Wall walls[27] = {{1, 0.55f, 0.83f, 0.75f}, {2, 0.98f, 0.2f, 0.75f}, {3, 0.55f, -0.83f, 0.75f}, {4, -0.55f, -0.83f, 0.75f}, {5, -0.98f, 0.2f, 0.75f}, {6, -0.55f, 0.83f, 0.75f}, {7, 0, -1, 0.75f}, {8, 0, -1, 0.75f}, {9, 0, -1, 0.75f},
        {10, 0, -1, 0.75f}, {11, 0, -1, 0.75f}, {14, -0.92f, -0.38f, 0.75f}, {15, 0.92f, -0.38f, 0.75f}, {20, 0, 1, 0.5f}, {21, 0, 1, 0.75f}, {22, -0.55f, 0.83f, 0.75f}, {23, -0.83f, 0.55f, 0.75f}, {24, -0.98f, 0.2f, 0.75f},
        {25, -0.92f, -0.38f, 0.75f}, {26, -0.55f, -0.83f, 0.75f}, {27, 0, -1, 0.5f}, {28, 0, -1, 0.75f}, {29, 0.55f, -0.83f, 0.75f}, {30, 0.92f, -0.38f, 0.75f}, {31, 0.98f, 0.2f, 0.75f}, {32, 0.83f, 0.55f, 0.75f}, {33, 0.55f, 0.83f, 0.75f}};
    MkSobj* s;
    for (int i = 0; i < 11; i++) if ((s = piece(place(), 1 + i))) {
        AniTextureControl* a = replace_sobj_texture_with_named_wiff(s, ART, "FLAMES", s->atomic->geometry->matList.materials[0]->texture->name);
        if (a) { set_ani_texture_frame(a, from[i]); set_ani_texture_framerate(a, 0.5f); }
        s->flags.bit09_5 = 1;
    }
    if ((s = piece(place(), 12))) s->flags.bit09_7 = 1;
    initialize_background_danger_zones();
    for (int i = 0; i < 4; i++) {
        if ((s = piece(place(), 37 + i))) { s->z_offset = -50; danger(37 + i, 1.5f); }
    }
    hide_walls(walls, 27);
    set_arena_obstacle_callback(column_hit);
    start_air();
}

/* Portal, not Deception's own of that name: a platform with eight lamps and a great head, in the stream of a portal. Broken wood and scraps fly by,
   a boat rocks behind, and lightning strikes in two places, near and far. */
extern void native_lamp_color(int lamp, float red, float green, float blue);      /* arena.c */
extern RwMatrix* RwMatrixRotate(RwMatrix* m, const RwV3d* axis, float degrees, int how);
extern RwMatrix* RwMatrixTranslate(RwMatrix* m, const RwV3d* by, int how);
enum { WOOD = 20 };
typedef struct Drift { MkHdr hdr; PebbleData* wood; unsigned int life; float turn[WOOD], speed[WOOD]; int a, b, c, d; } Drift;
static float p_drift(void) {
    static const RwV3d axis = {1, 0, 1};
    Drift* f = (Drift*)apdata;
    PebbleData* wood = f ? MK_HDR_LIVE(f->wood, f->life) : 0;
    const float round = 6.2831853f;
    MkSobj* s;
    if (f == 0) return -1;
    for (int i = 0; wood && i < WOOD; i++) {
        RwMatrix* m = &wood->pebbles[i].matrix;
        if (m->pos.z < -250) m->pos.z = 60;
        RwMatrixRotate(m, &axis, f->turn[i], 1);
        m->pos.z += f->speed[i];
    }
    f->a = (f->a + 1) % 580; f->b = (f->b + 1) % 820;       /* the head and its glow */
    for (int i = 2; i < 4; i++) if ((s = piece(place(), i))) { s->flags.pos_enabled = 1; s->pos.y = 20 + 3 * sinf(round * f->a / 580); s->pos.z = 5 * sinf(round * f->b / 820); }
    f->c = (f->c + 1) % 240; f->d = (f->d + 1) % 360;       /* the boat */
    if ((s = piece(place(), 1))) {
        float a = round * f->c / 240;
        s->pos.y = -6.89f + 0.5f * sinf(a); s->ang.x = 0.1309f * sinf(a + 0.5236f); s->ang.z = 0.0655f * sinf(round * f->d / 360);
    }
    return 1;
}
typedef struct Bolt { MkHdr hdr; MkObj* o; unsigned int life; AniTextureControl* a; int step; float wide, z, deep; } Bolt;
static float p_bolt(void) {
    Bolt* b = (Bolt*)apdata;
    MkObj* o = b ? MK_HDR_LIVE(b->o, b->life) : 0;
    if (o == 0) return -1;
    int n = b->step++ % 5, bright = n == 1 || n == 3;
    if (b->step == 1) return chance(300);       /* the first one some time after the start */
    if (n == 1) { set_ani_texture_framerate(b->a, 0.25f); set_ani_texture_frame(b->a, 0); unhide_obj(o); play(SURROUNDINGS_1 + chance(2), 0.4f); }
    if (n == 0) {
        o->pos.value.x = (part() * 2 - 1) * b->wide; o->pos.value.z = b->z + (part() * 2 - 1) * b->deep; o->ang.z = (part() * 2 - 1) * 0.785f;
        hide_obj(o);
        return 300 + chance(300);
    }
    for (int lamp = 0x2005; lamp <= 0x2007; lamp += 2) { if (bright) native_lamp_color(lamp, 1, 1, 1); else native_lamp_color(lamp, 0.41f, 0.57f, 0.74f); }
    return n == 3 ? 4 : n == 4 ? 1 : 8;
}
static void portal(void) {
    static const Wall walls[8] = {{4, -0.58f, 0.81f, 0.5f}, {5, -0.82f, 0.57f, 0.5f}, {6, -0.82f, -0.57f, 0.5f}, {7, -0.58f, -0.81f, 0.5f}, {8, 0.58f, -0.81f, 0.5f}, {9, 0.82f, -0.57f, 0.5f}, {10, 0.82f, 0.57f, 0.5f}, {11, 0.58f, 0.81f, 0.5f}};
    static const float strikes[2][3] = {{150, -200, 100}, {50, -550, 300}};      /* how far to the sides, how far off, and give or take */
    MkSobj* s;
    MkObj* o;
    Drift* f = every_tick(p_drift, sizeof *f);
    NEARER(100, 0x19); NEARER(90, 0x32); NEARER(600, 0xC); NEARER(1000, 0x3C); NEARER(2000, 0x1E);
    start_sobj_uv_scroll(place(), 0xC, 0, 0.002f, 0, 0); start_sobj_uv_scroll(place(), 0x14, -0.004f, 0, 0, 0);
    if ((s = piece(place(), 0x3C))) { s->flags.pos_enabled = 1; s->pos = (Vec){0, 0, 0}; start_sobj_uv_scroll(place(), 0x3C, -0.004f, -0.002f, -0.002f, -0.001f); }
    for (int i = 0; i < 8; i++) if ((s = piece(place(), 4 + i))) {
        s->flags.pos_enabled = 1; s->pos = (Vec){portal_lamps[i][0], 1.5f, portal_lamps[i][1]};
        s->flags.bit09_5 = 1; s->flags.bit09_7 = 1;         /* faces the camera */
    }
    if ((s = piece(place(), 1))) { s->flags.pos_enabled = 1; s->flags.ang_enabled = 1; s->pos = (Vec){0, -6.89f, 106}; s->ang.y = -2.72f; }
    hide_walls(walls, 8);
    if (g_game_info.wall_hider) g_game_info.wall_hider->hide_distance = 100;
    for (int i = 0; i < 2; i++) {
        if ((o = ghost("BOLT", 0, 0, strikes[i][1], 0)) == 0) continue;
        s = only(o);
        AniTextureControl* a = s ? replace_sobj_texture_with_named_wiff(s, ART, "LIGHTNING", "lightning01") : 0;
        o->pos.value.x = (part() * 2 - 1) * strikes[i][0]; o->pos.value.z += (part() * 2 - 1) * strikes[i][2];
        hide_obj(o);
        Bolt* b = a ? every_tick(p_bolt, sizeof *b) : 0;
        if (b) { b->o = o; b->life = o->hdr.instance; b->a = a; b->wide = strikes[i][0]; b->z = strikes[i][1]; b->deep = strikes[i][2]; }
    }
    if (f && (o = ghost("WOOD", 0, 0, 60, 0)) && (s = only(o)) && (f->wood = create_pebble_userdata(s, WOOD, 0))) {
        f->life = f->wood->hdr.instance;
        s->flags.bit09_4 = 1;
        for (int i = 0; i < WOOD; i++) {
            RwMatrix* m = &f->wood->pebbles[i].matrix;
            RwV3d axis = {part() * 3.1416f - 1.5708f, part() * 6.28319f, part() * 1.5708f}, at = {part() * 50 - 25, 2.5f + part() * 25, -130 * part()};
            RwMatrixRotate(m, &axis, part() * 180 - 90, 0);
            RwMatrixTranslate(m, &at, 2);
            f->turn[i] = 1 + part() * 15; f->speed[i] = -0.5f - part();
        }
    }
    g_game_info.section->secondary_music_id = 0x7DA0000 | SURROUNDINGS;
    air.portal = 1; start_air();
}

static const struct { const char *file, *art, *name; void (*start)(void); } stages[STAGES] = {
    {"da_cruins.ssf", "DA_CRUINS", "HOUSE OF PEKARA", cruins},
    {"da_canvastraining.ssf", "DA_CANVASTRAINING", "WU SHI ACADEMY", canvastraining},
    {"da_shangentrance.ssf", "DA_SHANGENTRANCE", "PALACE GROUNDS", shangentrance},
    {"da_shang_palace.ssf", "DA_SHANG_PALACE", "SHANG TSUNG'S PALACE", shang_palace},
    {"da_losttomb.ssf", "DA_LOSTTOMB", "LOST TOMB", losttomb},
    {"da_ship.ssf", "DA_SHIP", "NETHERSHIP", ship},
    {"da_acidbath.ssf", "DA_ACIDBATH", "ACID BATH", acidbath},
    {"da_icepalace.ssf", "DA_ICEPALACE", "LIN KUEI TEMPLE", icepalace},
    {"da_lavashrine.ssf", "DA_LAVASHRINE", "LAVA SHRINE", lavashrine},
    {"da_dragonfly.ssf", "DA_DRAGONFLY", "DRAGONFLY", dragonfly},
    {"da_drum_arena.ssf", "DA_DRUM_ARENA", "DRUM ARENA", drum_arena},
    {"da_sb_center.ssf", "DA_SB_CENTER", "LUNG HAI TEMPLE", sb_center},
    {"da_temple.ssf", "DA_TEMPLE", "SARNA RUINS", temple},
    {"da_molochlair.ssf", "DA_MOLOCHLAIR", "MOLOCH'S LAIR", molochlair},
    {"da_portal.ssf", "DA_PORTAL", "DEADLY ALLIANCE PORTAL", portal}};        /* Deception has a Portal of its own */

int stages_to_choose(void) {
    static int there = -1;
    if (there < 0) { there = 1; for (int i = 0; i < STAGES; i++) if (disc_file(stages[i].file) == 0) there = 0; }
    return there && !online_busy() ? STAGES : 0;
}
static int number(int place) { return place >= FIRST_STAGE && place < FIRST_STAGE + STAGES ? place - FIRST_STAGE : -1; }
const char* stage_file_name(int place) { return number(place) < 0 ? 0 : stages[number(place)].file; }
const char* stage_name(int place) { return number(place) < 0 ? 0 : stages[number(place)].name; }

/* The disc has none, so tools/stage_pictures.py took one of each. */
RwTexture* stage_picture(int place) {
    static OUTLIVES unsigned char* pixels[STAGES];
    static OUTLIVES int w[STAGES], h[STAGES];
    int i = number(place);
    char name[40];
    if (i < 0) return 0;
    if (pixels[i] == 0) {
        snprintf(name, sizeof name, "%.*s.png", (int)strlen(stages[i].file) - 4, stages[i].file);
        pixels[i] = picture_file(name, &w[i], &h[i]);
        if (h[i] > w[i] / 2) h[i] = w[i] / 2;       /* without the ground before one's feet */
        if (pixels[i] == 0) { w[i] = h[i] = 8; pixels[i] = picture_room(64 * 4); for (int k = 0; k < 64; k++) pixels[i][k * 4 + 3] = 255; }
    }
    RwRaster* r = RwRasterCreate(w[i], h[i], 32, 0x504 | 0x80);
    r->unk04 = pixels[i]; r->unk18 = w[i] * 4; r->unk28 = w[i]; r->unk2C = h[i];
    RwTexture* t = RwTextureCreate(r);
    t->filter_flags = 0x1102;
    return t;
}

/* What the game knows about its own disc's files, for one of these: its first part is the pictures and models. */
const MkFileEntry* stage_file(const char* name, const unsigned int* head) {
    static MkFileInfo files[STAGES], art[STAGES];
    static MkFileEntry tables[STAGES][3];
    for (int i = 0; i < STAGES; i++) if (!strcmp(stages[i].file, name)) {
        files[i].name = stages[i].file;
        art[i].name = stages[i].art; art[i].type = MK_FILE_TYPE_SECTION;
        tables[i][0].info = &files[i]; tables[i][1].info = &art[i]; tables[i][1].offset = head[8]; tables[i][1].size = head[9];
        return tables[i];
    }
    if (!strncmp(name, "motor_", 6)) {      /* one of Motor Kombat's tracks: MOTOR_VOLCANO */
        static char file[40], section[40];
        static MkFileInfo info, pictures;
        static MkFileEntry table[3];
        snprintf(file, sizeof file, "%s", name); snprintf(section, sizeof section, "%.*s", (int)strlen(name) - 4, name);
        for (char* c = section; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        info.name = file; pictures.name = section; pictures.type = MK_FILE_TYPE_SECTION;
        table[0].info = &info; table[1].info = &pictures; table[1].offset = head[8]; table[1].size = head[9];
        return table;
    }
    return 0;
}

/* The ground is drawn first, so the fighters' shadows can go on it: whatever has a triangle right under the middle. */
static RpAtomic* first_ground(RpAtomic* a, void* unused) {
    const NativeMesh* m = native_mesh(a->geometry);
    const RwMatrix* at = RwFrameGetLTM(a->object.parent);
    MkSobj* s = MK_ATOMIC_PLUGIN(a)->sobj;
    float top = -1000, foot = 1000;
    for (unsigned int i = 0; m && i < m->vertex_count; i++) {
        const float* v = m->vertices[i].pos;
        float y = v[0] * at->right.y + v[1] * at->up.y + v[2] * at->at.y + at->pos.y;
        top = fmaxf(top, y); foot = fminf(foot, y);
    }
    if (s && top < 0.05f && foot < -1 && !(MK_ATOMIC_PLUGIN(a)->flags & 0x80000000)) { s->priority = 7; return a; }       /* what the ground mirrors, seen through it */
    for (unsigned int i = 0; m && s && i + 2 < m->index_count; i += 3) {
        float p[3][3];
        int turns = 0;
        for (int k = 0; k < 3; k++) {
            const float* v = m->vertices[m->indices[i + k]].pos;
            p[k][0] = v[0] * at->right.x + v[1] * at->up.x + v[2] * at->at.x + at->pos.x;
            p[k][1] = v[0] * at->right.y + v[1] * at->up.y + v[2] * at->at.y + at->pos.y;
            p[k][2] = v[0] * at->right.z + v[1] * at->up.z + v[2] * at->at.z + at->pos.z;
        }
        for (int k = 0; k < 3; k++) { const float *b = p[k], *c = p[(k + 1) % 3]; turns += (c[0] - b[0]) * (0.1f - b[2]) > (c[2] - b[2]) * (0.1f - b[0]) ? 1 : -1; }
        if (abs(turns) == 3 && fabsf(p[0][1]) < 0.5f) { s->priority = 8; break; }
    }
    return a;
}

void stage_begin(const char* art) {
    extern int objects_update_themselves;
    memset(&air, 0, sizeof air); bank = 0; sky_in_haze = painted_ground = 0;
    if (!objects_update_themselves) return;     /* only looked at */
    for (int i = 0; art && i < STAGES; i++) if (!strcmp(stages[i].art, art)) {
        static struct { void (*callback)(void*); int status; void* result; } response;
        char file[40];
        dice = mt[mti];         /* so that the weather is another each time. Only looked at: the fight's own chance stays as it was, and online both see the same */
        snprintf(file, sizeof file, "%.*s.msb", (int)strlen(stages[i].file) - 4, stages[i].file);
        response.callback = 0;
        mslBankLoadAsync(0, 0, file, &response); bank = response.status ? 0 : response.result;
        g_game_info.section->secondary_music_id = -1;
        in_haze = i > 8;
        stages[i].start();
        obj_create_sobjs(place());
        RpClumpForAllAtomics(place()->clumps[0], first_ground, 0);
    }
}
