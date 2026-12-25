/* Motor Kombat, the kart racing of Mortal Kombat: Armageddon, as a mode of its own. The race is worked out in src/motor.c; here it gets its
   track, karts and drivers from that game's files (tools/armageddon.py), the players' controllers, and a place on the screen. */
#include "runtime/outlive.h"
#include "game/controller.h"
#include "game/controller_types.h"
#include "game/game_info.h"
#include "game/menu.h"
#include "game/plyrprofile.h"
#include "game/pselect.h"
#include "math/mk_math.h"
#include "platform/main_jump.h"
#include "rw/rphanim.h"
#include "rw/rpskin.h"
#include "rw/rpworld_types.h"
#include "rw/rwcamera_internal.h"
#include "runtime/anim_pdata.h"
#include "runtime/cam.h"
#include "runtime/image.h"
#include "runtime/light.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/section.h"
#include "assets.h"
#include "files.h"
#include "minihud.h"
#include "motorown.h"
#include "motorgame.h"
#include "input.h"
#include "motormenu.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern char* getenv(const char*);
extern int atoi(const char*);
extern void set_process_as_scriptable(MkProc* p), push_game_state(int state), set_root_and_obj_movement_weights(AnimPdata* a, float root, float object), turn_controllers_off(void);
extern AnimPdata* animate_obj(MkObj* object, AnimScript* script, const int* bones, MkFlippedBoneMap* flipped, void* ground, float rate, int active);
extern int screen_width;
extern MkObj *camera_obj, *arena_model_from(unsigned char* file, const char* name, int type, int fighters_lamps);
extern void arena_pose(MkObj* object, const RwMatrix* bones), *arena_block(const char* name, int* size);
extern RpHAnimHierarchy* arena_skeleton(MkObj* object, RpSkin** skin);
extern int arena_load(const char* path, SceneLights* lights);
extern const MkFileEntry gameart_file_table[];
extern RwCamera* Camera;

extern void preload_screen_data(const char* name, int slot), fade_from_black(int frames, int flag), fade_to_black(int frames, int flag);
extern void motordriver_load(AnimScript** clips, const void* paces, const void* moves), motordriver_kart(int i, MkObj* figure, AnimPdata* a), motordriver_step(const MotorWorld* w, const Race* r);
extern V3 motordriver_stands(const MotorWorld* w, const Race* r, int i);
extern void save_both_profiles(int mode), award_koins_to_player(int player, int amount, int kind), motorsound_load(const char* track), motorsound_step(const MotorWorld* w, const Race* r), motorsound_tune(int which), snd_stop_all(void), setup_sound_banks(int mode), wait_for_sound_banks_to_load(void);
extern int motorwreck_black(const Kart* k), motorwreck_flies(int kart);
extern void motorwreck_load(const MotorWorld* w, const Race* r, AnimScript** clips), motorwreck_kart(int i, MkObj* car, const RwMatrix* car_pose, MkObj* driver, AnimPdata* his, const int* his_bones), motorwreck_step(const MotorWorld* w, const Race* r);
extern void motorscene_load(const MotorWorld* w, const Race* r), motorscene_step(const MotorWorld* w, const Race* r), motorscene_strips(MkObj* o);
extern void motorthings_load(unsigned char* file, const MotorWorld* w, const Race* r), motorthings_step(const MotorWorld* w, const Race* r);
extern void motorfx_snows(MkObj* eye), motorfx_weather(V3 eye, int roofed);
extern void motorfx_kart(int i, const MotorKind* kind, int which, MkObj* car, const V3 wheels[2]), motorfx_step(const MotorWorld* w, const Race* r), motorfx_show(int i, const MotorWorld* w, const Race* r, const MotorKind* kind, const RwMatrix* shell);

enum { TRACK_PARTS = 0x7301, CAR = 0x7310, DRIVER = 0x7320, BONES = 24, SHADOW = 0x7330 };
static const char* const names[10] = {"BARAKA", "BORAICHO", "CAGE", "CYRAX", "JAX", "KITANA", "MILEENA", "RAIDEN", "SCORPION", "SUBZERO"};

typedef struct Drawn { MkObj *driver, *car, *shadow; int bones, parent[BONES], tag[BONES]; V3 rest[BONES]; RwMatrix bone[BONES]; AnimPdata* clip; int icy; } Drawn;
static struct {
    int on, over, shared;       /* shared: every player has a part of the screen, once the flight over the track is done */
    unsigned char* file;
    MotorTrack track; MotorRules rules; MotorWorld world; Race race;
    V3 grid[MOTOR_KARTS]; float faces[MOTOR_KARTS];
    Drawn kart[MOTOR_KARTS];
    AnimScript* clip[64];
    PlyrInfo* plyr[MOTOR_VIEWS];        /* the first two, as the game knows them */
    GcPadSlot* pad[MOTOR_VIEWS]; int seat[MOTOR_VIEWS], paused_by;
} g;

int motor_there(void) {
    static OUTLIVES int there = -1;
    if (there < 0) { FILE *a = fopen("data/motor.ssf", "rb"), *b = fopen("data/motor_volcano.ssf", "rb"); there = a && b; if (a) fclose(a); if (b) fclose(b); }
    return there;
}
int motor_on(void) { return g.on; }
/* Whose presses the pause menu gets besides player one's, a bit for each: it is his, or player two's, and fight.c passes on to it what the third or the
   fourth press who asked for it; and what anybody presses when he has no controller left. */
int motor_paused_by(void) { return !g.on || !fight_paused() ? 0 : input_gone(0) ? 14 : g.plyr[g.paused_by] ? 0 : 1 << g.seat[g.paused_by]; }

static const char* const TRACKS[] = {"linkuei", "volcano", "jungle", "desert", "motortown"};
GcPadSlot* fight_pad(int which);          /* fight.c */
static OUTLIVES int unsaved;        /* koins that are not in the saved profiles yet */
static OUTLIVES int chosen, picks[MOTOR_VIEWS] = {8, -1, -1, -1}, next_driver, track;
int motor_track(int which) { if (which >= 0) track = which; return track; }
void motor_picks(int seat, int which) { picks[seat] = which; }
int motor_pick(int seat) { return picks[seat]; }
static const char* track_file(void) {
    static char name[64]; if (getenv("MKD_TRACK")) for (int i = 0; i < 5; i++) if (!strcmp(getenv("MKD_TRACK"), TRACKS[i])) track = i;
    snprintf(name, sizeof name, "data/motor_%s.ssf", TRACKS[track]); return name;
}
void motor_begin(void) { chosen = 1; }
MainProcEntryFn motor_instead(MainProcEntryFn next) {
    extern float p_attract_mode(void);
    if (!chosen) return next;
    if (unsaved && next != p_motor_mode) { unsaved = 0; save_both_profiles(2); }
    if (next == p_motor_select && getenv("MKD_MOTOR_RACE")) return p_motor_mode;       /* for tests: at once */
    if (next == (MainProcEntryFn)p_pselect) return p_motor_select;         /* the pause menu's PLAYER SELECT */
    if (next == (MainProcEntryFn)p_main_menu || next == p_attract_mode) { chosen = 0; for (int i = 1; i < MOTOR_VIEWS; i++) picks[i] = -1; }
    return next;
}

static void rest(void) { _mkproc_sleep_ticks = 1; aproc->vtbl->sleep(); }

/* ---- the track, from the blocks of its file ---- */
static int read_track(MotorTrack* t) {
    const uint32_t *about = arena_block("MOTOR_TRACK", 0), *faces = arena_block("KARTBIN_COL", 0), *gates = arena_block("KNAV", 0), *rooms = arena_block("KARTBIN_ROOM", 0);
    if (!about || !faces || !gates || !rooms) return 0;
    memset(t, 0, sizeof *t);
    static const char* const ways[MOTOR_WAYS] = {"KNAV", "KNAV2", "KNAV3"};
    for (int i = 0; i < MOTOR_WAYS; i++) { const uint32_t* way = arena_block(ways[i], 0); if (way) t->way[i] = (const MotorGate*)(way + 4); }
    int bytes = 0; const uint32_t* tells = arena_block("MOTOR_TELLS", &bytes); t->tell = (const MotorTell*)tells; t->tells = tells ? bytes / (int)sizeof *t->tell : 0;
    const int* rails = arena_block("MOTOR_RAILS", 0); t->pickup = arena_block("MOTOR_PICKUPS", &bytes); t->pickups = t->pickup ? bytes / (int)sizeof *t->pickup : 0;
    t->lava = arena_block("MOTOR_LAVA", 0); t->spot = arena_block("MOTOR_SPOTS", &bytes); t->spots = t->spot ? bytes / (int)sizeof *t->spot : 0;
    const float* leaps = arena_block("MOTOR_LEAPS", &bytes); if (leaps) { t->hurry = leaps[0]; t->leap = (const MotorLeap*)(leaps + 1); t->leaps = (bytes - 4) / (int)sizeof *t->leap; }
    t->own = arena_block("MOTOR_OWN", 0); t->view[0] = arena_block("MOTOR_VIEWS_0", 0); t->view[1] = arena_block("MOTOR_VIEWS_1", 0);
    for (int i = 0; i < MOTOR_POSTS; i++) { char n[24]; snprintf(n, sizeof n, "MOTOR_POSTS_%d", i); t->post[i] = arena_block(n, &bytes); t->posts[i] = t->post[i] ? bytes / (int)sizeof **t->post : 0; }
    if (rails) { t->rails = rails[0]; t->rail = (const MotorRail*)(rails + 1); t->rail_at = (const V3*)(t->rail + t->rails); }
    t->id = about[0]; t->laps = about[1]; t->dangers = about[2]; memcpy(t->fall, about + 3, sizeof t->fall); t->danger = (const MotorDanger*)(about + 15);
    t->gates = gates[0]; t->gate = (const MotorGate*)(gates + 4);
    t->parts = rooms[0]; rooms++;
    if (t->parts > MOTOR_PARTS) return 0;
    for (int i = 0; i < t->parts; i++, rooms += 10) memcpy(&t->bounds[i], rooms + 1, sizeof t->bounds[i]);
    int places = *rooms++, on_grid = 0;
    for (int i = 0; i < places; i++, rooms += 8) {      /* a number, where, how far, which way */
        const float* f = (const float*)rooms;
        if (rooms[0] == 2000) { memcpy(&t->line.n, f + 5, 12); t->line.d = f[1] * f[5] + f[2] * f[6] + f[3] * f[7]; }
        else if (rooms[0] > 1000 && rooms[0] <= 1000 + MOTOR_KARTS) { int n = (int)rooms[0] - 1001; memcpy(&g.grid[n], f + 1, 12); g.faces[n] = atan2f(f[5], f[7]); on_grid++; }
    }
    const uint32_t* at = faces + 1;
    for (uint32_t i = 0; i < faces[0]; i++) {
        int n = at[0], id = at[1], roads = at[2] == 3, d = id & 0xFFF, part = d / 10 - 1, digit = d % 10;
        const unsigned char* from = (const unsigned char*)(at + 3);
        size_t each = roads ? 0x50 : 0x60;
        MotorFace* all = game_alloc((n + 1) * sizeof *all);
        memset(all, 0, (n + 1) * sizeof *all);
        for (int k = 0; k < n; k++) memcpy(&all[k], from + k * each, each);
        MotorFaces here = {all, n};
        if (d == 0x258 || d == 0x259) t->specials[d - 0x258 + 0x33] = here;
        else if (id & 0x2000 && d >= 0x1F4 && d <= 0x226) t->specials[d - 0x1F4] = here;
        else if (part >= 0 && part < MOTOR_PARTS && id & 0x2000 && digit >= 1 && digit <= 5) t->roads[part][digit - 1] = here;
        else if (part >= 0 && part < MOTOR_PARTS && !(id & 0x2000) && digit >= 6) t->walls[part][digit - 6] = here;
        else if (!(id & 0x2000) && t->pits < MOTOR_PITS) t->pit[t->pits++] = here;
        at = (const uint32_t*)(from + n * each);
    }
    for (int i = 0; i < t->pickups; i++) {      /* those lie on the ground */
        MotorPickup* p = (MotorPickup*)&t->pickup[i]; int part = motor_part(t, p->at, -1); if (p->keeps_height || part < 0) continue;
        Ground on = motor_ground(t, 0, part, part, 0, 0, p->at); if (on.face) p->at.y += on.face->plane.n.y * reach_to(on.face, p->at);
    }
    if (getenv("MKD_MOTOR")) printf("motor: %d parts, %d gates, %d dangers, %d laps, line %g %g %g %g, grid %g %g %g facing %g, %d pits\n", t->parts, t->gates, t->dangers, t->laps, t->line.n.x, t->line.n.y, t->line.n.z, t->line.d, g.grid[0].x, g.grid[0].y, g.grid[0].z, g.faces[0], t->pits);
    if (getenv("MKD_MOTOR_COLUMNS")) { V3 at; if (sscanf(getenv("MKD_MOTOR_COLUMNS"), "%f,%f,%f", &at.x, &at.y, &at.z) == 3) for (int i = 0; i < t->spots; i++) ((MotorSpot*)t->spot)[i].at = at; }       /* for tests: all of the lava rises there */
    return on_grid == MOTOR_KARTS;
}

static const void* block(const char* name) {
    unsigned char* keep = asset_file; asset_file = g.file;
    const void* found = find_member(name, 0, 0, 0, 0);
    asset_file = keep;
    return found;
}
static int read_world(void) {
    size_t size;
    if ((g.file = read_file("data/motor.ssf", &size)) == 0) return 0;
    const MotorRules* rules = block("RULES");
    g.world.rev_up = block("REV_UP"); g.world.rev_down = block("REV_DOWN"); g.world.camera = block("CAMERAS"); g.world.weapons = block("WEAPONS"); g.world.leap = block("LEAP");
    const void* tumbles = block("TUMBLES"); if (!g.world.weapons || !g.world.leap || !tumbles) return 0;
    motor_tumbles(&g.world, tumbles);
    if (!rules || !block("KINDS") || !block("DRIVERS") || !g.world.rev_up || !g.world.rev_down || !g.world.camera) return 0;
    g.rules = *rules; g.rules.flags = 0x10001;      /* the program sets these as a race begins */
    g.world.rules = &g.rules; g.world.track = &g.track;
    unsigned char* keep = asset_file; Member* m; unsigned int bytes, n;
    asset_file = g.file;
    unsigned char* clips = asset_section(1, &bytes, &m, &n);
    if (clips) load_scripts(clips, m, n, "KART_ANI", g.clip, 64);
    asset_file = keep;
    return clips != 0;
}

/* ---- a kart on the screen ---- */
enum { WHEEL_FL = 5, WHEEL_FR = 7, WHEEL_BL = 2, WHEEL_BR = 3, SHELL = 8, WATCHES = 9 };      /* the original's numbers of the bones */

static const int figure_bones[] = {0x1000, 0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1006, 0x1007, 0x1008, 0x100C, 0x100E, 0x100F, 0x1010, 0x1011, 0x1014, 0x1015, 0};
static void build_kart(int i, int kind) {
    Drawn* d = &g.kart[i]; char name[40];
    snprintf(name, sizeof name, "KART_KAR_%s_BIG", names[kind]); d->car = arena_model_from(g.file, name, CAR + i, 1);
    snprintf(name, sizeof name, "KART_DRV_%s_BIG", names[kind]); d->driver = arena_model_from(g.file, name, DRIVER + i, 1);
    snprintf(name, sizeof name, "KART_SHADOW_%s", names[kind]); d->shadow = arena_model_from(g.file, name, SHADOW + i, 0);
    if (d->shadow) {        /* where the ground is a grate it is drawn after the shadow, and must not be held off by it */
        obj_create_sobjs(d->shadow); for (int id = 0; id < 4; id++) { MkSobj* flat = obj_find_sobj_by_id(d->shadow, id); if (flat) sobj_no_zwrite(flat); }
    }
    if (d->driver) {
        obj_create_sobjs(d->driver);
        MkSobj* other = obj_find_sobj_by_id(d->driver, 1); if (other) hide_sobj(other);
        d->clip = animate_obj(d->driver, g.clip[0], figure_bones, 0, 0, 0.5f, 0);
        motordriver_kart(i, d->driver, d->clip);
        d->driver->light_flags = 0x1004;
    }
    if (d->car) {
        RpSkin* skin = 0; RpHAnimHierarchy* h = arena_skeleton(d->car, &skin); int above[BONES], depth = 0, up = -1;
        d->car->light_flags = 0x1004;
        if (h == 0 || skin == 0) return;
        d->bones = h->numNodes < BONES ? h->numNodes : BONES;
        for (int b = 0; b < d->bones; b++) {
            const RwMatrix* m = &skin->skinToBoneMatrices[b]; int flags = h->pNodeInfo[b].flags;
            d->parent[b] = up; d->tag[b] = h->pNodeInfo[b].nodeID; const RwV3d *t = &m->pos, *x = &m->right, *y = &m->up, *z = &m->at;
            d->rest[b] = (V3){-(t->x * x->x + t->y * x->y + t->z * x->z), -(t->x * y->x + t->y * y->y + t->z * y->z), -(t->x * z->x + t->y * z->y + t->z * z->z)};
            if (flags & 2) above[depth++] = up;
            up = flags & 1 ? depth ? above[--depth] : -1 : b;
            if (getenv("MKD_MOTOR")) printf("motor: bone %d id %x below %d at %.3f %.3f %.3f flags %d turned %.2f %.2f %.2f\n", b, d->tag[b], d->parent[b], d->rest[b].x, d->rest[b].y, d->rest[b].z, flags, m->right.x, m->up.y, m->at.z);
        }
        arena_pose(d->car, d->bone);
        V3 rear[2] = {{0}}; int left = kind == 7 ? 1 : WHEEL_BL;      /* Raiden's has another */
        for (int b = 0; b < d->bones; b++) { int n = (d->tag[b] & 0xFFF) - 1; if (n == left) rear[0] = d->rest[b]; else if (n == WHEEL_BR) rear[1] = d->rest[b]; }
        motorfx_kart(i, g.world.kinds[i], kind, d->car, rear);
        if (getenv("MKD_MOTOR")) printf("motor: %s rear wheels %.3f %.3f %.3f  %.3f %.3f %.3f\n", names[kind], rear[0].x, rear[0].y, rear[0].z, rear[1].x, rear[1].y, rear[1].z);
    }
}

static void stand(MkObj* o, const MotorBody* b) {
    if (o == 0) return;
    memcpy(&o->pos.value, &b->pos, 12); memcpy(&o->ang, &b->ang, 12);
    if (b->size.x > 0) obj_set_scale(o, (Vec*)&b->size);
    o->flags.transform_dirty = 1; o->flags.bit08_7 = 1;
    update_mkobj(o);
}

/* The original turns these bones by hand too. The shell and what is steered on it are placed in the car's own space, the wheels hang on their axles. */
extern RwTexture* motorhud_picture(const char* name);
/* Whoever is frozen is all ice, car and driver, under two lamps of its own. */
extern RpAtomic *swap_specular_texture_atomic_callback(RpAtomic* a, void* picture), *restore_specular_texture_atomic_callback(RpAtomic* a, void* data);
extern MkPtr* freeze_light_list; extern int ice_is_added;
static void ice_lamps(void) {
    ice_is_added = 1;
    struct LightDefDirectional lamp = { {3, 0, 0x20, {1, 1, 1, 1}}, {0, 0, 0} };
    load_light(&lamp.def, &freeze_light_list, 0); MkObj* o = load_light(&lamp.def, &freeze_light_list, 0); if (o) o->ang.y += 3.1415927f;
}
static void freeze(Drawn* d, int on) {
    if (on == d->icy) return;
    RwTexture* ice = on ? motorhud_picture("FROZEN") : 0; if (on && !ice) return;
    MkObj* both[2] = { d->car, d->driver };
    for (int i = 0; i < 2; i++) if (both[i]) {
        both[i]->flags.special_texture = on; both[i]->light_flags = on ? 0x20 : 0x1004;
        RpClumpForAllAtomics(both[i]->clumps[0], on ? swap_specular_texture_atomic_callback : restore_specular_texture_atomic_callback, on ? ice : 0);
    }
    d->icy = on;
}

static void show_kart(int i) {
    freeze(&g.kart[i], g.race.kart[i].spin_b);
    Drawn* d = &g.kart[i]; const Kart* k = &g.race.kart[i]; const MotorKind* kind = g.world.kinds[i];
    MotorBody him = motorwreck_flies(i) ? k->car : k->driver; if (!motorwreck_flies(i)) { V3 up = motordriver_stands(&g.world, &g.race, i); him.pos.x += up.x; him.pos.y += up.y; him.pos.z += up.z; }
    stand(d->driver, &him); stand(d->car, &k->car);
    int hidden = k->hidden || motorwreck_black(k); if (d->driver) { if (hidden) hide_obj(d->driver); else unhide_obj(d->driver); } if (d->car) { if (hidden) hide_obj(d->car); else unhide_obj(d->car); }       /* it blinks */
    if (d->shadow) {
        MotorBody b; memset(&b, 0, sizeof b); b.pos = k->shadow_pos; b.ang = k->shadow_ang;
        obj_set_scale(d->shadow, (Vec*)&k->shadow_size);
        stand(d->shadow, &b);
    }
    int shell = -1;
    for (int b = 0; b < d->bones; b++) {
        RwMatrix own; Vec a = {0, 0, 0}; int up = d->parent[b], which = (d->tag[b] & 0xFFF) - 1; V3 from = {0, 0, 0}, to = d->rest[b];
        memset(&own, 0, sizeof own);
        if (which == SHELL || which == WATCHES) {
            up = -1; to.y += k->shake_y + k->body_up; a.x = k->rock; a.z = k->roll;
            if (which == SHELL) YXZ_angles_to_MKMATRIX(&a, &own);
            else { a.x += kind->uD0 * 0.017453292f; a.y = kind->flags & 4 ? k->head : -k->wheels_steer; ZYX_angles_to_MKMATRIX(&a, &own); }
        } else {
            if (up >= 0) from = d->rest[up];
            if (which == WHEEL_FL || which == WHEEL_FR) { a.x = k->wheel * kind->front_wheel; a.y = -k->wheels_steer; } else if (which == WHEEL_BL || which == WHEEL_BR) a.x = k->wheel;
            if (k->sways && (which == WHEEL_FL || which == WHEEL_FR || which == WHEEL_BL || which == WHEEL_BR)) { a.z = which == WHEEL_FL || which == WHEEL_BL ? -0.15f : 0.15f; XYZ_angles_to_MKMATRIX(&a, &own); } else YXZ_angles_to_MKMATRIX(&a, &own);
        }
        own.pos.x = to.x - from.x; own.pos.y = to.y - from.y; own.pos.z = to.z - from.z;
        if (up < 0) d->bone[b] = own; else RwMatrixMultiply(&d->bone[b], &own, &d->bone[up]);
        if (which == SHELL) shell = b;
    }
    motorfx_show(i, &g.world, &g.race, kind, shell < 0 ? 0 : &d->bone[shell]);
}

/* How players share the screen: two one above the other, as in the original. It never lets more in, but its data has places for three, the first
   above and two below, and for four, and those are used here. */
static const float shares[SHARES][SHARES][4] = {{{0, 0, 1, 1}}, {{0, 0, 1, 0.5f}, {0, 0.5f, 1, 0.5f}}, {{0, 0, 1, 0.5f}, {0, 0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f, 0.5f}},
    {{0, 0, 0.5f, 0.5f}, {0.5f, 0, 0.5f, 0.5f}, {0, 0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f, 0.5f}}};
const float* motor_place_of(int view) { return shares[g.race.views - 1][view]; }
int motor_shares(void) { return g.on && g.shared ? g.race.views : 0; }
void motor_look_from(int view) {
    const MotorEye* e = &g.race.eye[view]; const float* part = motor_place_of(view);
    if (camera_obj == 0) return;
    memcpy(&camera_obj->pos.value, &e->pos, 12); memcpy(&camera_obj->ang, &e->ang, 12);
    camera_obj->flags.transform_dirty = 1; camera_obj->flags.bit08_7 = 1; update_mkobj(camera_obj);
    CameraSize(Camera, 0, 10.35f / e->far, 640 * part[2] / (448 * part[3]));        /* the console made a picture of so many dots, and the television made it 4:3 */
}
int motor_sees(int view, const float at[3], float* x, float* y) {
    const float* part = motor_place_of(view); float eye[4][4], window[2], d[3];
    motor_look_from(view); fight_look(); fight_camera(eye, window); motor_look_from(0); fight_look();
    float shape = (float)screen_width / 480 * part[2] / part[3], to[3] = {at[0] - eye[3][0], at[1] - eye[3][1], at[2] - eye[3][2]};
    for (int i = 0; i < 3; i++) d[i] = eye[i][0] * to[0] + eye[i][1] * to[1] + eye[i][2] * to[2];
    if (d[2] <= 0) return 0;
    float px = 0.5f - d[0] / (d[2] * window[1] * shape) / 2, py = 0.5f + d[1] / (d[2] * window[1]) / 2;
    if (px < 0 || px > 1 || py < 0 || py > 1) return 0;
    *x = part[0] + px * part[2]; *y = 1 - part[1] - part[3] + py * part[3]; return 1;
}
static void show_eye(void) { motor_look_from(0); if (camera_obj) motorfx_weather(g.race.eye[0].pos, g.race.kart[0].part_next >= 5 && g.race.kart[0].part_next < 9); }
/* The camera's flight over the track before the race; any button ends it. The karts wait. */
static int fly_to(int i) {      /* -> whether the flight goes that far */
    const int32_t* all = arena_block("MOTOR_FLIGHT", 0); const float* to = (const float*)(all + 1) + 8 * i;
    if (!all || !camera_obj || i >= all[0]) return 0;
    float x = to[3] - to[0], y = to[4] - to[1], z = to[5] - to[2]; V3 ang = {-atan2f(y, sqrtf(x * x + z * z)), atan2f(x, z), to[6]};
    memcpy(&camera_obj->pos.value, to, 12); memcpy(&camera_obj->ang, &ang, 12);
    camera_obj->flags.transform_dirty = 1; camera_obj->flags.bit08_7 = 1; update_mkobj(camera_obj); motorfx_weather((V3){ to[0], to[1], to[2] }, 0);
    CameraSize(Camera, 0, 10.35f / to[7], 640 / 448.0f);
    return 1;
}
static void fly(void) {
    for (int i = 0; fly_to(i); i++) {
        rest();
        Race* r = &g.race; memset(r->pad, 0, sizeof r->pad); r->said_count = 0; MotorEye kept[MOTOR_VIEWS]; memcpy(kept, r->eye, sizeof kept);
        motor_step(&g.world, r); memcpy(r->eye, kept, sizeof kept);       /* what lies there turns, and the lava rises; the players' cameras have yet to come near */
        motordriver_step(&g.world, r); motorthings_step(&g.world, r); motorscene_step(&g.world, r); motorfx_step(&g.world, r);
        if (i > 2) for (int p = 0; p < MOTOR_VIEWS; p++) if (g.plyr[p] ? hud_pressed(g.plyr[p]) : g.pad[p] ? g.pad[p]->edge : 0) return;
    }
}
static float p_eye(void) { for (;;) rest(); return -1; }

/* ---- the controllers: R2 and L2 are the pedals, as in the original ---- */
static uint32_t holds(const GcPadSlot* pad) {
    const SwitchMapEntry* map = pad->switch_map; uint32_t does = 0;
    if (map == 0) return pad->buttons;
    for (int i = 0; i < 16; i++) if (map[i].mask & pad->buttons) does |= default_switch_map[i].mask;
    return does;
}
static MotorPad read_pad(const GcPadSlot* pad) {
    enum { STILL = 48 };        /* so far the stick may be off its middle */
    static const struct { uint32_t button, does; } all[] = {{PAD_BLOCK, PAD_GAS}, {PAD_UP, PAD_GAS}, {PAD_ITEM, PAD_BRAKE}, {PAD_DOWN, PAD_BRAKE}, {PAD_STYLE, PAD_SLIDE}, {PAD_1, PAD_RAM_LEFT}, {PAD_4, PAD_RAM_RIGHT},
        {PAD_2, PAD_LOOK_BACK}, {PAD_3, PAD_FIRE}, {PAD_THROW, PAD_FIRE}};
    MotorPad to = {0, 0}; uint32_t held = holds(pad); int x = pad->stick_axis_3 - 0x7F;
    if (pad->stick_pack == 0) x = 0;
    if (x > -STILL && x < STILL) x = 0;
    to.steer = x < 0 ? x / 127.0f : x / 128.0f;
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (held & all[i].button) to.held |= all[i].does;
    return to;
}

/* For tests: MKD_MOTOR_DRIVE=1 follows the track's gates. */
static MotorPad drives_itself(const Kart* k) {
    int next = k->gate < 0 ? 0 : (k->gate + 1) % g.track.gates; const MotorGate* to = &g.track.gate[next];
    float x = to->at.x - k->body.pos.x, z = to->at.z - k->body.pos.z, off = atan2f(x, z) - k->heading;
    while (off > 3.14159f) off -= 6.28318f;
    while (off < -3.14159f) off += 6.28318f;
    return (MotorPad){fmaxf(-1, fminf(1, -off * 2.5f)), PAD_GAS | (fabsf(off) > 0.5f ? PAD_SLIDE : 0)};
}

/* For tests: MKD_MOTOR_HURT=60:0:26,200:3:14 has a kart hit by a weapon, as if by the next kart. */
extern void motor_struck(const MotorWorld* w, Race* r, Kart* k, int number);
/* For tests: MKD_MOTOR_FIRE=60:0:25,200:3:14 fires a kart's own weapon, or any other by its number, at that moment. */
static void fires_itself(Race* r) {
    const char* all = getenv("MKD_MOTOR_FIRE"); int when, who, what, n;
    for (; all && sscanf(all, "%d:%d:%d%n", &when, &who, &what, &n) == 3; all += n + (all[n] == ',')) if (when == (int)r->tick && who < r->count) motor_fire(&g.world, r, &r->kart[who], what);
    V3 to; all = getenv("MKD_MOTOR_BACK");         /* 600:-440,-4,-262 puts the first one back on the track near there, as after a fall */
    if (all && sscanf(all, "%d:%f,%f,%f", &when, &to.x, &to.y, &to.z) == 4 && when == (int)r->tick) { r->kart[0].safe = to; r->kart[0].safe_face = 0; motor_again(&g.world, r, &r->kart[0]); }
    all = getenv("MKD_MOTOR_HURT");
    for (; all && sscanf(all, "%d:%d:%d%n", &when, &who, &what, &n) == 3; all += n + (all[n] == ',')) if (when == (int)r->tick && who < r->count) motor_struck(&g.world, r, &r->kart[who], what);
}

/* The koins that a player has just taken go to his profile at once, and are saved when the race is left. Only the first two players have profiles. */
static void pay(const Race* r) {
    for (int i = 0; i < r->said_count; i++) {
        const MotorSaid* m = &r->said[i]; if (m->what != SAY_PICK || m->other != PICK_KOIN || m->kart >= r->views) continue;
        int seat = g.seat[m->kart], koins = (int)m->how; if (seat > 1) continue;
        award_koins_to_player(seat, koins / KOIN_KINDS, koins % KOIN_KINDS); unsaved = 1;
        if (getenv("MKD_KOINS")) printf("koins %u: seat %d takes %d of kind %d, has %u\n", r->tick, seat, koins / KOIN_KINDS, koins % KOIN_KINDS, (seat ? p2_profile : p1_profile).common.koins[koins % KOIN_KINDS]);
    }
}

static uint32_t the_dice(void) { return getenv("MKD_SEED") ? (uint32_t)atoi(getenv("MKD_SEED")) : (uint32_t)time(0) * 2654435761u; }
static float p_buttons(void) {      /* goes on while everything else stands still */
    if (hud_paused()) return 1;
    for (int i = 0; i < MOTOR_VIEWS; i++) if ((g.plyr[i] ? hud_pressed(g.plyr[i]) : g.pad[i] ? g.pad[i]->edge : 0) & PAD_START) { g.paused_by = i; native_pause_menu(g.plyr[g.plyr[i] ? i : 0]); break; }
    return 1;
}

/* The first picture comes before the race's first step, which gives the eyes their places: they go there for it, and the race knows nothing of that. */
static void before_start(Race* r) {
    MotorEye kept[MOTOR_VIEWS]; memcpy(kept, r->eye, sizeof kept);
    for (int i = 0; i < r->views; i++) motor_look(&g.world, r, &r->eye[i]);
    show_eye(); rest(); memcpy(r->eye, kept, sizeof kept);
}

float p_motor_mode(void) {
    PlyrInfo* players = g_game_info.players;
    turn_controllers_off();
    memset(&g, 0, sizeof g);
    set_section_memory_scheme(0);
    push_game_state(0x11);
    turn_camera_on();
    load_ssf(gameart_file_table);
    load_art_section_language(0x10005, &sec_fightingart);
    hud_load();
    set_process_as_scriptable(aproc);
    set_game_switch_maps();
    preload_screen_data(get_pause_menu_name(), get_pause_menu_ssh());
    if (!arena_load(track_file(), stage_lights()) || !read_track(&g.track) || !read_world()) { chosen = 0; gamelogic_jump(6, p_main_menu); return -1; }
    static const char* const more[] = {"ROAD", "DANGERSTRIPS", "LAVA"};
    for (int i = 0; i < 3; i++) { MkObj* o = load_arena_model(more[i], TRACK_PARTS + i); if (o) o->light_flags = g_game_info.bgnd_obj->light_flags; if (i == 1) motorscene_strips(o); }

    Race* r = &g.race;
    const MotorKind* kinds = block("KINDS");
    motorfx_load(); motordriver_load(g.clip, block("DRIVERS"), block("DRIVER_FIRES"));
    xfer_camera(p_eye, 1); fly_to(0);       /* the picture is seen from here on, while the sounds are read */
    snd_stop_all(); setup_sound_banks(2); wait_for_sound_banks_to_load();       /* the pause menu's sounds */
    motorsound_load(TRACKS[track]);
    int alone = getenv("MKD_MOTOR_ALONE") != 0, taken = 0;       /* for tests: nobody else on the track */
    int who[MOTOR_KARTS], views = 0;
    for (int i = 0; i < MOTOR_VIEWS; i++) if (picks[i] >= 0) { g.seat[views] = i; g.plyr[views] = i < 2 ? &players[i] : 0; g.pad[views] = fight_pad(i); who[views++] = picks[i]; }
    static const int some[MOTOR_VIEWS] = {8, 1, 5, 9};
    if (getenv("MKD_MOTOR_VIEWS")) for (; views < atoi(getenv("MKD_MOTOR_VIEWS")) && views < MOTOR_VIEWS; views++) who[views] = some[views];        /* for tests */
    if (views == 0) { g.plyr[views] = &players[0]; g.pad[views] = &g_game_info.pads[0]; who[views++] = 8; }
    if (getenv("MKD_KART")) who[0] = atoi(getenv("MKD_KART")) % 10;
    r->count = alone ? 1 : MOTOR_KARTS; r->views = views; r->wide = screen_width > 740; r->laps = g.track.laps && getenv("MKD_LAPS") ? atoi(getenv("MKD_LAPS")) : g.track.laps; r->reach = 1.2f; r->level = 2; r->seed = the_dice();
    for (int i = 0; i < 10; i++) if (kinds[i].top > r->mean_top) r->mean_top = kinds[i].top;
    for (int i = 0; i < r->views; i++) taken |= 1 << who[i];
    for (int i = r->views; i < r->count; i++) {         /* the others take turns from race to race */
        while (taken >> next_driver & 1) next_driver = (next_driver + 1) % 10;
        who[i] = next_driver; taken |= 1 << next_driver; next_driver = (next_driver + 1) % 10;
    }
    for (int i = 0; i < r->count; i++) {
        g.world.kinds[i] = &kinds[who[i]];
        motor_place(&g.world, r, i, g.grid[i], g.faces[i]);
        r->kart[i].kind = who[i]; r->order[i] = i; r->kart[i].here = i < r->views;
        build_kart(i, who[i]);
    }
    if (getenv("MKD_MOTOR_AT")) {      /* for tests: x,y,z,heading */
        V3 at; float to; if (sscanf(getenv("MKD_MOTOR_AT"), "%f,%f,%f,%f", &at.x, &at.y, &at.z, &to) == 4) { motor_place(&g.world, r, 0, at, to); r->kart[0].kind = who[0]; r->kart[0].here = 1; }
    }
    motor_start(&g.world, r); motorthings_load(g.file, &g.world, r); motorscene_load(&g.world, r); motorwreck_load(&g.world, r, g.clip);
    for (int i = 0; i < r->count; i++) motorwreck_kart(i, g.kart[i].car, g.kart[i].bone, g.kart[i].driver, g.kart[i].clip, figure_bones);
    if (g.track.id == TRACK_LINKUEI && r->views == 1) motorfx_snows(camera_obj);
    for (int i = 0; i < r->count; i++) show_kart(i);
    MkProc* buttons = _create_mkproc_generic_bigstack(0x7101, 0x1F, p_buttons, 0, 0);
    if (buttons) buttons->flags_bits.skip_if_paused = 1;
    g.on = 1;
    fade_from_black(20, 0);
    static const char* const called[10] = {"BARAKA", "BO' RAI CHO", "CAGE", "CYRAX", "JAX", "KITANA", "MILEENA", "RAIDEN", "SCORPION", "SUB-ZERO"};
    const char* shown[MOTOR_KARTS]; for (int i = 0; i < r->count; i++) shown[i] = called[r->kart[i].kind];
    static const char* const numbered[MOTOR_VIEWS] = {"PLAYER 1", "PLAYER 2", "PLAYER 3", "PLAYER 4"};
    for (int i = 0; i < r->views; i++) {
        if (!g.plyr[i]) { shown[i] = numbered[i]; continue; }
        int second = g.plyr[i] == &players[1]; const PlayerProfile* p = second ? &p2_profile : &p1_profile;
        shown[i] = (second ? p2_profile_status : p1_profile_status) == 1 && p->common.name[0] ? p->common.name : numbered[i];
    }
    static const char* const faces[10] = {"HDBAR", "HDBRC", "HDCAG", "HDCYX", "HDJAX", "HDKIT", "HDMIL", "HDRDN", "HDSCR", "HDSUB"};
    const char* heads[MOTOR_KARTS]; for (int i = 0; i < r->count; i++) heads[i] = faces[r->kart[i].kind];
    motorhud_load(g.file); ice_lamps();
    motorsound_tune(0);
    if (!getenv("MKD_MOTOR_AT") && !getenv("MKD_MOTOR_WAIT")) { fly(); motor_near(&g.world, r); }
    g.shared = r->views > 1; before_start(r);
    int wait = getenv("MKD_MOTOR_WAIT") ? atoi(getenv("MKD_MOTOR_WAIT")) : 120;     /* until the countdown */
    for (;;) {
        rest();
        for (int i = 0; i < r->count; i++) r->pad[i] = getenv("MKD_MOTOR_DRIVE") ? drives_itself(&r->kart[i]) : i < r->views && g.pad[i] ? read_pad(g.plyr[i] && g.plyr[i]->pad_index >= 0 ? &g_game_info.pads[g.plyr[i]->pad_index] : g.pad[i]) : (MotorPad){0, 0};
        if (!r->going && --wait == 0 && !motorhud_count(r)) motor_go(&g.world, r);
        int fired = r->said_count = 0; static MotorSaid kept[8]; fires_itself(r); fired = r->said_count < 8 ? r->said_count : 8; memcpy(kept, r->said, sizeof kept);
        motor_step(&g.world, r);
        for (int i = 0; i < fired && r->said_count < (int)(sizeof r->said / sizeof *r->said); i++) r->said[r->said_count++] = kept[i];      /* a test's shots are heard too */
        if (getenv("MKD_SAID")) for (int i = 0; i < r->said_count; i++) if (r->said[i].what >= SAY_WARNS) printf("said %u: kart %d what %d other %d how %g at %.1f %.1f %.1f\n", r->tick, r->said[i].kart, r->said[i].what, r->said[i].other, r->said[i].how, r->kart[r->said[i].kart].body.pos.x, r->kart[r->said[i].kart].body.pos.y, r->kart[r->said[i].kart].body.pos.z);
        pay(r); motorsound_step(&g.world, r); motordriver_step(&g.world, r);
        MotorSays says = motorhud_step(&g.world, r, shown, heads);
        if (says == HUD_GO) motor_go(&g.world, r);
        if (says == HUD_END) break;
        motorwreck_step(&g.world, r); for (int i = 0; i < r->count; i++) show_kart(i);
        motorthings_step(&g.world, r); motorscene_step(&g.world, r); motorfx_step(&g.world, r); show_eye();
        if (getenv("MKD_MOTOR")) for (int i = 0; i < r->said_count; i++) if (r->said[i].what != SAY_SCRAPE && r->said[i].what != SAY_BESIDE) printf("motor %u: %s %d %.2f\n", r->tick, names[r->kart[r->said[i].kart].kind], r->said[i].what, r->said[i].how);
        if (getenv("MKD_MOTOR") && r->tick % 60 == 0) {
            const Kart* k = &r->kart[0];
            printf("motor %u: at %.2f %.2f %.2f heading %.2f speed %.2f gate %d lap %d place %d does %d\n", r->tick, k->body.pos.x, k->body.pos.y, k->body.pos.z, k->heading, k->speed, k->gate, k->lap, k->place, k->does);
        }
    }
    fade_to_black(20, 0);
    for (int i = 0; i < 20; i++) rest();
    snd_stop_all();
    g.on = 0;
    gamelogic_jump(6, p_motor_select);
    return -1;
}
