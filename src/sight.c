/* Test Your Sight, from Deadly Alliance: a koin hides in one of three to six jars, they change places, and the player says where it is.
   Its room, jars, animations and sounds come from that game's disc (tools/deadly_alliance.py); the rules, the times and the places
   are what its program does. What is shown over it is Deadly Alliance's too. */
#include "runtime/outlive.h"
#include "game/controller.h"
#include "game/game_info.h"
#include "game/memcard.h"
#include "game/menu.h"
#include "game/plyr.h"
#include "game/plyr_globals.h"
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
#include "input.h"
#include "might.h"
#include "minihud.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

extern char* getenv(const char*);
extern int atoi(const char*);
extern int screen_width;
extern void set_process_as_scriptable(MkProc* p), save_both_profiles(int mode), push_game_state(int state), arena_sight(SceneLights* lights), sound_of_setting(int which, float share);
extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
extern void mslSoundStop(unsigned int handle);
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
static MkFileInfo sight_file = {"tysight.ssf", 0, 0}, sight_art = {"tysight_art", 0, MK_FILE_TYPE_SECTION}, sight_moves = {"tysight_anims", 0, MK_FILE_TYPE_SECTION};
static MkFileEntry sight_table[4];
enum { ART = 0x7010E, MOVES = 0x7010F, PIC = 0x10E0000, ROOM = 0, JAR, PEASANT, SIGN, SUCCEEDED, FAILED, KOIN = 6 /* silver, then onyx */, PANEL = 8, GAMEART = 0x10005, FLAME = 0x20000 };
enum { CROWD = 2, HIT = 5, FAILURE, FAILURE2 = 8, SUCCESS = 10, SUCCESS2 = 12, STRIKES = 14, WARM, WATCH = 23, CLIPS = 26 };       /* a loop follows each FAILURE, SUCCESS and WARM */
enum { IN_JAR_KOIN = 3, IN_JAR_SKULL };         /* parts of a jar */
enum { KENSHI = 12 };       /* in global_player_data */

static int file_there = -1;
int sight_there(void) {
    if (file_there < 0) {
        const DiscFile* f = disc_file(sight_file.name);
        file_there = f != 0 && f->size >= 2000000;        /* smaller: from before tools/deadly_alliance.py kept all the pictures */
        if (f && !file_there) fprintf(stderr, "run tools/deadly_alliance.py again for the minigames\n");
    }
    return file_there;
}
static int read_table(void) {
    unsigned int head[7 + 8];
    const DiscFile* f = disc_file(sight_file.name);
    if (f == 0 || !disc_read(f, head, 0, sizeof head) || head[4] != 2) return 0;
    sight_table[0].info = &sight_file; sight_table[1].info = &sight_art; sight_table[2].info = &sight_moves;
    for (int i = 0; i < 2; i++) { sight_table[i + 1].offset = head[7 + 4 * i + 1]; sight_table[i + 1].size = head[7 + 4 * i + 2]; }
    return 1;
}

/* ---- sounds: numbers in tools/deadly_alliance.py's bank ---- */
enum { SND_ROOM = 0, SND_SWAPS, SND_CHOOSE, SND_WON, SND_LOST, SND_SKULL = 7, SND_KOIN, SND_SWAP = 10, SND_CHOSEN = 13, SND_SIGN, SND_BAD, SND_BAD2, SND_GOOD, SND_KOINS };
static void* bank;
static unsigned int say(int id) {
    enum { SURROUNDINGS = 1, ANNOUNCER = 2, EFFECTS = 3 };
    if (bank == 0) return 0;
    int which = id <= SND_CHOOSE ? SURROUNDINGS : id >= SND_SIGN && id <= SND_GOOD ? ANNOUNCER : EFFECTS;
    sound_of_setting(which, 1);
    return mslBankPlayVolPanPitch(bank, id, -1, 0x40, (id >= SND_SWAP && id < SND_CHOSEN ? 0.3f : 1) * game_settings.volume[which], 0, 1, 0);
}

/* ---- the state ---- */
typedef struct Round { int jars, ticks, swaps, sound, sway, points; } Round;      /* ticks: of one swap; sway: how long the camera takes from one side to the other, in tenths */
static const Round rounds[8] = {{3, 25, 10, 0, 0, 100}, {4, 19, 15, 1, 0, 150}, {4, 19, 30, 1, 0, 200}, {4, 14, 35, 2, 60, 250},
    {5, 14, 40, 2, 60, 300}, {5, 14, 45, 2, 40, 350}, {6, 14, 50, 2, 40, 400}, {6, 10, 55, 2, 25, 450}};
enum { NOT_YET = -1, NONE = -2 };
typedef struct Side { int in, may, choice, anim_done, watched; PlyrInfo* plyr; float x; } Side;
enum { SEE_INTRO, SEE_FRONT, SEE_SWAY, SEE_JARS };
static struct {
    Side side[2];
    int people, running, intro_done, mixing, skip_intro, see, sign, seconds, timing, set_out, warmed;
    unsigned int music;
    AnimScript* clip[CLIPS];
    MkObj *room, *jar[6];
    int koin[6], kind;           /* kind: what is won */
} m;
static const Round* now;
int sight_on(void) { return m.people != 0; }

static void rest(int ticks) { while (ticks-- > 0) { _mkproc_sleep_ticks = 1; aproc->vtbl->sleep(); } }
static MkProc* start(MkProcEntryFn fn, int pid) {
    MkProc* p = _create_mkproc_generic_bigstack(pid, 0x1F, fn, 0, 0);
    if (p) set_process_as_scriptable(p);
    return p;
}
static int chance(int n) { return n > 1 ? randu0(n) : 0; }
static float part(void) { return randu0(10000) / 10000.0f; }
static void music(int id) { if (m.music) mslSoundStop(m.music); m.music = id < 0 ? 0 : say(id); }
static int found_it(const Side* s) { return s->in && s->choice >= 0 && m.koin[s->choice]; }

/* ---- what is shown over it: Deadly Alliance's own pictures, at the places its program has ---- */
enum { OID = 0x7240, OID_SIGN, OID_RESULT /* and the next */ };
static ScreenObj* picture(int oid, int art, int x, int y, int priority) { return load_2d_pfxobj_xy(ART, oid, PIC | art, 0, x, y, priority); }
static void show_panel(void) {      /* how hard it is and what one wins */
    int x = screen_width / 2 - 190;
    char text[12];
    picture(OID, PANEL, x, 8, 0x32); picture(OID, PANEL + 1, x + 256, 8, 0x32);
    if (sight_level == 7) strcpy(text, "MAX"); else sprintf(text, "%d", sight_level + 1);
    string_left_xy(OID, 1, text, x + 247, 97, 0x30);
    if (!between_fights()) { string_left_xy(OID, 1, "0", x + 247, 50, 0x30); return; }      /* AWARD is painted on it, and the letters are only digits */
    picture(OID, KOIN + (m.kind == KOIN_ONYX), x + 180, 27, 0x31);
    sprintf(text, "%d", now->points); string_left_xy(OID, 1, text, x + 247, 50, 0x30);
}
static float p_sign(void) {         /* a button puts it away */
    m.sign = 1;
    picture(OID_SIGN, SIGN, screen_width / 2 - 238, 168, 0x20);
    say(SND_SIGN);
    hud_fade(OID_SIGN, 0, 255, 30);
    for (int i = 0; i < 150 && m.sign == 1; i++) rest(1);
    hud_fade(OID_SIGN, 255, 0, 30);
    hide_or_show_2d_obj_by_id(OID_SIGN, 1);
    m.sign = 0;
    return -1;
}
static void show_result(int i, int won) {
    picture(OID_RESULT + i, won ? SUCCEEDED : FAILED, m.people == 1 ? screen_width / 2 - 128 : i == 0 ? 64 : screen_width - 320, 386, 0x20);
}
static int may_choose(void) { return m.side[0].may || m.side[1].may; }

/* The button of each jar, from the left: the original's order, on the PS2's controller L1, square, cross, circle, triangle, R1. */
static unsigned int button_of(int jar) {
    static const unsigned int all[6] = {PAD_STYLE, PAD_1, PAD_3, PAD_4, PAD_2, PAD_THROW};
    return all[jar + (6 - now->jars) / 2];
}
static float jar_x(int jar) { return (jar - (now->jars - 1) / 2.0f) * 0.3f; }
static void show_buttons(void) {        /* one row when both hold the same, else one for each with its player's name */
    int rows = m.people == 2 && input_look(0) != input_look(1) ? 2 : 1, first = m.side[0].in ? 0 : 1;
    for (int r = 0; r < rows; r++) {
        int p = rows == 2 ? r : first, y = rows == 1 ? 65 : r ? 34 : 74;
        for (int i = 0; i < now->jars; i++) hud_button(HUD_JARS, p, button_of(i), screen_width / 2 + (int)(jar_x(i) / 0.3f * 100), y);
        if (rows == 2) string_right_xy(HUD_JARS, 5, global_player_data[m.side[p].plyr->player_index].name, screen_width / 2 - 50 * now->jars - 10, y - 6, 0x1C);
    }
}

/* ---- the camera: it always looks at one place behind the jars ---- */
static const Vec center = {0, 1.3f, 1}, front = {0, 1.3f, 3}, near_front = {0.8f, 1.3f, 2.4f}, over_jars = {0, 1.9f, 2.3f};
static void look(const Vec* at) { look_at_target((Vec*)at); add_camera_offsets(); rest(1); remove_camera_offsets(); }
static void travel(Vec from, Vec to, float seconds) {
    float a = 0, b = 0;
    set_camera_position(&from); look_at_target((Vec*)&center);
    while (!m.skip_intro) { int there = move_to_end_point(&to, &a, &b, 0, seconds); if (there) break; look(&center); }
}
/* Round the center on the shorter way, slow at both ends. */
static void swing(const Vec* to, int ticks, int see) {
    Vec p; get_camera_position(&p);
    float r0 = hypotf(p.x - center.x, p.z - center.z), r1 = hypotf(to->x - center.x, to->z - center.z), a0 = atan2f(p.x - center.x, p.z - center.z), turn = atan2f(to->x - center.x, to->z - center.z) - a0;
    if (turn > 3.14159f) turn -= 6.28319f; else if (turn < -3.14159f) turn += 6.28319f;
    for (int t = 1; t <= ticks && m.see == see && !m.skip_intro; t++) {
        float f = (float)t / ticks, s = f * f * (3 - 2 * f), a = a0 + turn * s, r = r0 + (r1 - r0) * s;
        Vec at = {center.x + sinf(a) * r, p.y + (to->y - p.y) * s, center.z + cosf(a) * r};
        set_camera_position(&at); look(&center);
    }
}
static void intro(void) {
    int which = getenv("MKD_SIGHT_CAMERA") ? atoi(getenv("MKD_SIGHT_CAMERA")) : sight_level < 6 ? sight_level : chance(6);
    static const Vec starts[5] = {{0, 1, -25}, {3, 4, 9}, {2, 1, -2}, {0, 5, 3.5f}, {2.5f, 2, 4}};
    const Vec* to = sight_level == 2 ? &near_front : &front;
    if (which > 4) which = chance(2) ? 2 : 4;
    Vec aim = which == 4 ? (Vec){0, 1.7f, 9} : center;
    set_camera_position((Vec*)&starts[which]);
    for (int i = 0; i < 30 && !m.skip_intro; i++) look(&aim);
    switch (which) {
    case 0: travel(starts[0], (Vec){0, 1.5f, -3}, 4); swing(to, 180, SEE_INTRO); break;
    case 2: swing(to, 180, SEE_INTRO); break;
    case 4:
        for (int t = 1; t <= 180 && !m.skip_intro; t++) {
            float f = t / 180.0f, s = f * f * (3 - 2 * f);
            Vec at = {starts[4].x + (to->x - starts[4].x) * s, starts[4].y + (to->y - starts[4].y) * s, starts[4].z + (to->z - starts[4].z) * s};
            Vec see = {aim.x, aim.y + (center.y - aim.y) * s, aim.z + (center.z - aim.z) * s};
            set_camera_position(&at);
            if (hypotf(at.x - see.x, at.z - see.z) < 0.6f) see.z = at.z - 0.6f;       /* never straight down as the one passes the other */
            look(&see);
        }
        break;
    default: travel(starts[which], *to, 3);
    }
    set_camera_position((Vec*)to);
    m.skip_intro = 0;
}
static float p_sight_camera(void) {
    m.see = SEE_INTRO;
    intro();
    m.intro_done = 1;
    for (int was = SEE_INTRO, side = 1; ; ) {
        if (m.see == SEE_SWAY) { swing(&(Vec){1.148f * side, 1.3f, 2.772f}, now->sway * 6, SEE_SWAY); side = -side; was = SEE_SWAY; continue; }
        if (m.see != was) { was = m.see; swing(was == SEE_JARS ? &over_jars : &front, was == SEE_JARS ? 60 : 120, was); continue; }
        look(&center);
    }
    return -1;
}

/* ---- the fighters ---- */
static void move_to(int clip, int flags, float blend) { transition_to_anim_script(plyr_anim_pdata, m.clip[clip], flags, blend); plyr_anim_pdata->step = 1; rest(1); }
static void until_end(int before) { while (plyr_anim_pdata->frame < plyr_anim_pdata->high_frame - before) rest(1); }
static void wait_on(void) { move_to(WARM + 3 + 2 * chance(3), 1, 0.05f); }     /* the loop of the second, third or fourth */
static Side* own_side(void) { return &m.side[plyr_pdata->plyr_num]; }
static float stay(void) { for (;;) rest(1); return -1; }

static float p_warm_up(void) {
    Side* s = own_side();
    int which, other;
    plyr_obj->pos.value.x = s->x; plyr_obj->pos.value.z = 0.5f; plyr_obj->ang.y = m.people == 1 ? 0 : s->x < 0 ? 0.3927f : -0.3927f;
    set_root_and_obj_movement_weights(plyr_anim_pdata, 0, 1);
    /* the ground under its feet, and hair and clothes that hang, as p_plyr_start does it */
    FighterRuntimeData* runtime = plyr_pdata->runtime_data;
    other = plyr_pdata->plyr_info->flags_14_bits.alternate_costume;
    unsigned int script = other ? runtime->alternate_start_script : runtime->primary_start_script;
    plyr_obj->ground_colls = other ? runtime->alternate_ground_collision : runtime->primary_ground_collision;
    if (script) { cmdscript_setup_execution(plyr_pdata->cmo, script); cmdscript_execute(plyr_pdata->cmo); }
    do which = 1 + chance(4); while (which == m.warmed);       /* not what the other one does */
    m.warmed = which; which--;
    set_anim_script(plyr_anim_pdata, m.clip[WARM + 2 * which + 1], 0x20); plyr_anim_pdata->step = 1;
    xfer_proc(plyr_anim_proc, p_animate);
    rest(1);
    move_to(WARM + 2 * which, 3, 0.05f); until_end(10);
    move_to(WARM + 2 * which + 1, 1, 0.05f);
    return stay();
}
static float p_watch(void) {
    if (plyr_pdata->plyr_info->player_index == KENSHI && m.mixing) {       /* who does not see them, and listens until it is time to choose */
        move_to(WATCH + 1, 1, 0.05f); plyr_anim_pdata->step = 0.5f + part() * 0.5f;
        return stay();
    }
    int other = m.side[own_side() == &m.side[0]].watched, which;
    do which = 1 + chance(2); while (which == other);
    own_side()->watched = which;
    move_to(which == 1 ? WATCH : WATCH + 2, 1, 0.05f);
    plyr_anim_pdata->step = which == 1 ? 0.25f + part() * 0.25f : 0.45f + part() * 0.5f;
    return stay();
}
static float p_chose(void) { until_end(10); wait_on(); return stay(); }
static float p_struck(void) {
    move_to(HIT, 3, 0.33f); plyr_anim_pdata->step = 0.7f;
    random_voice(4);
    until_end(5);
    move_to(FAILURE, 3, 0.05f); until_end(10);
    move_to(FAILURE + 1, 1, 0.05f);
    own_side()->anim_done = 1;
    return stay();
}
static float p_result(void) {
    Side *s = own_side(), *other = &m.side[s == &m.side[0]];
    int i = s == &m.side[1];
    if (found_it(s)) {
        int which = m.people == 2 && !found_it(other) && sight_level >= 2 ? chance(5) : chance(2);      /* the others: a blow for the one who did not see it */
        show_result(i, 1);
        if (which < 2) {
            move_to(which ? SUCCESS2 : SUCCESS, 3, 0.05f);
            plyr_anim_pdata->step = (which ? 0.35f : 0.25f) + part() * 0.5f;
        } else {
            move_to(STRIKES, 3, 0.05f); plyr_anim_pdata->step = 0.8f;
            while (plyr_anim_pdata->frame < 30) rest(1);
            if (other->plyr->idle_proc) xfer_proc(other->plyr->idle_proc, p_struck);
        }
        until_end(10);
        wait_on();
    } else {
        int which = chance(2) ? FAILURE : FAILURE2;
        show_result(i, 0);
        move_to(which, 3, 0.05f); until_end(10);
        move_to(which + 1, 1, 0.05f);
    }
    s->anim_done = 1;
    return stay();
}
static void both_do(MkProcEntryFn fn) { for (int i = 0; i < 2; i++) if (m.side[i].in && m.side[i].plyr->idle_proc) xfer_proc(m.side[i].plyr->idle_proc, fn); }

/* ---- the jars ---- */
static void show_part(MkObj* o, int id, int on) { MkSobj* p = o ? obj_find_sobj_by_id(o, id) : 0; if (p) { if (on) unhide_sobj(p); else hide_sobj(p); } }
static void build_jars(void) {
    for (int i = 0; i < now->jars; i++) {
        MkObj* o = m.jar[i] = load_model_from_slot(ART, PIC | JAR, 0xD);
        if (o == 0) continue;
        obj_create_sobjs(o);
        o->pos.value.x = jar_x(i); o->pos.value.y = 1.03f; o->pos.value.z = 1.25f;
        o->flags.gravity_enabled = 1; o->light_flags = 8;
        show_part(o, IN_JAR_KOIN, 0); show_part(o, IN_JAR_SKULL, 0);
        unhide_obj(o);
    }
    m.koin[chance(now->jars)] = 1;
}
/* Two neighbours, half round each other. */
static void swap(int left) {
    MkObj *a = m.jar[left], *b = m.jar[left + 1];
    if (a == 0 || b == 0) return;
    float x = (a->pos.value.x + b->pos.value.x) / 2, z = (a->pos.value.z + b->pos.value.z) / 2, r = (b->pos.value.x - a->pos.value.x) / 2, way = chance(2) ? 1 : -1;
    for (int t = 0; t <= now->ticks; t++) {
        float turn = way * 3.14159f * t / now->ticks - 1.5708f, dx = sinf(turn) * r, dz = cosf(turn) * r;
        a->pos.value.x = x + dx; a->pos.value.z = z + dz; b->pos.value.x = x - dx; b->pos.value.z = z - dz;
        rest(1);
    }
    m.jar[left] = b; m.jar[left + 1] = a;
    int k = m.koin[left]; m.koin[left] = m.koin[left + 1]; m.koin[left + 1] = k;
}

/* ---- the room ---- */
static float p_peasant(void) {      /* one of three ways to cheer, then another */
    static const float places[12][4] = {{-3.47f, 0, -6.93f, 0.393f}, {-4.7f, 0, -5.9f, 0.517f}, {-7.05f, 0, -2.94f, 1.987f}, {-7.39f, 0, 1.68f, 1.834f}, {-6.43f, 0, 2.98f, 2.035f}, {-3.33f, 0, 6.43f, 2.621f},
        {1.72f, 0, 6.43f, 3.405f}, {6, 0, 3.41f, 4.105f}, {7.29f, 0, 2.31f, 4.195f}, {7.4f, 0, -0.1f, 4.772f}, {5.52f, 0, -5.13f, 5.343f}, {2.72f, 0, -7.24f, 5.703f}};
    int i = aproc->pid - 0x7120;
    MkObj* o = load_model_from_slot(ART, PIC | PEASANT, 0xD);
    if (o == 0) return -1;
    obj_create_sobjs(o);
    o->pos.value.x = places[i][0]; o->pos.value.y = places[i][1]; o->pos.value.z = places[i][2]; o->ang.y = places[i][3];
    o->flags.gravity_enabled = 1; o->flags.rotation_enabled = 1;
    insert_fgnd_mkobj(o); o->light_flags = 0x400;
    unhide_obj(o);
    AnimPdata* a = animate_obj(o, m.clip[CROWD + chance(3)], ladder_piece_bones, 0, 0, 0.25f, 0);
    if (a == 0) return -1;
    a->frame = chance(20);
    for (;;) {
        rest(1);
        if (a->frame >= a->high_frame - 10) { transition_to_anim_script(a, m.clip[CROWD + chance(3)], 1, 0.025f); a->step = 0.25f; }
    }
    return -1;
}
static void build_room(void) {
    static char *const holders[3] = {"tys_fire_ph_A", "tys_fire_ph_B", "tys_fire_ph_C"};
    m.room = load_model_from_slot(ART, PIC | ROOM, 0xD);
    if (m.room == 0) return;
    m.room->light_flags = 0;
    obj_create_sobjs(m.room);
    for (int i = 0; i < 11; i++) {      /* the flames: this game has the same ones */
        MkSobj* fire = obj_find_sobj_by_id(m.room, 1 + i);
        AniTextureControl* c = fire && fire->atomic ? attach_wiff_to_atomic_material(GAMEART, FLAME, fire->atomic, holders[i % 3]) : 0;
        if (c) { set_ani_texture_framerate(c, 0.5f); set_ani_texture_frame(c, (int[]){0, 8, 4, 12, 0, 8, 4, 12, 0, 8, 4}[i]); }
    }
    MkSobj* water = obj_find_sobj_by_id(m.room, 13);
    if (water && water->atomic) for (int i = 0; i < water->atomic->geometry->matList.numMaterials; i++)
        material_start_uv_scroll(m.room, water->atomic->geometry->matList.materials[i], 0.002f, 0.001f, 0.0015f, 0.00075f);
    unhide_obj(m.room);
}

/* ---- buttons ---- */
static float p_buttons(void) {      /* goes on while everything else stands still */
    unsigned int does[2] = {0, 0};
    for (int i = 0; i < 2; i++) if (m.side[i].in) does[i] = hud_pressed(m.side[i].plyr);
    if (hud_paused()) return 1;
    if ((does[0] | does[1]) & PAD_START && m.running) { native_pause_menu(m.side[does[0] & PAD_START ? 0 : 1].plyr); return 1; }
    for (int i = 0; i < 2; i++) if (m.side[i].in) {
        Side* s = &m.side[i];
        if (does[i] & (PAD_1 | PAD_2 | PAD_3 | PAD_4)) { if (!m.intro_done) m.skip_intro = 1; else if (m.sign) m.sign = 2; }
        for (int jar = 0; s->may && jar < now->jars; jar++) if (does[i] & button_of(jar)) {
            s->may = 0; s->choice = jar; say(SND_CHOSEN);
            if (s->plyr->idle_proc) xfer_proc(s->plyr->idle_proc, p_chose);
        }
    }
    return 1;
}

static void bank_here(void* r) {}
float p_sight_mode(void) {
    static struct { void (*callback)(void*); int status; void* result; } response;
    extern void mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
    int between = between_fights();
    turn_controllers_off();
    if (!read_table()) { gamelogic_jump(between ? 1 : 6, between ? p_gamelogic : (MainProcEntryFn)p_main_menu); return -1; }
    memset(&m, 0, sizeof m);
    if (between) sight_level = between_level(1);
    m.kind = chance(2) ? KOIN_ONYX : KOIN_SILVER;
    if (getenv("MKD_SIGHT")) sight_level = atoi(getenv("MKD_SIGHT")) & 7;
    now = &rounds[sight_level];
    PlyrInfo* players = g_game_info.players;
    int in[2] = {players[0].player_state != 0, players[1].player_state != 0};
    if (between) for (int i = 0; i < 2; i++) in[i] = between_in(i);       /* and not the one the computer plays */
    if (!in[0] && !in[1]) in[0] = 1;
    m.people = in[0] + in[1];
    for (int i = 0; i < 2; i++) { m.side[i].in = in[i]; m.side[i].plyr = &players[i]; m.side[i].choice = in[i] ? NOT_YET : NONE; m.side[i].x = m.people == 1 ? 0 : i ? 0.6f : -0.6f; }
    set_section_memory_scheme(0);
    push_game_state(0x11);
    turn_camera_on();
    load_ssf(gameart_file_table);
    load_art_section_language(GAMEART, &sec_fightingart);
    hud_load(); load_font(0); load_font(3);
    set_process_as_scriptable(aproc);
    set_game_switch_maps();
    for (int i = 0; i < 2; i++) if (in[i]) {
        create_player(i, &players[i]);
        if (players[i].mirror_a == 0) { gamelogic_jump(6, p_main_menu); return -1; }
        players[i].mirror_a->pos.value.x = m.side[i].x; players[i].mirror_a->pos.value.z = 0.5f;
    }
    setup_sound_banks(2);       /* what a fight has: the fighters' voices, and the pause menu's sounds */
    wait_for_sound_banks_to_load();
    response.callback = bank_here;
    mslBankLoadAsync(0, 0, "tysight.msb", &response); bank = response.result;
    load_ssf(sight_table);
    load_art_section(ART, &sight_art);
    add_anim_section_async(MOVES, &sight_moves, m.clip, 0, 1);
    preload_screen_data(get_pause_menu_name(), get_pause_menu_ssh());
    arena_sight(stage_lights());
    build_room();
    build_jars();
    for (int i = 0; i < 12; i++) start(p_peasant, 0x7120 + i);
    both_do(p_warm_up);
    MkProc* buttons = _create_mkproc_generic_bigstack(0x7101, 0x1F, p_buttons, 0, 0);
    if (buttons) buttons->flags_bits.skip_if_paused = 1;
    xfer_camera(p_sight_camera, 1);
    fade_from_black(20, 0);
    rest(30);
    music(SND_ROOM); m.running = 1;
    while (!m.intro_done) rest(1);

    show_panel();
    start(p_sign, 0x7102);
    hud_fade(OID, 0, 255, 30);
    rest(30);
    while (m.sign) rest(1);
    rest(20);
    for (int i = 0; i < now->jars; i++) { show_part(m.jar[i], m.koin[i] ? IN_JAR_KOIN : IN_JAR_SKULL, 1); say(m.koin[i] ? SND_KOIN : SND_SKULL); rest(15); }
    rest(150);
    for (int i = 0; i < now->jars; i++) { show_part(m.jar[i], IN_JAR_KOIN, 0); show_part(m.jar[i], IN_JAR_SKULL, 0); }

    hud_fade(OID, 255, 0, 30); hide_or_show_2d_obj_by_id(OID, 1);

    m.mixing = 1;
    both_do(p_watch);
    m.see = now->sway ? SEE_SWAY : m.see;
    music(SND_SWAPS);
    for (int i = 0; i < now->swaps; i++) { say(SND_SWAP + now->sound); swap(chance(now->jars - 1)); rest(2); }
    m.see = SEE_FRONT;
    rest(120);

    m.mixing = 0;
    both_do(p_watch);
    music(SND_CHOOSE);
    m.see = SEE_JARS;
    rest(30);
    show_buttons();
    hud_fade(HUD_JARS, 0, 255, 30);
    for (int i = 0; i < 2; i++) m.side[i].may = m.side[i].in;
    for (int left = 5 * 60; left > 0 && may_choose(); left--) {
        const char* pick = getenv("MKD_SIGHT_PICK");       /* for tests: 1 right or 0 wrong, for each player */
        for (int i = 0; pick && left == 200 && i < 2 && pick[i]; i++) for (int k = 0; k < now->jars; k++) if (m.side[i].in && m.koin[k] == pick[i] - '0') m.side[i].choice = k, m.side[i].may = 0;
        if (left % 60 == 0) hud_clock(left / 60); rest(1); }
    for (int i = 0; i < 2; i++) m.side[i].may = 0;
    if (getenv("MKD_SIGHT_SAY")) printf("koins %d%d%d%d%d%d, chosen %d and %d\n", m.koin[0], m.koin[1], m.koin[2], m.koin[3], m.koin[4], m.koin[5], m.side[0].choice, m.side[1].choice);
    hud_clock(-1);
    music(-1);
    m.see = SEE_FRONT;
    for (int i = 0; i < 2; i++) if (m.side[i].in && m.side[i].choice < 0 && m.side[i].plyr->idle_proc) xfer_proc(m.side[i].plyr->idle_proc, p_chose);
    hud_fade(HUD_JARS, 255, 0, 30);
    del_string_obj_by_id(HUD_JARS);
    for (int i = 0; i < now->jars; i++) if (m.koin[i]) show_part(m.jar[i], IN_JAR_KOIN, 1);
    say(SND_KOIN);
    int won = found_it(&m.side[0]) + found_it(&m.side[1]);
    unsigned int last = say(won ? SND_WON : SND_LOST), voice = say(won ? SND_GOOD : chance(3) ? SND_BAD : SND_BAD2);
    both_do(p_result);
    for (int i = 0; i < 300 && !((!m.side[0].in || m.side[0].anim_done) && (!m.side[1].in || m.side[1].anim_done)); i++) rest(1);
    rest(60);
    for (int i = 1; i <= 20; i++) { for (int k = 0; k < 2; k++) pfx_2d_obj_set_alpha_by_id(OID_RESULT + k, 255 - 255 * i / 20); rest(1); }
    if (won) sight_level = (sight_level + 1) % 8; else if (sight_level) sight_level--;
    if (between) between_keep(1, sight_level);
    for (int i = 0; i < 2; i++) if (between && found_it(&m.side[i])) {
        award_koins_to_player(i, now->points, m.kind);
        show_koin_award(i, now->points, m.kind, 0x23);
        say(SND_KOINS);
    }
    if (between) save_both_profiles(2);     /* as after a fight */
    rest(won && between ? 90 : 30);
    hud_hear_out(voice); hud_hear_out(last);
    fade_to_black(10, 1);
    snd_stop_all();
    pause_procs(0);
    if (between) gamelogic_jump(1, p_gamelogic); else gamelogic_jump(6, p_sight_mode);
    return -1;
}
