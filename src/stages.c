/* What moves in Deadly Alliance's stages. tools/deadly_alliance.py made each into a file like those of Deception's own arenas, so arena.c loads it
   as one of them; what those arenas have in their scripts was in that game's program, and is here: skies that scroll, flames, banners and ghosts,
   the lightning, the hail and the souls. The numbers are that program's. */
#include "assets.h"
#include "runtime/plyr_pdata.h"
#include "game/settings.h"
#include "runtime/anim_api.h"
#include "runtime/image.h"
#include "runtime/mk_cmdscript.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_struct.h"
#include "runtime/asset.h"
#include "runtime/mk_fileinfo.h"
#include "game/bgnd.h"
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

extern unsigned char* picture_file(const char* name, int* width, int* height);
extern RwRaster* RwRasterCreate(int width, int height, int depth, int flags);
extern NativeMesh* native_mesh(RpGeometry* geometry);
extern MkObj *camera_obj, *load_arena_model(const char* name, int type);
extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);
extern void sound_of_setting(int which, float share), mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
enum { ART = 0x2001E };         /* where arena.c keeps an arena's pictures in a fight */

/* ---- chance, apart from the game's own ---- */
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

static void morph(MkObj* o, int id, const char* name, int keys, int how) {
    static MorphScript scripts[4];
    static int next;
    MorphScript* s = &scripts[next++ & 3];
    s->frame_count = keys; s->frame_table = get_data_table_by_name(name);
    if (o && s->frame_table) obj_start_morph(o, id, s, how);
}

/* A flame's picture is one of a row; every flame begins at another. */
static MkSobj* flame(int id, int n, float rate, float rate_more) {
    MkSobj* s = piece(place(), id);
    AniTextureControl* a = s ? replace_sobj_texture_with_named_wiff(s, ART, "FLAMES", s->atomic->geometry->matList.materials[0]->texture->name) : 0;
    if (a) { set_ani_texture_frame(a, a->numframes / 4 * n % a->numframes); set_ani_texture_framerate(a, rate + rate_more * n); }
    return s;
}

/* ---- what is in the air ---- */
enum { HAIL = 700, SPLASHES = 128, SOULS = 30, TAIL = 11 };
typedef struct Stone { int age; float x, y, z; int frame; } Stone;
typedef struct Splash { int age; float at[3], speed[3]; int frame; float bright; } Splash;
typedef struct Soul { int here; float away, in, up, angle, age; } Soul;
static struct {
    MkProc* proc; unsigned int life;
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
    for (int i = 0; i < SPLASHES; i++) {
        Splash* s = &air.splashes[i];
        if (s->age) {
            s->speed[1] -= 0.008f; s->frame = (s->frame + 1) & 15; s->age++;
            for (int k = 0; k < 3; k++) s->at[k] += s->speed[k];
            if (s->at[1] > 0) continue;
            s->age = 0;
        }
        if (thrown == 0) continue;
        thrown--;
        float z = 1 + part() * 13;
        *s = (Splash){1, {0, 0, 0}, {part() * 0.1f - 0.05f, 0.05f + part() * 0.05f, part() * 0.1f - 0.05f}, chance(16), z < 3 ? 0.8f : z > 9 ? 0.4f : 0.8f - (z - 3) / 15};
        before_camera(s->at, part() * 14 - 7, z);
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

static float p_air(void) {
    if (camera_obj == 0) return 1;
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
    for (int i = 0; i < 1500; i++) { if (air.souls) souls(); if (air.hails && i < 100 && camera_obj) hail(); }        /* as if it had been so for a while */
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
void stage_draw(void) {
    if (camera_obj == 0 || air.proc == 0 || air.proc->hdr.instance != air.life) return;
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
enum { TUNE, TUNE_FINISH, TUNE_END, SURROUNDINGS };
static void* bank;
static unsigned int play(int id, float volume) {
    enum { MUSIC, AROUND };
    int which = id < SURROUNDINGS ? MUSIC : AROUND;
    if (bank == 0) return 0;
    sound_of_setting(which, volume);
    return mslBankPlayVolPanPitch(bank, id, 0, 0x40, volume * game_settings.volume[which], 0, 1, 0);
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

/* ---- the three stages ---- */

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
static MkObj* ghost(const char* name, float x, float y, float z, float turn) {
    MkObj* o = load_arena_model(name, 0x3038);
    if (o == 0) return 0;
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

static const struct { const char *file, *art, *name; void (*start)(void); } stages[STAGES] = {
    {"da_cruins.ssf", "DA_CRUINS", "HOUSE OF PEKARA", cruins},
    {"da_canvastraining.ssf", "DA_CANVASTRAINING", "WU SHI ACADEMY", canvastraining},
    {"da_shangentrance.ssf", "DA_SHANGENTRANCE", "PALACE GROUNDS", shangentrance}};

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
        if (pixels[i] == 0) { w[i] = h[i] = 8; pixels[i] = calloc(64, 4); for (int k = 0; k < 64; k++) pixels[i][k * 4 + 3] = 255; }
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
    return 0;
}

/* The ground is drawn first, so the fighters' shadows can go on it: whatever has a triangle right under the middle. */
static RpAtomic* first_ground(RpAtomic* a, void* unused) {
    const NativeMesh* m = native_mesh(a->geometry);
    const RwMatrix* at = RwFrameGetLTM(a->object.parent);
    MkSobj* s = MK_ATOMIC_PLUGIN(a)->sobj;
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
    extern int objects_update_themselves, exec_tick_ctr;
    memset(&air, 0, sizeof air); bank = 0;
    if (!objects_update_themselves) return;     /* only looked at */
    for (int i = 0; art && i < STAGES; i++) if (!strcmp(stages[i].art, art)) {
        static struct { void (*callback)(void*); int status; void* result; } response;
        char file[40];
        dice = dice * 31 + exec_tick_ctr;
        snprintf(file, sizeof file, "%.*s.msb", (int)strlen(stages[i].file) - 4, stages[i].file);
        response.callback = 0;
        mslBankLoadAsync(0, 0, file, &response); bank = response.status ? 0 : response.result;
        g_game_info.section->secondary_music_id = -1;
        stages[i].start();
        obj_create_sobjs(place());
        RpClumpForAllAtomics(place()->clumps[0], first_ground, 0);
    }
}
