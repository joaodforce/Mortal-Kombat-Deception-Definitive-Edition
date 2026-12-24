/* Test Your Might, from Deadly Alliance. Its room, objects, pictures, animations and sounds come from that game's disc
   (tools/deadly_alliance.py); the rules, the times and the places are what its program does, on this game's fighters and code. */
#include "runtime/outlive.h"
#include "game/controller.h"
#include "game/controller_types.h"
#include "game/ejb.h"
#include "game/game_info.h"
#include "game/memcard.h"
#include "game/menu.h"
#include "game/plyr.h"
#include "game/plyrprofile.h"
#include "game/pselect.h"
#include "game/settings.h"
#include "platform/main_jump.h"
#include "rw/rpworld_types.h"
#include "rw/rwcamera_internal.h"
#include "runtime/anim_pdata.h"
#include "runtime/anim_transition.h"
#include "runtime/cam.h"
#include "runtime/cam_shake.h"
#include "runtime/fonts.h"
#include "runtime/image.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pdata.h"
#include "runtime/mk_proc.h"
#include "runtime/mtRand2.h"
#include "runtime/plyr_pdata.h"
#include "runtime/section.h"
#include "runtime/sound.h"
#define random game_random      /* the system has one too */
#include "runtime/utils.h"
#undef random
#include "files.h"
#include "might.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

extern char* getenv(const char*);
extern int atoi(const char*);
extern int mode_of_play, screen_width, screen_height, pause_player;
extern void set_process_as_scriptable(MkProc* p), save_both_profiles(int mode), push_game_state(int state), arena_might(SceneLights* lights),
    sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]), sound_of_setting(int which, float share);
extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
extern void mslSoundStop(unsigned int handle), mslSoundSetVol(unsigned int handle, float volume);
extern struct UvScrollControl* material_start_uv_scroll(MkObj* owner, RpMaterial* material, float u1, float v1, float u2, float v2);
extern AnimPdata* animate_obj(MkObj* object, AnimScript* script, const int* bones, MkFlippedBoneMap* flipped, void* ground, float rate, int active);
extern MkObj *camera_obj, *load_model_from_slot(int handle, unsigned int id, int type);
extern int ladder_piece_bones[];
extern AnimPdata* plyr_anim_pdata;
extern MkObj* plyr_obj;
extern float p_animate(void);
extern void set_root_and_obj_movement_weights(AnimPdata* a, float root, float object), turn_controllers_off(void);
extern const MkFileEntry gameart_file_table[];

/* ---- the file, as the disc's own are listed ---- */
static MkFileInfo might_file = {"tymight.ssf", 0, 0}, might_art = {"tymight_art", 0, MK_FILE_TYPE_SECTION}, might_moves = {"tymight_anims", 0, MK_FILE_TYPE_SECTION};
static MkFileEntry might_table[4];
enum { ART = 0x70108, MOVES = 0x70109, PIC = 0x1080000, OID = 0x7100, OID_ITEMS, OID_KOINS, OID_SIGN, OID_TIME, OID_PAUSE };
enum { ROOM = 2, SKY, PEASANT, BAR_FRAME = 13, BAR_FILL, BAR_MARK, SIGN, SUCCESS, FAIL, CHIPS, SPLINTERS, ITEM_BAR = 22, ICONS = 24, KOINS = 32, DUST = 84 };
enum { P_CROWD, BUILD_GENERIC = 3, BUILD_RAIDEN, BUILD_SHAOLIN, BUILD_VIBRATE1, BUILD_VIBRATE2, BUMMED, STANDING, F_CHOP1, F_CHOP2, F_CHOP3, F_1FIST1, F_1FIST2, F_2FIST1, F_2FIST2,
       F_ELBOW1, F_ELBOW2, F_HEAD1, F_HEAD2, F_HEEL1, S_1FIST, S_2FIST, S_CHOP1, S_CHOP2, S_CHOP3, S_ELBOW, S_HEAD, S_HEEL, VICTORY, W_FEMALE, W_HOP1, W_HOP2, W_SHAOLIN, W_STRETCH, CLIPS };

static int file_there = -1;
int might_there(void) {
    if (file_there < 0) file_there = disc_file(might_file.name) != 0;
    return file_there;
}
static int read_table(void) {
    unsigned int head[7 + 8];
    const DiscFile* f = disc_file(might_file.name);
    if (f == 0 || !disc_read(f, head, 0, sizeof head) || head[4] != 2) return 0;
    might_table[0].info = &might_file; might_table[1].info = &might_art; might_table[2].info = &might_moves;
    for (int i = 0; i < 2; i++) { might_table[i + 1].offset = head[7 + 4 * i + 1]; might_table[i + 1].size = head[7 + 4 * i + 2]; }
    return 1;
}

/* ---- what outlives a screen ---- */
static OUTLIVES int chosen, level;
void might_begin(void) { chosen = 1; level = 0; }
/* The select screen goes on to the ladder or to a fight by itself; chosen for this, it comes here. */
MainProcEntryFn might_instead(MainProcEntryFn next) {
    extern float p_ladder_select(void), p_gamelogic(void), p_attract_mode(void);
    if (!chosen) return next;
    if (next == p_ladder_select || next == p_gamelogic) return p_might_mode;
    if (next == (MainProcEntryFn)p_main_menu || next == p_attract_mode) chosen = 0;
    return next;
}

/* ---- sounds: numbers in tools/deadly_alliance.py's bank ---- */
enum { SND_HURRY = 0, SND_STRIKE_TIME, SND_DIAMOND = 10, SND_STONE, SND_WOOD, SND_FAIL, SND_IRON, SND_FAIL_LONG, SND_CROWD = 20, SND_BAD, SND_BAD2, SND_GOOD, SND_GOOD2, SND_WARM, SND_HECKLE = 30,
       SND_SIGN = 52, SND_NOTHING, SND_KOINS };
static void* bank;
static unsigned int play(int id, float volume, float pan, float pitch) {
    enum { SURROUNDINGS = 1, ANNOUNCER = 2, EFFECTS = 3 };
    if (bank == 0) return 0;
    int which = id == SND_CROWD ? SURROUNDINGS : id >= SND_BAD && id <= SND_GOOD2 || id == SND_SIGN || id == SND_NOTHING ? ANNOUNCER : EFFECTS;
    sound_of_setting(which, volume);
    return mslBankPlayVolPanPitch(bank, id, 0, 0x40, volume * game_settings.volume[which], pan, pitch, 0);
}
static unsigned int say(int id) { return play(id, 1, 0, 1); }

/* ---- the state ---- */
typedef struct Object { signed char model; unsigned char color[3], alpha; float threshold, height; int icon_width; int splinters; float size; int count, points; } Object;
static const Object objects[8] = {      /* bamboo, coal, a board, a block, lumber, marble, iron, diamond */
    {12, {167, 109, 63}, 255, 0.2f, 0.08f, 139, 1, 0.075f, 6, 100}, {9, {126, 126, 126}, 255, 0.3f, 0.19f, 86, 0, 0.03f, 15, 150},
    {10, {149, 113, 87}, 255, 0.4f, 0.08f, 72, 1, 0.075f, 5, 200}, {11, {255, 255, 255}, 255, 0.5f, 0.24f, 107, 0, 0.03f, 15, 250},
    {5, {133, 117, 99}, 255, 0.6f, 0.16f, 159, 1, 0.075f, 7, 300}, {6, {100, 100, 115}, 255, 0.7f, 0.11f, 143, 0, 0.03f, 10, 350},
    {7, {126, 126, 126}, 255, 0.8f, 0.15f, 89, 0, 0.01f, 3, 400}, {8, {255, 255, 255}, 200, 0.9f, 0.25f, 154, 0, 0.03f, 5, 450}};
static const int break_sound[8] = {SND_WOOD, SND_STONE, SND_WOOD, SND_STONE, SND_WOOD, SND_STONE, SND_IRON, SND_DIAMOND};

typedef struct Side {
    int in, joined, mashing, pressed_done, result, anim_done;
    float bar, shown;
    MkObj* object;
    ScreenObj *frame, *fill, *mark;
    PlyrInfo* plyr;
    float x;
} Side;
typedef struct Puff { int age; float at[3], speed[3]; unsigned char color[4]; } Puff;
typedef struct Chip { int left; float at[3], speed[3], size, turn; int frame; unsigned char color[4]; int splinter; } Chip;
enum { CHIPS_MOST = 64, PUFFS_MOST = 32, PUFF_TICKS = 120 };
static struct {
    Side side[2];
    int people, first, all_ready, time_up, seconds, intro_done, skip_intro, sign, bars, leaving, heckling, paused, choice, said_bad, said_good;
    ScreenObj *sign_picture;
    StringObj* clock;
    unsigned int crowd, heckle, hurry;
    AnimScript* clip[CLIPS];
    MkObj *room, *room2, *sky;
    Chip chips[CHIPS_MOST];
    Puff puffs[PUFFS_MOST];
    RwTexture *pictures[2], *dust;
} m;

static void rest(int ticks) { while (ticks-- > 0) { _mkproc_sleep_ticks = 1; aproc->vtbl->sleep(); } }
static MkProc* start(MkProcEntryFn fn, int pid) {
    MkProc* p = _create_mkproc_generic_bigstack(pid, 0x1F, fn, 0, 0);
    if (p) set_process_as_scriptable(p);
    return p;
}
static int chance(int n) { return n > 1 ? randu0(n) : 0; }
static float part(void) { return randu0(10000) / 10000.0f; }

/* ---- pictures ---- */
static ScreenObj* picture(int oid, int art, int x, int y, int priority) { return load_2d_pfxobj_xy(ART, oid, PIC | art, 0, x, y, priority); }
static void fade_oid(int oid, int from, int to, int ticks) {
    for (int i = 1; i <= ticks; i++) { pfx_2d_obj_set_alpha_by_id(oid, from + (to - from) * i / ticks); rest(1); }
}
enum { ITEM_Y = (int)(0.88f * 480) - 16, BAR_LOW = 93, BAR_HIGH = 423 };

static void set_fill(Side* s) {
    if (s->fill == 0) return;
    s->fill->scale_y = fmaxf(s->shown * (BAR_HIGH - BAR_LOW) / s->fill->pfx2d->tex_h, 0.0001f);
}
static void show_bars(void) {
    for (int i = 0; i < 2; i++) if (m.side[i].in) {
        Side* s = &m.side[i];
        int left = i == 0 ? 30 : screen_width - 94;
        s->frame = picture(OID, BAR_FRAME, left, 0, 0x32);
        s->fill = picture(OID, BAR_FILL, left + 24, BAR_LOW, 0x31);
        s->mark = picture(OID, BAR_MARK, left, BAR_HIGH - (BAR_HIGH - BAR_LOW) * (1 - objects[level].threshold) - 8, 0x30);
        if (s->fill) s->fill->scale_x = 16.0f / s->fill->pfx2d->tex_w;
        set_fill(s);
    }
    m.bars = 1;
}
static void show_items(void) {
    int x = screen_width / 2 - 200;
    const Object* o = &objects[level];
    char text[12];
    picture(OID_ITEMS, ITEM_BAR, x, ITEM_Y, 0x32); picture(OID_ITEMS, ITEM_BAR + 1, x + 256, ITEM_Y, 0x32);
    picture(OID_KOINS, ICONS + level, x + 17, ITEM_Y + 13, 0x31);
    if (m.people == 2) picture(OID_KOINS, ICONS + level, x + 383 - o->icon_width, ITEM_Y + 13, 0x31);
    else { picture(OID_KOINS, KOINS + 5, x + 347, ITEM_Y + 11, 0x31); sprintf(text, "%d", o->points); string_right_xy(OID_KOINS, 1, text, x + 342, ITEM_Y + 17, 0x30); }
}
static float p_items(void) {
    int x = screen_width / 2 - 200;
    char text[12];
    show_items();
    pfx_2d_obj_set_alpha_by_id(OID_ITEMS, 0); pfx_2d_obj_set_alpha_by_id(OID_KOINS, 0);
    for (int i = 1; i <= 20; i++) { pfx_2d_obj_set_alpha_by_id(OID_ITEMS, i * 255 / 20); pfx_2d_obj_set_alpha_by_id(OID_KOINS, i * 255 / 20); rest(1); }
    if (m.people < 2) return -1;
    rest(120);
    fade_oid(OID_KOINS, 255, 0, 20);
    hide_or_show_2d_obj_by_id(OID_KOINS, 1);
    enum { SECOND = OID_KOINS + 0x40 };
    sprintf(text, "%d", objects[level].points);
    picture(SECOND, KOINS + 5, x + 20, ITEM_Y + 11, 0x31); string_left_xy(SECOND, 1, text, x + 55, ITEM_Y + 17, 0x30);
    picture(SECOND, KOINS + 2, x + 347, ITEM_Y + 11, 0x31); string_right_xy(SECOND, 1, text, x + 342, ITEM_Y + 17, 0x30);
    fade_oid(SECOND, 0, 255, 20);
    return -1;
}
/* What to do, on a sign; a button puts it away. */
static float p_sign(void) {
    m.sign = 1;
    picture(OID_SIGN, SIGN, screen_width / 2 - 256, (int)(0.12f * 480), 0x20);
    fade_oid(OID_SIGN, 0, 255, 30);
    say(SND_SIGN);
    for (int i = 0; i < 90 && m.sign == 1; i++) rest(1);
    fade_oid(OID_SIGN, 255, 0, 30);
    m.sign = 0;
    hide_or_show_2d_obj_by_id(OID_SIGN, 1);
    aproc->vtbl->jump_sleep(p_items, 0);
    return 0;
}
static float p_time(void) {
    char text[8];
    m.seconds = 10; m.hurry = say(SND_HURRY);
    sprintf(text, "%02d", m.seconds);
    m.clock = string_center_xy(OID_TIME, 4, text, screen_width / 2, (int)(0.88f * 480), 0x20);
    while (m.seconds > 0) {
        rest(60);
        if (m.side[0].in * !m.side[0].result + m.side[1].in * !m.side[1].result == 0 || m.leaving) break;
        m.seconds--;
        sprintf(text, "%02d", m.seconds);
        update_string_obj(m.clock, 4, text);
    }
    m.time_up = 1;
    return -1;
}

/* ---- what flies off ---- */
static void chips_from(const Vec* at, const Object* o) {
    for (int burst = 0; burst < 3; burst++) for (int n = 0; n < o->count; n++) for (int i = 0; i < CHIPS_MOST; i++) if (m.chips[i].left == 0) {
        Chip* c = &m.chips[i];
        c->left = 300; c->size = o->splinters ? 0.2f : 0.08f; c->splinter = o->splinters;
        c->at[0] = at->x + (part() - 0.5f) * 0.3f; c->at[1] = at->y; c->at[2] = at->z + (part() - 0.5f) * 0.2f;
        c->speed[0] = (part() - 0.5f) * 0.05f; c->speed[1] = 0.005f + part() * 0.05f; c->speed[2] = (part() - 0.5f) * 0.05f;
        c->frame = chance(12); c->turn = part() * 6.28f;
        memcpy(c->color, o->color, 3); c->color[3] = o->alpha;
        break;
    }
    for (int n = 0; n < o->count; n++) for (int i = 0; i < PUFFS_MOST; i++) if (m.puffs[i].age == 0) {
        Puff* p = &m.puffs[i];
        p->age = 1;
        p->at[0] = at->x + part() * 0.6f - 0.3f; p->at[1] = at->y + part() * 0.25f - 0.125f; p->at[2] = at->z + part() * 0.4f - 0.2f;
        p->speed[0] = part() * 0.002f - 0.001f; p->speed[1] = 0.005f + part() * 0.03f - 0.01f; p->speed[2] = part() * 0.002f - 0.001f;
        memcpy(p->color, o->color, 3); p->color[3] = o->alpha;
        break;
    }
}
static void chips_move(void) {
    for (int i = 0; i < CHIPS_MOST; i++) if (m.chips[i].left) {
        Chip* c = &m.chips[i];
        c->speed[1] -= c->splinter ? 0.002f : 0.001f;
        for (int k = 0; k < 3; k++) c->at[k] += c->speed[k];
        if (c->at[1] < 0.31f) { c->at[1] = 0.31f; c->speed[0] = c->speed[1] = c->speed[2] = 0; }
        else if (c->left % 3 == 0) c->frame = (c->frame + 1) % 12;
        c->left--;
    }
    for (int i = 0; i < PUFFS_MOST; i++) if (m.puffs[i].age) {
        Puff* p = &m.puffs[i];
        p->speed[0] *= 0.98f; p->speed[2] *= 0.98f;
        for (int k = 0; k < 3; k++) p->at[k] += p->speed[k];
        if (++p->age > PUFF_TICKS) p->age = 0;
    }
}
void might_draw(void) {     /* with the particles */
    if (flow_place() != PLACE_FIGHT || m.pictures[0] == 0 || camera_obj == 0) return;
    float yaw = camera_obj->ang.y, side[3] = {-cosf(yaw), 0, sinf(yaw)};
    for (int i = 0; i < CHIPS_MOST; i++) if (m.chips[i].left) {
        const Chip* c = &m.chips[i];
        int across = c->splinter ? 4 : 4;
        float w = c->splinter ? 0.25f : 0.25f, h = c->splinter ? 0.25f : 85 / 256.0f, fade = c->left < 30 ? c->left / 30.0f : 1;
        SpriteVertex q[4];
        for (int k = 0; k < 4; k++) {
            int right = k >= 2, low = k == 1 || k == 2;
            float a = (right - 0.5f) * c->size, b = (0.5f - low) * c->size;
            q[k].pos[0] = c->at[0] + side[0] * a; q[k].pos[1] = c->at[1] + b; q[k].pos[2] = c->at[2] + side[2] * a;
            q[k].uv[0] = (c->frame % across + right) * w; q[k].uv[1] = (c->frame / across + low) * h;
            for (int n = 0; n < 4; n++) q[k].color[n] = n == 3 ? (int)(c->color[3] * fade) : c->color[n];
        }
        sprite_add(0, m.pictures[c->splinter], 5, 6, q);
    }
    for (int i = 0; i < PUFFS_MOST; i++) if (m.puffs[i].age && m.dust) {
        const Puff* p = &m.puffs[i];
        float old = p->age / (PUFF_TICKS + 1.0f), size = 0.5f * (1 + old);
        SpriteVertex q[4];
        for (int k = 0; k < 4; k++) {
            int right = k >= 2, low = k == 1 || k == 2;
            float a = (right - 0.5f) * size, b = (0.5f - low) * size;
            q[k].pos[0] = p->at[0] + side[0] * a; q[k].pos[1] = p->at[1] + b; q[k].pos[2] = p->at[2] + side[2] * a;
            q[k].uv[0] = right; q[k].uv[1] = low;
            for (int n = 0; n < 4; n++) q[k].color[n] = n == 3 ? (int)(p->color[3] * (1 - old)) : p->color[n];
        }
        sprite_add(0, m.dust, 5, 6, q);
    }
}

/* ---- the object: whole it is one part, broken it is two others ---- */
static void place_part(MkObj* o, int id, float x, float y, float z) {
    MkSobj* part = obj_create_sobjs_by_id(o, id);
    Vec at = {x, y, z};
    if (part) sobj_set_pos(part, &at);
}
static void build_object(Side* s) {
    const Object* o = &objects[level];
    s->object = load_model_from_slot(ART, PIC | o->model, 0xD);
    if (s->object == 0) return;
    obj_create_sobjs(s->object);
    s->object->pos.value.x = s->x; s->object->pos.value.y = level == 4 ? 1.28f : 1.26f; s->object->pos.value.z = 0.85f;
    s->object->flags.gravity_enabled = 1; s->object->light_flags = 8;
    for (int id = 3; id <= 4; id++) { MkSobj* p = obj_find_sobj_by_id(s->object, id); if (p) hide_sobj(p); }
    unhide_obj(s->object);
}
static float p_halves(void) {
    Side* s = &m.side[aproc->pid & 1];
    float y[2] = {0, 0}, side[2] = {0, 0}, turn[2] = {0, 0}, up[2] = {-0.04f, -0.04f}, out[2] = {-0.04f, 0.04f}, spin[2] = {-0.5236f, 0.5236f};
    MkSobj* half[2];
    Vec from[2];
    shake_camera(2, 0.03f);
    MkSobj* whole = obj_find_sobj_by_id(s->object, 2);
    if (whole) hide_sobj(whole);
    for (int i = 0; i < 2; i++) if ((half[i] = obj_find_sobj_by_id(s->object, 3 + i))) { unhide_sobj(half[i]); sobj_get_pos(half[i], &from[i]); }
    for (int t = 0; t < 600; t++) {
        for (int i = 0; i < 2; i++) if (half[i]) {
            y[i] += up[i]; side[i] += out[i]; turn[i] += spin[i]; up[i] -= 0.001f;
            if (from[i].y + y[i] < -0.95f) { y[i] = -0.95f - from[i].y; up[i] = out[i] = spin[i] = 0; }
            Vec at = {from[i].x + side[i], from[i].y + y[i], from[i].z}, ang = {0, 0, turn[i]};
            sobj_set_pos(half[i], &at); sobj_set_ang(half[i], &ang);
        }
        rest(1);
    }
    return -1;
}

/* ---- the fighters ---- */
typedef struct Way { unsigned char warm[2], build[2], strike[2]; } Way;      /* the second of each if both players would do the same */
/* By Deadly Alliance's numbers for its fighters. */
static const Way ways[24] = {
    {{W_STRETCH, W_SHAOLIN}, {BUILD_VIBRATE1, BUILD_SHAOLIN}, {S_1FIST, S_CHOP2}},      /* Scorpion */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE1}, {S_2FIST, S_ELBOW}},         /* Jax */
    {{W_STRETCH, W_SHAOLIN}, {BUILD_VIBRATE1, BUILD_SHAOLIN}, {S_1FIST, S_CHOP2}},      /* Shang Tsung */
    {{W_SHAOLIN, W_HOP2}, {BUILD_SHAOLIN, BUILD_VIBRATE1}, {S_CHOP3, S_HEEL}},          /* Kung Lao */
    {{W_FEMALE, W_STRETCH}, {BUILD_RAIDEN, BUILD_GENERIC}, {S_2FIST, S_CHOP3}},         /* Li Mei */
    {{W_STRETCH, W_SHAOLIN}, {BUILD_SHAOLIN, BUILD_VIBRATE2}, {S_CHOP1, S_1FIST}},      /* Kenshi */
    {{W_STRETCH, W_HOP2}, {BUILD_VIBRATE1, BUILD_GENERIC}, {S_HEAD, S_CHOP2}},          /* Cyrax */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE2}, {S_CHOP1, S_ELBOW}},         /* Hsu Hao */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE1}, {S_2FIST, S_ELBOW}},         /* Moloch, who has none */
    {{W_FEMALE, W_STRETCH}, {BUILD_GENERIC, BUILD_VIBRATE2}, {S_HEEL, S_CHOP1}},        /* Sonya */
    {{W_SHAOLIN, W_HOP2}, {BUILD_RAIDEN, BUILD_SHAOLIN}, {S_1FIST, S_2FIST}},           /* Raiden */
    {{W_FEMALE, W_HOP2}, {BUILD_VIBRATE1, BUILD_GENERIC}, {S_HEEL, S_ELBOW}},           /* Frost */
    {{W_SHAOLIN, W_HOP2}, {BUILD_RAIDEN, BUILD_GENERIC}, {S_ELBOW, S_1FIST}},           /* Quan Chi */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE2}, {S_ELBOW, S_CHOP2}},         /* Mavado */
    {{W_STRETCH, W_HOP2}, {BUILD_RAIDEN, BUILD_VIBRATE2}, {S_1FIST, S_ELBOW}},          /* Johnny Cage */
    {{W_FEMALE, W_SHAOLIN}, {BUILD_VIBRATE1, BUILD_SHAOLIN}, {S_HEEL, S_CHOP2}},        /* Kitana */
    {{W_STRETCH, W_HOP2}, {BUILD_SHAOLIN, BUILD_VIBRATE2}, {S_2FIST, S_CHOP3}},         /* Reptile */
    {{W_FEMALE, W_STRETCH}, {BUILD_VIBRATE1, BUILD_SHAOLIN}, {S_HEEL, S_CHOP1}},        /* Nitara */
    {{W_HOP1, W_HOP2}, {BUILD_RAIDEN, BUILD_GENERIC}, {S_CHOP1, S_CHOP2}},              /* Drahmin */
    {{W_STRETCH, W_SHAOLIN}, {BUILD_VIBRATE1, BUILD_SHAOLIN}, {S_CHOP1, S_1FIST}},      /* Sub-Zero */
    {{W_STRETCH, W_HOP2}, {BUILD_SHAOLIN, BUILD_SHAOLIN}, {S_HEAD, S_1FIST}},           /* Bo' Rai Cho */
    {{W_STRETCH, W_HOP2}, {BUILD_RAIDEN, BUILD_VIBRATE2}, {S_CHOP1, S_ELBOW}},          /* Kano */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE2}, {S_ELBOW, S_CHOP2}},         /* Blaze, who has none */
    {{W_STRETCH, W_HOP2}, {BUILD_GENERIC, BUILD_VIBRATE2}, {S_ELBOW, S_CHOP2}}};        /* Mokap */
/* Who of them each of this game's fighters does it like: themselves, or somebody of their build and manner. */
static const unsigned char like[] = {0, 16, 2, 19, 15, 13, 12, 11, 17, 4, 20, 3, 5, 6, 18, 9, 3, 3, 9, 13, 21, 15, 7, 10, 1, 20, 3, 0, 18, 1, 1, 1, 1, 1, 10, 12, 3, 14, 9, 17, 2, 11, 15, 18};
/* Where each stands, so that the hand meets the object: to the side and forward for a chop, one fist, two, the head, an elbow, the heel. */
static const float stand[24][2][6] = {
    {{0.09f, 0.13f, 0, 0.1f, 0.12f, 0.18f}, {0.06f, -0.03f}}, {{0.06f, 0.09f, 0.07f, 0.04f, 0.04f, 0.18f}, {0, 0, 0.05f, 0, -0.2f}}, {{0.1f, 0.12f, 0, 0.1f, 0.12f, 0.18f}, {0.04f, -0.05f}},
    {{0.04f, 0, 0, 0.1f, 0.12f, 0.15f}, {0.05f}}, {{0.1f, 0.21f, 0.12f, 0.01f, 0.08f, 0.12f}, {0.08f, 0, 0.08f}}, {{0, 0.04f, 0, 0.1f, 0.12f, 0.18f}}, {{0.08f, 0, 0, 0.1f, 0.12f, 0.18f}},
    {{0.07f, 0.17f, 0.07f, 0.06f, 0.09f, 0.19f}, {0, 0, 0, 0, -0.18f}}, {{0}}, {{0.09f, 0.21f, 0.11f, 0.01f, 0.08f, 0.12f}}, {{0.1f, 0.04f, 0.06f, 0.1f, 0.12f, 0.18f}, {0, -0.1f}},
    {{0.09f, 0.21f, 0.11f, 0.01f, 0.08f, 0.12f}, {0, 0, 0, 0, -0.1f}}, {{0, 0.08f, -0.08f, -0.03f, 0, 0.1f}, {0, -0.03f, 0, 0, -0.18f}}, {{0.13f, 0, 0, 0.1f, 0.14f, 0.18f}, {0.05f, 0, 0, 0, -0.17f}},
    {{0.1f, 0.1f, 0, 0.1f, 0.1f, 0.18f}, {0, -0.1f, 0, 0, -0.1f}}, {{0.09f, 0.21f, 0.11f, 0.01f, 0.08f, 0.12f}}, {{0.08f, 0, 0.1f, 0.1f, 0.12f, 0.18f}}, {{0.07f, 0.21f, 0.11f, 0.01f, 0.08f, 0.12f}, {0.04f}},
    {{0.1f, 0, 0, 0.1f, 0.12f, 0.18f}}, {{0.1f, 0, 0, 0.1f, 0.12f, 0.18f}}, {{0.1f, 0.1f, 0, 0.08f, 0.12f, 0.18f}, {0, -0.05f, 0, 0.07f}}, {{0.1f, 0, 0, 0.1f, 0.1f, 0.18f}, {0.06f, 0, 0, 0, -0.16f}},
    {{0.1f, 0, 0, 0.1f, 0.12f, 0.18f}}, {{0.1f, 0, 0, 0.1f, 0.12f, 0.18f}, {0.05f, 0, 0, 0, -0.16f}}};

static int person_like(const Side* s) { int n = s->plyr->player_index; return n >= 0 && n < (int)sizeof like ? like[n] : 0; }
/* The first of its two, or the second when player one does just that. */
static int own_clip(const Side* s, int kind) {
    const Way *w = &ways[person_like(s)], *other = m.people == 2 && s == &m.side[1] ? &ways[person_like(&m.side[0])] : 0;
    const unsigned char *a = kind == 0 ? w->warm : kind == 1 ? w->build : w->strike, *b = other ? kind == 0 ? other->warm : kind == 1 ? other->build : other->strike : 0;
    return a[b && a[0] == b[0]];
}
static int strike_kind(int clip) {
    switch (clip) { case S_1FIST: return 1; case S_2FIST: return 2; case S_HEAD: return 3; case S_ELBOW: return 4; case S_HEEL: return 5; }
    return 0;
}
static int fail_clip(int strike) {
    static const unsigned char first[6] = {F_CHOP1, F_1FIST1, F_2FIST1, F_HEAD1, F_ELBOW1, F_HEEL1};
    int kind = strike_kind(strike), r = chance(level + 1);
    if (kind == 5) return F_HEEL1;
    if (kind == 0) return r >= 3 ? F_CHOP3 : F_CHOP1 + chance(2);
    return first[kind] + (r >= 3);
}
static int hits_at(int clip) {
    switch (clip) {
    case S_HEEL: return 73; case S_ELBOW: return 34; case S_HEAD: return 32; case S_2FIST: return 48; case S_1FIST: return 28; case S_CHOP1: return 35; case S_CHOP2: return 30; case S_CHOP3: return 25;
    case F_HEEL1: return 33; case F_ELBOW1: return 33; case F_ELBOW2: return 32; case F_HEAD1: return 35; case F_HEAD2: return 32; case F_2FIST1: return 23; case F_2FIST2: return 30;
    case F_1FIST1: return 28; case F_1FIST2: return 31; case F_CHOP1: return 24; case F_CHOP2: return 28; case F_CHOP3: return 26;
    }
    return 30;
}
static int hurts_long(int clip) { return clip == F_ELBOW2 || clip == F_2FIST2 || clip == F_HEAD2 || clip == F_1FIST2 || clip == F_CHOP3 || clip == F_HEEL1; }

static void move_to(int clip, int flags, float blend) { transition_to_anim_script(plyr_anim_pdata, m.clip[clip], flags, blend); plyr_anim_pdata->step = 1; rest(1); }
static int ended(int before) { return plyr_anim_pdata->frame >= plyr_anim_pdata->high_frame - before; }

static void after_failing(Side* s, int t) {
    int i = s == &m.side[1];
    if (t == 30) random_voice(4);
    if (t == 60) {
        int which = m.said_bad ? 3 - m.said_bad : 1 + chance(2);
        m.said_bad = which; say(SND_BAD + which - 1);
        s->result = 2;
        picture(OID + 0x20 + i, FAIL, m.people == 1 ? screen_width / 2 - 128 : i == 0 ? 64 : screen_width - 320, (int)(0.88f * 480) - 64, 0x20);
    }
}
static void after_breaking(Side* s, int t) {
    int i = s == &m.side[1];
    if (t == 30) {
        int which = m.said_good ? 3 - m.said_good : 1 + chance(2);
        m.said_good = which; say(SND_GOOD + which - 1);
        s->result = 1;
        picture(OID + 0x20 + i, SUCCESS, m.people == 1 ? screen_width / 2 - 128 : i == 0 ? 64 : screen_width - 320, (int)(0.88f * 480) - 64, 0x20);
    }
}

static float p_try(void) {      /* on the fighter's own process */
    Side* s = &m.side[plyr_pdata->plyr_num];
    int warm = own_clip(s, 0), strike = own_clip(s, 2), kind = strike_kind(strike), who = person_like(s), clip, won;
    plyr_obj->pos.value.x = s->x + stand[who][0][kind]; plyr_obj->pos.value.z = stand[who][1][kind];
    set_root_and_obj_movement_weights(plyr_anim_pdata, 0, 1);
    /* the ground under its feet, and hair and clothes that hang, as p_plyr_start does it */
    FighterRuntimeData* runtime = plyr_pdata->runtime_data;
    int other = plyr_pdata->plyr_info->flags_14_bits.alternate_costume;
    unsigned int script = other ? runtime->alternate_start_script : runtime->primary_start_script;
    plyr_obj->ground_colls = other ? runtime->alternate_ground_collision : runtime->primary_ground_collision;
    if (script) { cmdscript_setup_execution(plyr_pdata->cmo, script); cmdscript_execute(plyr_pdata->cmo); }
    set_anim_script(plyr_anim_pdata, m.clip[STANDING], 0x20); plyr_anim_pdata->step = 1;
    xfer_proc(plyr_anim_proc, p_animate);
    rest(1);
    move_to(warm, 3, 0.1f);
    for (int said = 0; !ended(10) && !m.all_ready; rest(1)) if (!said && plyr_anim_pdata->frame >= 180) { said = 1; say(SND_WARM); }
    s->joined = 1;
    if (m.people == 2 && !(m.side[0].joined && m.side[1].joined)) { move_to(STANDING, 1, 0.05f); while (!(m.side[0].joined && m.side[1].joined)) rest(1); }
    s->mashing = 1; s->pressed_done = 0;
    move_to(own_clip(s, 1), 1, 0.1f);
    while (!s->pressed_done && !m.time_up) rest(1);
    s->mashing = 0;
    won = s->bar >= objects[level].threshold;
    clip = won ? strike : fail_clip(strike);
    random_voice(1);
    move_to(clip, 3, 0.05f);
    while (plyr_anim_pdata->frame < hits_at(clip) && !ended(1)) rest(1);
    if (won) {
        MkProc* p = start(p_halves, 0x7110 + (s == &m.side[1]));
        Vec at = {s->x, 1.26f, 0.85f};
        say(break_sound[level]); chips_from(&at, &objects[level]);
        if (p == 0 && s->object) hide_obj(s->object);
    } else { say(hurts_long(clip) ? SND_FAIL_LONG : SND_FAIL); shake_camera(2, hurts_long(clip) ? 0.02f : 0.01f); }
    for (int t = 1; !ended(1) || t <= 60; t++) { rest(1); if (won) after_breaking(s, t); else after_failing(s, t); }
    move_to(won ? VICTORY : BUMMED, 1, 0.05f);
    s->anim_done = 1;
    for (;;) rest(1);
    return -1;
}

/* ---- the camera ---- */
static void hold(const Vec* at, float by) {
    Vec p; get_camera_position(&p);
    p.x += (at->x - p.x) * by; p.y += (at->y - p.y) * by; p.z += (at->z - p.z) * by; set_camera_position(&p);
}
static Vec look_center = {0, 1.46f, 0}, look_from = {0, 1.83f, 2.1f};
static int go_on(void) { add_camera_offsets(); rest(1); remove_camera_offsets(); return !m.skip_intro; }
static void travel(Vec from, Vec to, Vec target, float seconds) {
    float a = 0, b = 0;
    set_camera_position(&from); look_at_target(&target);
    while (!m.skip_intro) { int there = move_to_end_point(&to, &a, &b, 0, seconds); look_at_target(&target); if (there || !go_on()) break; }
}
static void orbit(Vec from, float seconds) {
    float a = 0, b = 0;
    set_camera_position(&from); look_at_target(&look_center);
    while (!m.skip_intro) { int there = orbit_position_to_end_point(&look_center, &look_from, &a, &b, seconds, 1, 0); look_at_target(&look_center); if (there || !go_on()) break; }
}
static float p_might_camera(void) {
    static const Vec starts[5] = {{3, 2.5f, 10}, {0, 4, 0.5f}, {2, 1, -2}, {0, 3, 20}, {-4, 2, 4}};
    int which = getenv("MKD_MIGHT_CAMERA") ? atoi(getenv("MKD_MIGHT_CAMERA")) : chance(5);
    set_camera_position((Vec*)&starts[which]); look_at_target(&look_center);
    for (int i = 0; i < 30 && !m.skip_intro; i++) rest(1);
    if (!m.skip_intro) switch (which) {
    case 0: travel(starts[0], (Vec){3, 2, 0.7f}, look_center, 2); if (!m.skip_intro) orbit((Vec){3, 2, 0.7f}, 3); break;
    case 2: orbit(starts[2], 3); break;
    case 4:
        travel(starts[4], (Vec){4, 2, 4}, (Vec){0, 2, -100}, 2);
        travel((Vec){4, 1.5f, -3.5f}, (Vec){-4, 1.5f, -3.5f}, (Vec){0, 2, 100}, 2);
        travel((Vec){0, 0.5f, 6}, look_from, look_center, 2);
        break;
    default: travel(starts[which], look_from, look_center, 3);
    }
    if (m.skip_intro) set_camera_position(&look_from);
    look_at_target(&look_center);
    m.intro_done = 1;
    for (;;) { hold(&look_from, 0.1f); look_at_target(&look_center); add_camera_offsets(); rest(1); remove_camera_offsets(); }
    return -1;
}

/* ---- the room ---- */
static void lively(MkObj* room, int id, int art, float rate, int frame) {
    MkSobj* part = obj_find_sobj_by_id(room, id);
    AniTextureControl* c = part && part->atomic ? attach_wiff_to_atomic_material(ART, PIC | art, part->atomic, 0) : 0;
    if (c) { set_ani_texture_framerate(c, rate); set_ani_texture_frame(c, frame); }
}
static float p_peasant(void) {      /* one of three ways to cheer, then another */
    int i = aproc->pid - 0x7120;
    static const float places[6][3] = {{-1.77f, -0.99f, 5.63f}, {2.39f, -0.99f, 5.5f}, {4.73f, -0.99f, 5.8f}, {1.5f, -0.99f, 7.36f}, {-1.59f, -0.99f, 7.7f}, {-3.7f, -0.99f, 5.69f}};
    MkObj* o = load_model_from_slot(ART, PIC | PEASANT, 0xD);
    if (o == 0) return -1;
    obj_create_sobjs(o);
    o->pos.value.x = places[i][0]; o->pos.value.y = places[i][1]; o->pos.value.z = places[i][2]; o->ang.y = 3.1416f;
    o->flags.gravity_enabled = 1; o->flags.rotation_enabled = 1;
    insert_fgnd_mkobj(o); o->light_flags = 0x400;
    unhide_obj(o);
    AnimPdata* a = animate_obj(o, m.clip[P_CROWD + chance(3)], ladder_piece_bones, 0, 0, 0.25f, 0);
    if (a == 0) return -1;
    a->frame = chance(20);
    for (;;) {
        rest(1);
        if (a->frame >= a->high_frame - 10) { transition_to_anim_script(a, m.clip[P_CROWD + chance(3)], 1, 0.025f); a->step = 0.25f; }
    }
    return -1;
}
static void build_room(void) {
    const Object* o = &objects[level];
    m.room = load_model_from_slot(ART, PIC | ROOM, 0xD); m.sky = load_model_from_slot(ART, PIC | SKY, 0xD);
    if (m.room == 0) return;
    m.room->light_flags = 0; if (m.sky) m.sky->light_flags = 0;
    obj_create_sobjs(m.room);
    lively(m.room, 4, 0, 0.5f, 0); lively(m.room, 5, 0, 0.5f, 0);
    for (int i = 0; i < 5; i++) lively(m.room, 6 + i, 1, 0.1f, i);
    place_part(m.room, 30, m.side[m.first].x, 1.26f - o->height, 0.85f); place_part(m.room, 31, m.side[m.first].x, 0, 0.85f);
    if (m.people == 2 && (m.room2 = load_model_from_slot(ART, PIC | ROOM, 0xD))) {      /* only the stand of it, for the second player */
        obj_create_sobjs(m.room2); m.room2->light_flags = 0;
        for (int id = 0; id < 64; id++) if (id != 30 && id != 31) { MkSobj* p = obj_find_sobj_by_id(m.room2, id); if (p) hide_sobj(p); }
        place_part(m.room2, 30, m.side[1].x, 1.26f - o->height, 0.85f); place_part(m.room2, 31, m.side[1].x, 0, 0.85f);
        unhide_obj(m.room2);
    }
    unhide_obj(m.room);
    if (m.sky) {
        obj_create_sobjs(m.sky);
        MkSobj* p = obj_find_sobj_by_id(m.sky, 1);
        if (p && p->atomic) for (int i = 0; i < p->atomic->geometry->matList.numMaterials; i++) material_start_uv_scroll(m.sky, p->atomic->geometry->matList.materials[i], 0.001f, 0, 0, 0);
        unhide_obj(m.sky);
    }
}

static float p_heckle(void) {
    while (m.heckling) {
        rest(1);
        if (chance(300)) continue;
        m.heckle = play(SND_HECKLE + chance(10), 1, 0, 1);
        rest(60 + chance(30));
    }
    return -1;
}

/* ---- buttons ---- */
static unsigned int pressed(const PlyrInfo* p) {       /* in the original controller's bits, whatever the profile made of them */
    unsigned int does = 0;
    if (p->pad_index < 0 || p->pad_index >= 4) return 0;
    const GcPadSlot* pad = &g_game_info.pads[p->pad_index];
    const SwitchMapEntry* map = pad->switch_map;
    if (map == 0) return pad->edge;
    for (int i = 0; i < 16; i++) if (map[i].mask & pad->edge) does |= default_switch_map[i].mask;
    return does | (pad->edge & (PAD_START | PAD_UP | PAD_DOWN));
}
static void leave(void) {
    m.leaving = 1;
}
static const char* const pause_lines[3] = {"CONTINUE", "CHOOSE YOUR FIGHTER", "MAIN MENU"};
static StringObj* pause_text[3];
static void pause_colors(void) {
    for (int i = 0; i < 3; i++) if (pause_text[i]) for (PfxFontInstance* p = &pause_text[i]->pfx.instance0; p; p = p->next) { p->rgba[0] = 255; p->rgba[1] = i == m.choice ? 200 : 255; p->rgba[2] = i == m.choice ? 0 : 255; p->rgba[3] = i == m.choice ? 255 : 130; }
}
static void set_pause(int on) {
    m.paused = on; m.choice = 0;
    if (on) {
        pause_all_game_sounds(); pause_procs(1);
        for (int i = 0; i < 3; i++) pause_text[i] = string_center_xy(OID_PAUSE, 5, pause_lines[i], screen_width / 2, 280 - 34 * i, 0x10);
        pause_colors();
    } else { del_string_obj_by_id(OID_PAUSE); memset(pause_text, 0, sizeof pause_text); pause_procs(0); unpause_all_game_sounds(); }
}
int might_paused(void) { return m.paused; }
int might_on(void) { return m.people != 0; }

static float p_buttons(void) {      /* goes on while everything else stands still */
    enum { FACE = PAD_1 | PAD_2 | PAD_3 | PAD_4 };
    unsigned int any = 0;
    for (int i = 0; i < 2; i++) if (m.side[i].in) any |= pressed(m.side[i].plyr);
    if (m.paused) {
        if (any & (PAD_UP | PAD_DOWN)) { m.choice = (m.choice + (any & PAD_UP ? 2 : 1)) % 3; pause_colors(); }
        else if (any & (PAD_START | FACE)) {
            int what = any & PAD_START ? 0 : m.choice;
            set_pause(0);
            if (what) m.leaving = what;
        }
        return 1;
    }
    if (any & PAD_START && !m.leaving && m.crowd) { set_pause(1); return 1; }
    if (getenv("MKD_MIGHT_SAY")) for (int i = 0; i < 2; i++) if (m.side[i].in && m.side[i].plyr->mirror_a) {
        MkObj* o = m.side[i].plyr->mirror_a; AnimPdata* a = (AnimPdata*)pdata_of_proc(m.side[i].plyr->pdata->anim_proc);
        printf("%d: at %.2f %.2f %.2f frame %.1f of %.0f bar %.2f; joined %d mashing %d result %d done %d\n", i, o->pos.value.x, o->pos.value.y, o->pos.value.z, a->frame, a->high_frame, m.side[i].bar, m.side[i].joined, m.side[i].mashing, m.side[i].result, m.side[i].anim_done);
    }
    for (int i = 0; i < 2; i++) if (m.side[i].in) {
        Side* s = &m.side[i];
        unsigned int now = pressed(s->plyr);
        for (int b = 0; b < 16; b++) if (now & FACE & 1u << b) {
            if (!m.intro_done) m.skip_intro = 1;
            else if (s->mashing) { s->bar += 0.04f; if (s->bar > 1) s->bar = 1; }
            else if (m.sign) m.sign = 2;
            else if (m.bars && !(m.side[0].joined && (m.people == 1 || m.side[1].joined)) && !s->joined) m.all_ready = 1;
            else if (s->result) s->anim_done = 1;
        }
        if (now & PAD_BLOCK && s->mashing) s->pressed_done = 1;
        float to = s->bar - s->shown;
        s->shown += to > 0.01f ? 0.01f : to < -0.01f ? -0.01f : to;
        if (s->mashing) s->bar -= 0.027f * s->bar;
        set_fill(s);
    }
    chips_move();
    return 1;
}

/* ---- the whole of it ---- */
static int both(int Side_field(const Side*)) { for (int i = 0; i < 2; i++) if (m.side[i].in && !Side_field(&m.side[i])) return 0; return 1; }
static int is_joined(const Side* s) { return s->joined; }
static int has_result(const Side* s) { return s->result; }
static int is_done(const Side* s) { return s->anim_done; }
static void end_here(void) {
    fade_to_black(10, 1);
    snd_stop_all();
    pause_procs(0);
}
static void check_leaving(void) {
    if (!m.leaving) return;
    int what = m.leaving;
    end_here();
    if (what == 1) for (int i = 0; i < 2; i++) if (m.side[i].in) m.side[i].plyr->player_state = 1;
    gamelogic_jump(6, what == 1 ? (MainProcEntryFn)p_pselect : (MainProcEntryFn)p_main_menu);
}
static void tick(int n) { while (n-- > 0) { rest(1); check_leaving(); } }

static void bank_here(void* r) {}
float p_might_mode(void) {
    static struct { void (*callback)(void*); int status; void* result; } response;
    extern void mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
    turn_controllers_off();
    if (!read_table()) { chosen = 0; gamelogic_jump(6, p_main_menu); return -1; }
    memset(&m, 0, sizeof m);
    if (getenv("MKD_MIGHT")) level = atoi(getenv("MKD_MIGHT")) & 7;
    PlyrInfo* players = g_game_info.players;
    int in[2] = {players[0].player_state != 0, players[1].player_state != 0};
    if (!in[0] && !in[1]) in[0] = 1;
    m.people = in[0] + in[1]; m.first = in[0] ? 0 : 1;
    for (int i = 0; i < 2; i++) { m.side[i].in = in[i]; m.side[i].plyr = &players[i]; m.side[i].x = m.people == 1 ? 0 : i ? 0.5f : -0.5f; }
    set_section_memory_scheme(0);
    push_game_state(0x11);
    turn_camera_on();
    load_ssf(gameart_file_table);
    load_art_section_language(0x10005, &sec_fightingart);
    load_font(5); load_font(4); load_font(0); load_font(1); load_font(3);
    set_process_as_scriptable(aproc);
    set_game_switch_maps();
    setup_sound_banks(0xE);
    for (int i = 0; i < 2; i++) if (in[i]) {
        create_player(i, &players[i]);
        setup_sound_banks(0xC + i);
        if (players[i].mirror_a == 0) { chosen = 0; gamelogic_jump(6, p_main_menu); return -1; }
        players[i].mirror_a->pos.value.x = m.side[i].x; players[i].mirror_a->pos.value.y = 1.2f; players[i].mirror_a->pos.value.z = 0; players[i].mirror_a->ang.y = 0;
    }
    wait_for_sound_banks_to_load();
    response.callback = bank_here;
    mslBankLoadAsync(0, 0, "tymight.msb", &response); bank = response.result;
    load_ssf(might_table);
    load_art_section(ART, &might_art);
    add_anim_section_async(MOVES, &might_moves, m.clip, 0, 1);
    m.pictures[0] = load_tga(ART, PIC | CHIPS); m.pictures[1] = load_tga(ART, PIC | SPLINTERS); m.dust = load_tga(ART, PIC | DUST);
    arena_might(stage_lights());
    build_room();
    for (int i = 0; i < 6; i++) start(p_peasant, 0x7120 + i);
    for (int i = 0; i < 2; i++) if (in[i]) { build_object(&m.side[i]); xfer_proc(players[i].idle_proc, p_try); }
    MkProc* buttons = _create_mkproc_generic_bigstack(0x7101, 0x1F, p_buttons, 0, 0);
    if (buttons) buttons->flags_bits.skip_if_paused = 1;
    xfer_camera(p_might_camera, 1);
    fade_from_black(20, 0);
    tick(30);
    m.crowd = say(SND_CROWD);
    while (!m.intro_done) tick(1);
    start(p_sign, 0x7102);
    show_bars();
    pfx_2d_obj_set_alpha_by_id(OID, 0);
    for (int i = 1; i <= 20; i++) { pfx_2d_obj_set_alpha_by_id(OID, 255 * i / 20); tick(1); }
    while (!both(is_joined)) tick(1);
    start(p_time, 0x7103);
    while (!both(has_result)) tick(1);
    m.time_up = 1;
    mslSoundStop(m.hurry); say(SND_STRIKE_TIME);
    tick(30);
    int lost = 0, won = 0;
    for (int i = 0; i < 2; i++) { lost += m.side[i].result == 2; won += m.side[i].result == 1; }
    if (lost) { m.heckling = 1; start(p_heckle, 0x7104); }
    mslSoundSetVol(m.crowd, 0.6f);
    while (!both(is_done)) tick(1);
    tick(60);
    for (int i = 1; i <= 20; i++) { for (int k = 0; k < 2; k++) pfx_2d_obj_set_alpha_by_id(OID + 0x20 + k, 255 - 255 * i / 20); tick(1); }
    m.heckling = 0;
    for (int i = 0; i < 2; i++) if (m.side[i].result == 1) {
        award_koins_to_player(i, objects[level].points, i ? 2 : 5);
        show_koin_award(i, objects[level].points, i ? 2 : 5, 0x23);
        say(SND_KOINS);
    }
    if (won) save_both_profiles(2);     /* as after a fight */
    if (won == 0 && m.people == 2) { say(SND_NOTHING); tick(30); }
    tick(won ? 90 : 30);
    end_here();
    if (won) level = (level + 1) % 8; else if (level) level--;
    gamelogic_jump(6, p_might_mode);
    return -1;
}
