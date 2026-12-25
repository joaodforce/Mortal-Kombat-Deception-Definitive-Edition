/* Loads an arena the way the game does (load_background): the scenery, its data
   table, its lights, and the script that sets the scene. */
#include "runtime/light.h"
#include "assets.h"
#include "outfits.h"
#ifndef _WIN32
#include <dlfcn.h>
#endif
#include "runtime/wide.h"
#include "runtime/mk_cmdscript.h"
#include "game/bgnd.h"
#include "runtime/script_functions.h"
#include "runtime/mk_struct.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_pebble.h"
#include "game/game_info.h"
#include "game/bgnd_types.h"
#include "platform/display.h"
#include "platform/fog.h"
#include "runtime/cam.h"
#include "rw/rwengine.h"
#include "rw/rpmatfx.h"
#include "rw/rphanim.h"
#include "rw/rpskin.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void mk_chess_init_bgnd_for_fight_mode(void);
extern void load_background_anims(const char* name, unsigned int arena);
typedef uint32_t Ref;       /* an address inside a script's tables */

/* The same tables as BgndDataTable, BgndMisc and LightDef, with 32-bit addresses. */
typedef struct ArenaTable {
    Ref art_name; float near_clip, far_clip, fog[4], fog_density, fog_distance; int fog_on; float back[4];
    int sound[4], music[5]; Ref music_start, music_end; uint32_t load_script, pad68[2], flags70; Ref obstacles; uint32_t pad78[4], flags88;
    Ref sky_name; float far_clip2; Ref field_94, anims, effects; uint32_t camera_setup, camera_ended; Ref levels;
} ArenaTable;
typedef struct ArenaLevel {
    float ground; uint32_t enter_script, fatality_script; float start[2][2][3], beetles[3];
    Ref lights_bgnd, lights_spec, lights_plyr; float shadow_strength, shadow_light[3]; uint32_t script; float mirror_plane;
} ArenaLevel;
typedef struct Light { int type; Ref callback; int flags; float color[4], angles[3]; } Light;
_Static_assert(sizeof(ArenaTable) == 0xAC && sizeof(ArenaLevel) == 0x6C, "arena tables");

void* game_alloc_in(int pool, size_t size);
static int level_count, in_konquest;
void arena_none(SceneLights* lights, float light);
extern RwMatrix* camera_mat;
static SceneModel* list;
static RpAtomic** atomics;
static MkObj** owners;
static unsigned int* lives;             /* each owner's instance number; it changes when the object is destroyed */
static unsigned char* own_file;
static int count;
static SceneLights skinned_lights;   /* what flags and bodies are lit by */
static SceneLights struck_lights;    /* what is to be broken in Test Your Might */
static int in_might;
static ArenaTable* table;
static ArenaLevel* level;
static SceneLights* scene_lights;

/* The lamp that throws the fighters' shadows; arena scripts may move it (shadow.c in the game). */
RwMatrix ShadowDirectionMatrix;
float ShadowStrength;
static int is_trail(const RwTexture* t) { size_t n = t ? strlen(t->name) : 0; return n > 6 && !strcasecmp(t->name + n - 6, "_trail"); }

int UpdateShadowCameraLightSource(const float* angles) {
    YXZ_angles_to_MKMATRIX((const Vec*)angles, &ShadowDirectionMatrix);
    return 1;
}
uint32_t shadow_info[135];       /* g_game_info as the scripts see it */
extern ScriptSlot* native_load_script(int slot_index, const void* data, unsigned int size);
extern RwMatrix camera_facing_matrix_ay;
extern void start_uv_scroll_proc(void);
extern struct UvScrollControl* material_start_uv_scroll(MkObj* owner, RpMaterial* material, float u1, float v1, float u2, float v2);
extern void initialize_bgnd_collisions(BgndDataTable* background);
extern int native_missing_ok;
extern const MkFileEntry* stage_file(const char* name, const unsigned int* head);
extern void pose_mesh(const RpAtomic* atomic), stage_begin(const char* name);

/* The PS2 disc's scripts number the game's functions a little differently from the
   GameCube source's table. tools/script_map.py learned these steps from both discs. */
void number_functions_as_ps2(void) {
    static const int steps[][2] = {{303, 2}, {541, 3}, {611, 4}, {1100, 8}, {1375, 9}, {1427, 10}, {1481, 11}, {1513, 12}, {1570, 13}, {1636, 14}};
    static int done;
    int by = 0, s = 0;
#ifndef MKD_PS2
    return;      /* the GameCube's own scripts use the source's numbers */
#endif
    if (done++) return;
    {   /* the one special move whose script has another number on the PS2 disc: Shujinko's bicycle kick (compared for every fighter) */
        extern unsigned int scan_shujinko_4[];
        scan_shujinko_4[8] = 0x22;
    }
    ScriptEntryFn others[16]; int count = 0;        /* the PS2 lacks these; Goro's and Shao Kahn's scripts have them at the end (tools/bosses.py) */
    for (int n = 1; n + by <= number_of_script_functions; n++) {
        while (s < 10 && steps[s][0] <= n) for (int to = steps[s++][1]; by < to; by++) others[count++] = script_callable_function_table[n + by - 1];
        if (n + by <= number_of_script_functions) script_callable_function_table[n - 1] = script_callable_function_table[n + by - 1];
    }
    for (int i = 0; i < count; i++) script_callable_function_table[number_of_script_functions - count + i] = others[i];
}

void native_script_trace(ScriptSlot* slot, const char* function, unsigned int id, ScriptRawArgs* args) {
    if (getenv("MKD_RAN")) {     /* only the first call of each */
        static char* seen[4096]; static int n;
        int i = 0;
        extern int exec_tick_ctr;
        while (i < n && strcmp(seen[i], function)) i++;
        if (i == n && n < 4096) { seen[n++] = strdup(function); printf("ran %d %s\n", exec_tick_ctr, function); }
    }
    extern int exec_tick_ctr;
    const char* since = getenv("MKD_SCRIPT");       /* from this tick on */
    if (since == 0 || exec_tick_ctr < atoi(since)) return;
    const char* name = 0;
#ifndef _WIN32
    Dl_info info = {0};
    if (dladdr((void*)script_callable_function_table[id], &info)) name = info.dli_sname;
#endif
    printf("script %d %s: %s %u (", exec_tick_ctr, function, name ? name : "?", id + 1);
    for (unsigned int i = 0; i < (args->header & 0xFFFF); i++) printf(" %d/%.4g", args->slots[i].i, args->slots[i].f);
    printf(" )\n");
}

/* Scripts read and write g_game_info by its 32-bit layout, so they get a copy of it in that layout: refreshed before
   they look, and what they changed is carried back. */
#define PLAYER_FIELDS(at, p) \
    F(at + 0x00, p.pad_index) F(at + 0x04, p.plyr_num) F(at + 0x08, p.player_state) F(at + 0x0C, p.life) F(at + 0x10, p.max_life) \
    F(at + 0x14, p.field_14) F(at + 0x40, p.field_40) F(at + 0x44, p.field_44) F(at + 0x48, p.field_48) \
    F(at + 0x54, p.player_index) F(at + 0x58, p.pdata) F(at + 0x5C, p.mirror_a) F(at + 0x60, p.mirror_b) \
    F(at + 0x64, p.idle_proc) F(at + 0x68, p.field_68)
#define FIELDS \
    F(0x00, flags_word) F(0x04, feature_flags_word) F(0x08, field_08) F(0x18, bgnd_id) F(0x20, cmdscript) \
    F(0x24, bgnd_cycle_index) F(0x2C, bgnd_obj) F(0x30, sky) F(0x38, impact_vector.x) F(0x3C, impact_vector.y) F(0x40, impact_vector.z) \
    F(0x4C, player_objects[0]) F(0x50, player_objects[1]) F(0x54, collision_player_side) F(0x58, collision_player_pdata) \
    F(0x5C, collision_event_id) F(0x60, displayed_items) F(0x64, pickup_items) F(0x68, wall_hider) F(0x6C, camera_proc) \
    F(0x70, camera_proc_instance) F(0x74, field_74) F(0x78, next_placement_id) \
    F(0x7C, bgnd_timer_ticks[0]) F(0x80, bgnd_timer_ticks[1]) F(0x84, bgnd_timer_ticks[2]) \
    F(0x88, bgnd_timer_limits[0]) F(0x8C, bgnd_timer_limits[1]) F(0x90, bgnd_timer_limits[2]) F(0x94, npc_list) F(0x98, crack_count) \
    PLAYER_FIELDS(0xA4, plyr0) PLAYER_FIELDS(0x110, plyr1) \
    F(0x1F8, assigned_player_count) F(0x1FC, field_1FC) F(0x200, field_200) F(0x204, round_timer) F(0x208, elapsed_seconds) F(0x20C, play_seconds)
static const struct { unsigned short at, pointer; void* field; } shared[] = {
#define F(offset, name) {(offset) / 4, sizeof(g_game_info.name) == 8, &g_game_info.name},
    FIELDS
#undef F
};
static uint32_t told[135];
enum { SHARED = sizeof shared / sizeof *shared };

uint32_t player_as_told(const PlyrInfo* p) {
    if (p == &g_game_info.plyr0) return (uint32_t)(uintptr_t)&shadow_info[0xA4 / 4];
    if (p == &g_game_info.plyr1) return (uint32_t)(uintptr_t)&shadow_info[0x110 / 4];
    return 0;
}

void tell_scripts(void) {
    if (table == 0) return;
    if (g_game_info.active_level >= 0 && g_game_info.active_level < level_count) level = (ArenaLevel*)WIDE(table->levels) + g_game_info.active_level;
    for (int i = 0; i < SHARED; i++) memcpy(&shadow_info[shared[i].at], shared[i].field, 4);     /* the low half is a script's pointer */
    shadow_info[0x0C / 4] = (uint32_t)(uintptr_t)table;
    shadow_info[0x10 / 4] = (uint32_t)(uintptr_t)level;
    shadow_info[0x1C / 4] = g_game_info.active_level;
    shadow_info[0x44 / 4] = player_as_told(g_game_info.active_player);
    shadow_info[0x48 / 4] = player_as_told(g_game_info.collision_player_info);
    memcpy(&shadow_info[0x34 / 4], &level->ground, 4);
    memcpy(told, shadow_info, sizeof told);
}

/* What a script wrote since it was last told. */
void hear_scripts(void) {
    extern void hear_fatality_state(void);
    hear_fatality_state();
    if (table == 0) return;
    for (int i = 0; i < SHARED; i++) {
        uint32_t now = shadow_info[shared[i].at];
        if (now == told[shared[i].at]) continue;
        if (getenv("MKD_SCRIPT")) printf("a script set g_game_info %x to %x\n", shared[i].at * 4, now);
        if (shared[i].pointer) *(void**)shared[i].field = WIDE(now); else memcpy(shared[i].field, &now, 4);
        told[shared[i].at] = now;
    }
    if (shadow_info[0x1C / 4] != told[0x1C / 4]) told[0x1C / 4] = g_game_info.active_level = shadow_info[0x1C / 4];
}

/* A script has run into something that is not an instruction. */
void native_script_lost(ScriptSlot* slot, CmdScript* cs) {
    fprintf(stderr, "script lost: %s of slot %d (running slot %d), word %ld of %ld, depth %ld:", cs->func_name, cs->mko->slot_index, slot->slot_index,
            (long)(cs->prev_pc - slot->bytecode), (long)(slot->bytecode_end - slot->bytecode), (long)(cs->stack_sp - cs->stack_mem));
    for (int i = -24; i < 8; i++) fprintf(stderr, " %x", cs->prev_pc[i]);
    fprintf(stderr, "\n");
    abort();
}

static void run_script(unsigned int function) {
    CmdScript* before = active_cmdscript;
    if (function == 0) return;
    tell_scripts();
    active_cmdscript = &global_script_interpreter;
    cmdscript_setup_execution(g_game_info.cmdscript, function);
    cmdscript_execute(g_game_info.cmdscript);
    active_cmdscript = before;
}

static RwFrame* find_skeleton(RwFrame* frame, void* found) {
    if (*(RpHAnimHierarchy**)found == 0) *(RpHAnimHierarchy**)found = RpHAnimFrameGetHierarchy(frame);
    if (*(RpHAnimHierarchy**)found == 0) RwFrameForAllChildren(frame, find_skeleton, found);
    return frame;
}

/* A realm's painted colours in the GameCube's files are at half the PS2's strength (compared part by part in every realm). */
static void raise_colors(NativeMesh* mesh) {
    for (unsigned i = 0; i < mesh->vertex_count; i++) for (int k = 0; k < 2 + mesh->halved; k++) {
        int c = mesh->vertices[i].color[k] * 2;
        mesh->vertices[i].color[k] = c > 255 ? 255 : c;
    }
    mesh->halved = 0;
}

int fighters_light;     /* the next model is a fighter's: lit with them, not with the arena */
static RpAtomic* add_atomic(RpAtomic* atomic, void* none) {
    SceneModel* m;
    list = realloc(list, (count + 1) * sizeof *list);
    atomics = realloc(atomics, (count + 1) * sizeof *atomics);
    atomics[count] = atomic;
    m = &list[count++];
    memset(m, 0, sizeof *m);
    m->mesh = native_mesh(atomic->geometry);
    m->materials = read_materials(atomic->geometry, &m->material_count);
    m->scenery = 1;
    m->two_sided = 1;   /* PS2 strips have no reliable winding: that console never hides back faces */
    RpSkin* skin = RpSkinGeometryGetSkin(atomic->geometry);
    if (skin) {     /* drawn as fighters are, from bones */
        m->scenery = 0;
        m->bone_count = skin->numBones;
        m->bones = calloc(m->bone_count, sizeof *m->bones);
        m->lights = m->usual_lights = fighters_light || in_konquest ? 0 : &skinned_lights;
    } else if (fighters_light) {    /* one bone that stays put */
        m->scenery = 0;
        m->bone_count = 1;
        m->bones = calloc(1, sizeof *m->bones);
        for (int k = 0; k < 4; k++) m->bones[0][k][k] = 1;
    }
    if (getenv("MKD_VERBOSE"))
        printf("part %3d flags %08x object %02x geometry %08x vertices %5u triangles %5u materials %d at %.2f %.2f %.2f\n", count - 1,
               MK_ATOMIC_PLUGIN(atomic)->flags, atomic->object.flags, atomic->geometry->flags, m->mesh->vertex_count,
               m->mesh->index_count / 3, m->material_count, RwFrameGetLTM(atomic->object.parent)->pos.x,
               RwFrameGetLTM(atomic->object.parent)->pos.y, RwFrameGetLTM(atomic->object.parent)->pos.z);
    return atomic;
}

static int racing;             /* it is one of Motor Kombat's tracks: their painted colours have 255 as full strength */
/* Boned models with their light painted on them, such as Deadly Alliance's tornado and what lies on Motor Kombat's tracks, are drawn like the scenery around them. */
static int painted_thing(const MkObj* o) { return o->oid == 0x3039 || (racing && o->oid >= 0x7340 && o->oid < 0x7480); }
static void pose_painted(SceneModel* m) {
    NativeMesh* mesh = m->mesh;
    if (mesh->rest == 0) { mesh->rest = malloc(mesh->vertex_count * sizeof *mesh->rest); memcpy(mesh->rest, mesh->vertices, mesh->vertex_count * sizeof *mesh->rest); }
    for (unsigned int i = 0; i < mesh->vertex_count; i++) {
        const NativeVertex* v = &mesh->rest[i];
        float to[3] = {0};
        float share[4] = {v->weight[0], v->weight[1], v->weight[2], 1 - v->weight[0] - v->weight[1] - v->weight[2]};      /* some hang on four bones; without the fourth they shrank towards the middle */
        for (int b = 0; b < 4; b++) if (share[b] > 0.0001f && v->bone[b] < m->bone_count) {
            const float (*at)[4] = (const float (*)[4])m->bones[v->bone[b]];
            for (int k = 0; k < 3; k++) to[k] += share[b] * (at[0][k] * v->pos[0] + at[1][k] * v->pos[1] + at[2][k] * v->pos[2] + at[3][k]);
        }
        memcpy(mesh->vertices[i].pos, to, sizeof to);
    }
    mesh->moved = 1; m->scenery = 1;
}
/* The people in a stage stand in the lamps of its scenery. */
void people_in_scenery(void) {
    memcpy(skinned_lights.ambient, scene_lights->scenery_ambient, sizeof skinned_lights.ambient);
    memcpy(skinned_lights.dir, scene_lights->scenery_dir, sizeof skinned_lights.dir); memcpy(skinned_lights.color, scene_lights->scenery_color, sizeof skinned_lights.color);
    memcpy(skinned_lights.shine_dir, skinned_lights.dir[0], sizeof skinned_lights.shine_dir);
}

static RwFrame* list_frames(RwFrame* f, void* depth) {
    const RwMatrix *m = &f->modelling, *l = RwFrameGetLTM(f);
    printf("frame %*s at %.2f %.2f %.2f world %.2f %.2f %.2f skeleton %d\n", (int)(intptr_t)depth, "", m->pos.x, m->pos.y, m->pos.z, l->pos.x, l->pos.y, l->pos.z, RpHAnimFrameGetHierarchy(f) != 0);
    RwFrameForAllChildren(f, list_frames, (char*)depth + 2);
    return f;
}

/* Pictures that move by themselves, as water does: the model's file says how fast. */
static RpAtomic* start_moving(RpAtomic* atomic, void* owner) {
    RpGeometry* g = atomic->geometry;
    int kind = MK_ATOMIC_PLUGIN(atomic)->pipeline_type;
    for (int i = 0; i < g->matList.numMaterials; i++) {
        RpMaterial* m = g->matList.materials[i];
        MkmaterialPluginData* plug = MK_MATERIAL_PLUGIN(m);
        MkmaterialUvScroll* by = plug->vec4;
        int own = plug->pipeline_type;
        if (by == 0 || !(plug->flags & 0x10000000)) continue;
        if (getenv("MKD_MOVING")) printf("moves: %s %x %x by %g %g %g %g\n", m->texture ? m->texture->name : "-", kind, own, by->u1, by->v1, by->u2, by->v2);
        material_start_uv_scroll(owner, m, by->u1, by->v1, by->u2, by->v2);
    }
    return atomic;
}

MkObj* add_scene_object(RpClump* clump, int type) {
    MkObj* object;
    int first = count;
    if (clump == 0) return 0;
    if (getenv("MKD_FRAMES") && type >= 0xC000) list_frames(clump->object.parent, 0);
    object = get_mkobj(type, clump);
    MK_CLUMP_PLUGIN(clump)->owner = object;
    RpClumpForAllAtomics(clump, add_atomic, 0);
    RpClumpForAllAtomics(clump, start_moving, object);
    owners = realloc(owners, count * sizeof *owners);
    lives = realloc(lives, count * sizeof *lives);
    for (int i = first; i < count; i++) { owners[i] = object; lives[i] = object->hdr.instance; list[i].put_away = in_konquest && type == 0xA00D && !getenv("MKD_ALLITEMS"); }     /* Konquest's chests and items are drawn from when the game lists them: all houses stand in one place, each with its own */
    return object;
}

/* Drops the parts whose object the game has destroyed. */
static void forget_dead(void) {
    int kept = 0;
    for (int i = 0; i < count; i++) {
        if (owners[i]->hdr.instance != lives[i]) { free(list[i].materials); free(list[i].bones); free(list[i].copies); continue; }
        list[kept] = list[i]; atomics[kept] = atomics[i]; owners[kept] = owners[i]; lives[kept++] = lives[i];
    }
    count = kept;
}

static MkObj* load_object(const char* name, int type) { return add_scene_object(load_model(name), type); }

/* Lamps that turn with the camera, so that whoever it looks at is lit from the same side (p_track_cam_ang_y_light). */
extern float p_track_cam_ang_y_light(void);
extern MkObj* camera_obj;
static struct { float *to, x, y; } turning[8];
static void turn_with_camera(float* to, const float* angles) {
    int room = -1;
    for (int i = 0; i < 8; i++) { if (turning[i].to == to) turning[i].to = 0; if (turning[i].to == 0 && room < 0) room = i; }
    if (angles && room >= 0) { turning[room].to = to; turning[room].x = angles[0]; turning[room].y = angles[1]; }
}
static SceneLights sky_lights;       /* what reaches Konquest's sky */
int painted_ground;             /* there too: the lamps are for the fighters, the ground has its light painted on. The game's own flags come back each round */
int sky_in_haze;                /* stages.c: the Dragonfly's sky fades into the fog */
static int deadly;             /* the arena is one of Deadly Alliance's: its skies, hills and trees are marked as not to be lit */
static int follows(const Light* l) { return l->callback == 1 /* tools/deadly_alliance.py cannot know the number */ || l->callback == (Ref)(uintptr_t)p_track_cam_ang_y_light; }
static void lamp_direction(float d[3], const float* angles) {
    d[0] = sinf(angles[1]) * cosf(angles[0]); d[1] = -sinf(angles[0]); d[2] = cosf(angles[1]) * cosf(angles[0]);
}

/* The one light for the arena's own boned models. */
static void body_lamp(MkObj* object, const float* color, const float* angles, int turns) {
    lamp_direction(skinned_lights.dir[0], angles);
    memcpy(skinned_lights.color[0], color, 12);
    memcpy(skinned_lights.shine_dir, skinned_lights.dir[0], 12);
    turn_with_camera(skinned_lights.dir[0], turns ? angles : 0);
    if (object) object->light_flags = 0x400;
}
/* A second light for them: either one that reaches them from everywhere or another direction. */
static void body_lamp_more(MkObj* object, int type, const float* color, const float* angles, int turns) {
    if (type == 1) memcpy(skinned_lights.ambient, color, 12);
    else {
        int n = skinned_lights.color[0][0] + skinned_lights.color[0][1] + skinned_lights.color[0][2] > 0;
        lamp_direction(skinned_lights.dir[n], angles);
        memcpy(skinned_lights.color[n], color, 12);
        turn_with_camera(skinned_lights.dir[n], turns ? angles : 0);
    }
    if (object) object->light_flags = 0x400;
}
/* An arena's script has lamps as the disc does; the game's own code has addresses of twice the length in them. */
void script_change_to_skinned_obj_light_list(MkObj* object, const Light* l) { body_lamp(object, l->color, l->angles, 0); }
void script_add_to_skinned_obj_light_list(MkObj* object, const Light* l) { body_lamp_more(object, l->type, l->color, l->angles, 0); }
void obj_change_to_skinned_obj_light_list(MkObj* object, LightDef* def) {
    body_lamp(object, &def->color.red, &((struct LightDefDirectional*)def)->angles.x, def->procFn == p_track_cam_ang_y_light);
}
void obj_add_to_skinned_obj_light_list_with_ambient(MkObj* object, LightDef* def) {
    body_lamp_more(object, def->type, &def->color.red, def->type == 1 ? 0 : &((struct LightDefDirectional*)def)->angles.x, def->procFn == p_track_cam_ang_y_light);
}

/* Models that the arena's script asks for by name. */
MkObj* load_arena_model(const char* name, int type) {
    unsigned char* keep = asset_file;
    MkObj* object;
    asset_file = own_file;
    object = own_file ? load_object(name, type) : 0;
    asset_file = keep;
    if (object == 0) fprintf(stderr, "the model %s was not found\n", name);
    return object;
}

/* A model from another file of the player's, already read: fighters_lamps lights it as the fighters are. */
MkObj* arena_model_from(unsigned char* file, const char* name, int type, int fighters_lamps) {
    unsigned char* keep = asset_file; int before = fighters_light;
    asset_file = file; fighters_light = fighters_lamps;
    MkObj* object = load_object(name, type);
    asset_file = keep; fighters_light = before;
    if (object == 0) fprintf(stderr, "the model %s was not found\n", name);
    return object;
}

/* Bones that a mode of ours turns by itself, without the game's animation: the wheels of a kart. One matrix for each, in the model's own space. */
static struct { MkObj* object; const RwMatrix* bones; } posed[64];
void arena_pose(MkObj* object, const RwMatrix* bones) {
    for (int i = 0; i < 64; i++) if (posed[i].object == object || posed[i].object == 0) { posed[i].object = object; posed[i].bones = bones; return; }
}
/* A stiff model that goes with the first bone of another, as that one's clip moves it: what is left of a car that is blown through the air. */
static struct { MkObj *rider, *on; } rides[8];
void arena_ride(MkObj* rider, MkObj* on) {
    for (int i = 0; i < 8; i++) if (rides[i].rider == rider || rides[i].rider == 0) { rides[i].rider = rider; rides[i].on = on; return; }
}
static MkObj* ridden_by(const MkObj* rider) { for (int i = 0; i < 8 && rides[i].rider; i++) if (rides[i].rider == rider) return rides[i].on; return 0; }
static const RwMatrix* pose_of(const MkObj* object) {
    for (int i = 0; i < 64 && posed[i].object; i++) if (posed[i].object == object) return posed[i].bones;
    return 0;
}
RpHAnimHierarchy* arena_skeleton(MkObj* object, RpSkin** skin) {
    RpHAnimHierarchy* found = 0;
    find_skeleton(object->clumps[0]->object.parent, &found);
    if (skin) for (int i = 0; i < count; i++) if (owners[i] == object && (*skin = RpSkinGeometryGetSkin(atomics[i]->geometry))) break;
    return found;
}

/* Other things in the arena's file, such as its walls. */
void* arena_block(const char* name, int* size) {
    unsigned char* keep = asset_file;
    unsigned int bytes = 0;
    int palette = asset_palette;
    void* found;
    if (own_file == 0) return 0;
    asset_file = own_file; asset_palette = 0;
    found = find_member(name, 0, 0, 0, &bytes);
    asset_file = keep; asset_palette = palette;
    if (size) *size = bytes;
    if (found == 0) fprintf(stderr, "the arena has nothing called %s\n", name);
    return found;
}
RwTexture* arena_picture(const char* name) {        /* one of the track's own */
    unsigned char *keep = asset_file, *of = 0; Member* m; unsigned int count, i = 0; int palette = asset_palette; RwTexture* found = 0;
    if (own_file == 0) return 0;
    asset_file = own_file; asset_palette = 0;
    if (find_member(name, &of, &m, &count, 0)) { while (i < count && ((m[i].type & 0x3FFFFFFF) != 2 || strcmp(member_name(of, m, count, i), name))) i++; if (i < count) found = read_texture(of, m, i); }
    asset_file = keep; asset_palette = palette;
    return found;
}

static void turn_lamps(void) {
    if (camera_obj == 0) return;
    for (int i = 0; i < 8; i++) if (turning[i].to) {
        float x = turning[i].x, y = turning[i].y + camera_obj->ang.y - 3.1415927f;
        turning[i].to[0] = sinf(y) * cosf(x); turning[i].to[1] = -sinf(x); turning[i].to[2] = cosf(y) * cosf(x);
    }
}

/* The lights of one list: ambient ones add up, directional ones keep their order. */
static void read_lights(Ref refs, float ambient[4], float dir[2][4], float color[2][4]) {
    Ref* defs = WIDE(refs);
    int n = 0;
    memset(ambient, 0, 16);
    if (dir) { memset(dir, 0, 32); memset(color, 0, 32); turn_with_camera(dir[0], 0); turn_with_camera(dir[1], 0); }
    for (int i = 0; defs && i < 3; i++) {
        Light* l = WIDE(defs[i]);
        if (l == 0) continue;
        if (l->type == 1) for (int c = 0; c < 3; c++) ambient[c] += l->color[c];
        else if (l->type == 3 && dir && n < 2) {
            float x = l->angles[0], y = l->angles[1];
            float d[3] = {sinf(y) * cosf(x), -sinf(x), cosf(y) * cosf(x)};
            memcpy(dir[n], d, sizeof d); turn_with_camera(dir[n], follows(l) ? l->angles : 0); memcpy(color[n++], l->color, 12);
        } else if (l->type == 2 && color == scene_lights->scenery_color) {      /* how far, where; the last of that is where nothing else was */
            memcpy(scene_lights->lamp_at, (float[]){l->angles[1], l->angles[2], l->color[3], l->angles[0]}, 16); memcpy(scene_lights->lamp_color, l->color, 12);
        } else if (l->type != 2) fprintf(stderr, "a light of type %d is not drawn\n", l->type);
    }
}

/* Lamps that shine on some models only: on whoever is frozen, and on the ice clones. The game's lists say whose
   they are by the same bits as a model's light_flags. */
typedef struct OwnLight { MkObj* object; unsigned int life; int whose, type; float color[3], reach, follows; unsigned int age; } OwnLight;
static OwnLight own[16];
extern MkPtr *freeze_light_list, *clone_light_list, *gore2_light_list, *point_light_list;
static int alive(const OwnLight* l) { return l->object && l->object->hdr.instance == l->life; }

/* The glow of a hit or a projectile. There are never more than two: a third puts out the oldest. */
static MkObj* add_glow(const struct LightDefPoint* def, MkPtr** which) {
    static unsigned int age;
    OwnLight *oldest = 0, *room = 0;
    int lit = 0;
    for (int i = 0; i < 16; i++) {
        if (!alive(&own[i])) { if (room == 0) room = &own[i]; continue; }
        if (own[i].type == 2) { lit++; if (oldest == 0 || own[i].age < oldest->age) oldest = &own[i]; }
    }
    if (lit > 1) { oldest->object->hdr.typed_vtbl->destroy(&oldest->object->hdr); oldest->object = 0; if (room == 0) room = oldest; }
    MkObj* object = room ? get_mkobj_frame(0x2001, RwFrameCreate()) : 0;
    if (object == 0) return 0;
    object->light_flags = def->def.flags;
    object->flags.airborne = 1;
    object->pos.value.x = def->position.x; object->pos.value.y = def->position.y; object->pos.value.z = def->position.z;
    insert_fgnd_mkobj(object);
    mk_insert(&object->hdr, which);
    update_mkobj(object);
    *room = (OwnLight){object, object->hdr.instance, 0x1000, 2, {def->def.color.red, def->def.color.green, def->def.color.blue}, def->radius, 0, ++age};
    return object;
}

/* Returns 1 when the glow has shrunk to nothing. */
int adjust_point_light_associated_with_obj_radius(MkObj* object, float by) {
    for (int i = 0; i < 16; i++) if (own[i].object == object && own[i].type == 2 && alive(&own[i])) {
        own[i].reach = own[i].reach + by < 0 ? 0.01f : own[i].reach + by;
        return own[i].reach < 0.05f;
    }
    return 1;
}

/* As bright as this: a light that flickers. */
void arena_glow_shines(MkObj* object, float bright) { for (int i = 0; i < 16; i++) if (own[i].object == object && own[i].type == 2 && alive(&own[i])) own[i].color[0] = own[i].color[1] = own[i].color[2] = bright; }

static void show_glows(void) {
    int n = 0;
    memset(scene_lights->point_at, 0, sizeof scene_lights->point_at);
    for (int i = 0; i < 16 && n < 2; i++) if (own[i].type == 2 && alive(&own[i])) {
        memcpy(scene_lights->point_at[n], &own[i].object->pos.value, 12); scene_lights->point_at[n][3] = own[i].reach;
        memcpy(scene_lights->point_color[n++], own[i].color, 12);
    }
}

static MkObj* add_own_light(int type, const float color[3], const float angles[3], MkPtr** which) {
    int whose = which == &freeze_light_list ? 0x20 : which == &clone_light_list ? 0x2000 : which == &gore2_light_list ? 0x800 : 0;
    MkObj* object;
    if (whose == 0 || (type != 1 && type != 3)) {
        static int told;
        if (!told++) fprintf(stderr, "a light of type %d is not drawn\n", type);
        return 0;
    }
    for (int i = 0; i < 16; i++) {
        if (own[i].object && own[i].object->hdr.instance == own[i].life) continue;
        object = get_mkobj_frame(0x2002, RwFrameCreate());
        if (object == 0) return 0;
        object->flags.airborne = object->flags.angular_velocity_enabled = 1;
        if (type == 3) memcpy(&object->ang, angles, 12);
        insert_fgnd_mkobj(object);
        mk_insert(&object->hdr, which);
        own[i] = (OwnLight){object, object->hdr.instance, whose, type, {color[0], color[1], color[2]}};
        return object;
    }
    return 0;
}

/* Konquest's lamps change with the time of day, and its rooms have lamps of their own: there the lists that the game keeps are
   what counts, and they are read again for every picture. */
extern MkPtr *bgnd_light_list, *special_light_list;
typedef struct Lamp { MkObj* object; unsigned int life; RpLight* light; int type; float reach; } Lamp;
static Lamp lamps[32];
static MkObj* add_lamp(int type, const float color[3], const float* angles, const float* place, float reach, MkProcEntryFn moved_by, MkPtr** which) {
    Lamp* l = lamps;
    while (l < lamps + 32 && l->object && l->object->hdr.instance == l->life) l++;
    MkObj* object = l < lamps + 32 ? get_mkobj_frame(0x2007, RwFrameCreate()) : 0;
    if (object == 0) return 0;
    object->flags.airborne = object->flags.angular_velocity_enabled = 1;
    if (angles) memcpy(&object->ang, angles, 12);
    if (place) memcpy(&object->pos.value, place, 12);
    insert_fgnd_mkobj(object);
    mk_insert(&object->hdr, which);
    update_mkobj(object);
    if (l->light) game_free(l->light);
    *l = (Lamp){object, object->hdr.instance, game_alloc(sizeof(RpLight)), type, reach};
    memcpy(&l->light->color, color, 12);
    if (moved_by) {
        MkxRpLight* own = 0;
        if (_create_mkproc_generic_tinystack(0x5009, 0x28, moved_by, sizeof *own, &own) && own) { own->light = l->light; own->obj = object; own->obj_instance = object->hdr.instance; }
    }
    return object;
}
static void konquest_lights(void) {
    SceneLights* s = scene_lights;
    int n = 0, points = 0;
    static SceneLights sky;
    memset(s->ambient, 0, 16); memset(s->dir, 0, sizeof s->dir); memset(s->color, 0, sizeof s->color); memset(sky.scenery_ambient, 0, 16);
    memset(s->point_at, 0, sizeof s->point_at);
    for (int of_sky = 0; of_sky < 2; of_sky++) for (MkPtr* p = of_sky ? special_light_list : bgnd_light_list; p; p = p->next) for (int i = 0; i < 32; i++) {
        Lamp* l = &lamps[i];
        if (p->hdr != &l->object->hdr || p->instance != l->life || l->object->hdr.instance != l->life) continue;
        const float* color = &l->light->color.red;
        if (l->type == 1) for (int c = 0; c < 3; c++) (of_sky ? sky.scenery_ambient : s->ambient)[c] += color[c];
        else if (l->type == 3 && !of_sky && n < 2) { lamp_direction(s->dir[n], &l->object->ang.x); memcpy(s->color[n++], color, 12); }
        else if (l->type == 2 && !of_sky && points < 2) { memcpy(s->point_at[points], &l->object->pos.value, 12); s->point_at[points][3] = l->reach; memcpy(s->point_color[points++], color, 12); }
    }
    memcpy(s->scenery_ambient, s->ambient, 16); memcpy(s->scenery_dir, s->dir, sizeof s->dir); memcpy(s->scenery_color, s->color, sizeof s->color);
    memcpy(sky_lights.scenery_ambient, sky.scenery_ambient, 16); memcpy(sky_lights.ambient, sky.scenery_ambient, 16);
    if (Camera) { s->near_clip = Camera->nearPlane; s->far_clip = Camera->farPlane; }
}
void arena_konquest(SceneLights* lights) {
    static const float shine[4] = {0.2654f, -0.0998f, 0.959f}, bright[4] = {0.75f, 0.75f, 0.75f}, fighters[3] = {0.9f, 2.87f, 0};
    in_konquest = 1;
    arena_none(lights, 0);
    memcpy(lights->scenery_shine_dir, shine, 16); memcpy(lights->scenery_shine_color, bright, 16);
    lamp_direction(lights->shine_dir, fighters); memcpy(lights->shine_color, bright, 16);
}

MkObj* load_light(LightDef* def, MkPtr** which, MkObj* parent) {
    if (in_konquest && (which == &bgnd_light_list || which == &special_light_list))
        return add_lamp(def->type, &def->color.red, def->type == 3 ? &((struct LightDefDirectional*)def)->angles.x : 0, 0, 0, def->procFn, which);
    if (def->type == 2) return add_glow((const struct LightDefPoint*)def, which);
    MkObj* object = add_own_light(def->type, &def->color.red, &((struct LightDefDirectional*)def)->angles.x, which);
    for (int i = 0; object && i < 16; i++) if (own[i].object == object) own[i].follows = def->procFn == p_track_cam_ang_y_light;
    return object;
}
/* The same from a table on the disc, whose pointers are shorter. */
MkObj* load_disc_light(void* defs, int i, MkPtr** which) {
    Light* l = WIDE(((Ref*)defs)[i]);
    return l ? add_own_light(l->type, l->color, l->angles, which) : 0;
}

/* Lists of lamps from a disc's table. The arena's own are read when it loads; this is for the chess pieces, which bring theirs. */
static SceneLights piece_lights;
void load_lights(LightDef** defs, MkPtr** which) {
    extern MkPtr* board_piece_light_list;
    if (in_konquest) {
        Ref* refs = (Ref*)defs;
        for (int i = 0; refs && i < 3; i++) if (refs[i]) {
            Light* l = WIDE(refs[i]);       /* one that shines from a place has its reach and then the place where the others have angles */
            add_lamp(l->type, l->color, l->type == 3 ? l->angles : 0, l->type == 2 ? l->angles + 1 : 0, l->type == 2 ? l->angles[0] : 0, (MkProcEntryFn)WIDE(l->callback), which);
        }
        return;
    }
    if (which == &board_piece_light_list && defs) read_lights((Ref)(uintptr_t)defs, piece_lights.ambient, piece_lights.dir, piece_lights.color);
}

/* The scene's lights as this object sees them, or the usual ones. */
SceneLights* own_lights(MkObj* object, SceneLights* usual) {
    static SceneLights seen[3];
    int kind = object->light_flags & 0x20 ? 0x20 : object->light_flags & 0x2000 ? 0x2000 : object->light_flags & 0x800 ? 0x800 : 0, n = 0;
    SceneLights* l = &seen[kind == 0x2000 ? 1 : kind == 0x800 ? 2 : 0];
    if (scene_lights == 0) return usual;
    if (object->light_flags & 0x200) {
        static SceneLights board;
        board = *scene_lights;
        memcpy(board.ambient, piece_lights.ambient, sizeof board.ambient); memcpy(board.dir, piece_lights.dir, sizeof board.dir); memcpy(board.color, piece_lights.color, sizeof board.color);
        memcpy(board.shine_dir, piece_lights.dir[0], sizeof board.shine_dir); memcpy(board.shine_color, piece_lights.color[0], sizeof board.shine_color);
        return &board;
    }
    if (kind == 0) return usual;
    *l = *scene_lights;             /* highlights still come from the arena's lamp */
    memset(l->ambient, 0, sizeof l->ambient); memset(l->dir, 0, sizeof l->dir); memset(l->color, 0, sizeof l->color);
    for (int i = 0; i < 16; i++) {
        MkObj* o = own[i].object;
        if (o == 0 || o->hdr.instance != own[i].life || own[i].whose != kind) continue;
        if (own[i].type == 1) for (int c = 0; c < 3; c++) l->ambient[c] += own[i].color[c];
        else if (n < 2) {
            float y = o->ang.y + (own[i].follows && camera_obj ? camera_obj->ang.y - 3.1415927f : 0);     /* some turn with the camera */
            float d[3] = {sinf(y) * cosf(o->ang.x), -sinf(o->ang.x), cosf(y) * cosf(o->ang.x)};
            memcpy(l->dir[n], d, sizeof d); memcpy(l->color[n++], own[i].color, 12);
        }
    }
    return l;
}

static void update_objects(void);
extern int objects_update_themselves, load_effect_bank(char* name);
extern void load_art_section_by_name(int handle, const char* name);

unsigned int native_level_count(void) { return level_count; }

/* The same settings again in the shape that the game's own compiled code reads. */
static void publish_levels(void) {
    static BgndDataTable section;
    ArenaLevel* from = WIDE(table->levels);
    BgndMisc* misc;
    level_count = get_row_count_for_table_by_pointer(g_game_info.cmdscript, from) - 1;      /* the last row is an empty one */
    if (level_count < 1) level_count = 1;
    section.near_clip = table->near_clip; section.far_clip_cam = table->far_clip; section.far_clip = table->far_clip2;
    memcpy(&section.fog_r, table->fog, sizeof table->fog);
    section.fog_density = table->fog_density; section.fog_distance = table->fog_distance; section.fog_enable = table->fog_on;
    memcpy(&section.bg_r, table->back, sizeof table->back);
    section.load_script = table->load_script; section.flags70 = table->flags70; section.flags88 = table->flags88;
    section.art_name = WIDE(table->art_name); section.sky_name = WIDE(table->sky_name);
    section.obstacle_data = WIDE(table->obstacles);
    section.anims = WIDE(table->anims);
    memcpy(&section.sound_bank_0, table->sound, sizeof table->sound); memcpy(&section.music_id_round_0_1, table->music, sizeof table->music);
    section.start_music_callback = (void (*)(void))WIDE(table->music_start); section.end_music_callback = (void (*)(void))WIDE(table->music_end);     /* Konquest's lessons and fights choose their own tune */
    section.cam_setup_script = table->camera_setup; section.cam_ended_script = table->camera_ended;
    misc = game_alloc(level_count * sizeof *misc);
    for (int i = 0; i < level_count; i++, from++) {
        BgndMisc* m = &misc[i];
        memset(m, 0, sizeof *m);
        m->ground_plane = from->ground; m->enter_script = from->enter_script; m->fatality_script = from->fatality_script;
        memcpy(&m->player0_start, from->start, sizeof from->start);
        memcpy(&m->beetle_target, from->beetles, sizeof from->beetles);
        m->lights_bgnd = WIDE(from->lights_bgnd); m->lights_spec = WIDE(from->lights_spec); m->lights_plyr = WIDE(from->lights_plyr);
        m->shadow_strength = from->shadow_strength;
        memcpy(&m->shadow_cam_light, from->shadow_light, sizeof from->shadow_light);
        m->script = from->script; m->mirror_plane_offset = from->mirror_plane;
    }
    section.misc = misc;
    g_game_info.section = &section; g_game_info.misc = misc;
}

/* A script gives one of the place's lamps another colour, as each stroke of lightning does. The numbers are those load_light gives the lamps. */
void native_lamp_color(int lamp, float red, float green, float blue) {
    float color[3] = {red, green, blue};
    if (scene_lights == 0) return;
    if (lamp == 0x2005) { memcpy(scene_lights->color[0], color, 12); memcpy(scene_lights->shine_color, color, 12); }
    else if (lamp == 0x2006) memcpy(scene_lights->color[1], color, 12);
    else if (lamp == 0x2007) memcpy(scene_lights->scenery_color[0], color, 12);
    else if (lamp == 0x2008) memcpy(scene_lights->scenery_shine_color, color, 12);
}

/* Lights that the game's code puts in place when the fight moves to another level. */
void load_back_in_lights(LightDef** defs, MkPtr** which) {
    extern MkPtr *bgnd_light_list, *plyr_light_list;
    Ref refs = (Ref)(uintptr_t)defs;
    if (scene_lights == 0) return;
    if (which == &bgnd_light_list) read_lights(refs, scene_lights->scenery_ambient, scene_lights->scenery_dir, scene_lights->scenery_color);
    if (which == &plyr_light_list) {
        read_lights(refs, scene_lights->ambient, scene_lights->dir, scene_lights->color);
        memcpy(scene_lights->shine_dir, scene_lights->dir[0], sizeof scene_lights->shine_dir);
        memcpy(scene_lights->shine_color, scene_lights->color[0], sizeof scene_lights->shine_color);
    }
}

/* Makes a disc file the current one, so sections can be found in it. */
static void open_disc_file(const char* path) {
    extern const MkFileEntry* const native_disc_files[];
    const char* name = strrchr(path, '/');
    name = name ? name + 1 : path;
    for (int i = 0; native_disc_files[i]; i++) if (!strcmp(native_disc_files[i]->info->name, name)) { load_ssf(native_disc_files[i]); return; }
    const MkFileEntry* ours = stage_file(name, (const unsigned int*)asset_file);
    if (ours) load_ssf(ours);
}

/* Once, before any script is loaded. */
void scripts_start(void) {
    static int done;
    if (done++) return;
    init_cmdscript_system();
    script_system_reset();
}

/* A track's effects are in its own file, made by tools/armageddon.py. They use the GameCube's numbers of the game's functions, of which the PS2 lacks some. */
ScriptSlot* native_own_script(int slot, const char* name) {
    int size = 0; void* script = racing && strstr(name, "_FX") ? arena_block(name, &size) : 0;
    ScriptSlot* s = script ? native_load_script(slot, script, size) : 0;
#ifdef MKD_PS2
    for (unsigned int* at = s ? s->bytecode : 0; s && at < s->bytecode_end;) {
        if (*at == 0) { at++; continue; }
        if (*at >> 24 == 0) *at -= *at - 14 >= 1636 ? 14 : 13;
        at += 2 + (at[1] & 0xFFFF);
    }
#endif
    return s;
}

/* The arena's pictures and particle effects, for fights only; bgnd.c does the same. */
static int arena_number;
extern int mode_of_play;        /* 9 is the chess board, 10 a fight for one of its squares, 11 the Krypt */
#define ART_SLOT (arena_number == 22 ? 0x18006D : mode_of_play == 9 || mode_of_play == 10 ? 0x8003D : mode_of_play == 11 ? 0x140064 : 0x2001E)       /* the tower stays in memory next to an arena, and the chess pieces too; the Krypt has a place of its own */
static void load_arena_effects(MkObj* back) {
    LoadBgndCtx context = {0};
    CmdScript* before = active_cmdscript;
    const uint32_t* names = WIDE(table->effects);
    if (!objects_update_themselves) return;
    load_art_section_by_name(ART_SLOT, WIDE(table->art_name));
    context.art_id = ART_SLOT; context.bgnd_obj = back;
    active_cmdscript = alloc_cmdscript();
    active_cmdscript->mko = g_game_info.cmdscript;
    for (; names && *names; names++) {
        g_game_info.cmdscript->load_ctx = &context;
        load_effect_bank(WIDE(*names));
    }
    g_game_info.cmdscript->load_ctx = 0;
    active_cmdscript = before;
}

/* No place at all, for menus that show a model of their own, evenly lit. */
static float sight;     /* how far an arena is drawn */
void arena_none(SceneLights* lights, float light) {
    sight = 0; in_might = 0;
    scene_lights = lights;
    lights->near_clip = 0.25f; lights->far_clip = 125;     /* as init_camera sets them */
    memset(lights->scenery_shine_color, 0, 16);
    for (int i = 0; i < 3; i++) lights->scenery_ambient[i] = light;
    start_uv_scroll_proc();
}

/* Deadly Alliance's room for Test Your Might (src/might.c): its lamps and fog are in that game's program. The room itself has only the
   light painted on it. What is to be broken (light_flags 8) has a lamp of its own. */
void arena_might(SceneLights* lights) {
    static const float crowd[2] = {1.37f, 0}, lamps[2][2] = {{1.2f, 4.48f}, {0.12f, 1.84f}}, struck[2] = {0.78f, 3.14f};
    static const float crowd_color[3] = {0.18f, 0.13f, 0.18f}, colors[2][3] = {{0.8f, 0.8f, 0.8f}, {0.25f, 0.31f, 0.37f}};
    static const float struck_color[3] = {0.63f, 0.59f, 0.56f}, struck_ambient[3] = {0.23f, 0.19f, 0.16f};
    arena_none(lights, 0);
    memset(lights->ambient, 0, sizeof lights->ambient); memset(skinned_lights.ambient, 0, sizeof skinned_lights.ambient);
    memset(lights->scenery_dir, 0, sizeof lights->scenery_dir); memset(lights->scenery_color, 0, sizeof lights->scenery_color);
    for (int i = 0; i < 2; i++) { lamp_direction(lights->dir[i], lamps[i]); turn_with_camera(lights->dir[i], lamps[i]); memcpy(lights->color[i], colors[i], 12); }
    lamp_direction(lights->shine_dir, lamps[0]); turn_with_camera(lights->shine_dir, lamps[0]); memcpy(lights->shine_color, colors[0], 12);
    body_lamp(0, crowd_color, crowd, 0);
    memset(&struck_lights, 0, sizeof struck_lights);
    lamp_direction(struck_lights.dir[0], struck); memcpy(struck_lights.color[0], struck_color, 12); memcpy(struck_lights.ambient, struck_ambient, 12);
    in_might = 1;
    set_background_color(87, 89, 128, 255); fog_color_real[0] = 0.34f; fog_color_real[1] = 0.35f; fog_color_real[2] = 0.5f; fog_distance = 0.2f; turn_fog_on();
    if (Camera) Camera->farPlane = 250;
    lights->near_clip = 0.2f; lights->far_clip = 250; sight = 250;
}

/* And for Test Your Sight (src/sight.c): its fighters' two lamps and what reaches them from everywhere, the crowd's one and the jars' two. */
void arena_sight(SceneLights* lights) {
    static const float crowd[2] = {1.5708f, 0}, lamps[2][2] = {{1.1f, 5.4f}, {5.2f, 0.7f}}, jars[2][2] = {{1.15f, 3.14f}, {0.34f, 0}};
    static const float crowd_color[3] = {0.45f, 0.45f, 0.45f}, colors[2][3] = {{0.92f, 0.9f, 0.8f}, {0.58f, 0.55f, 0.52f}}, jar_colors[2][3] = {{0.64f, 0.56f, 0.52f}, {0.15f, 0.15f, 0.15f}};
    static const float everywhere[3] = {0.23f, 0.23f, 0.23f};
    arena_might(lights);
    for (int i = 0; i < 2; i++) { lamp_direction(lights->dir[i], lamps[i]); turn_with_camera(lights->dir[i], lamps[i]); memcpy(lights->color[i], colors[i], 12); }
    memcpy(lights->ambient, everywhere, 12);
    lamp_direction(lights->shine_dir, lamps[0]); turn_with_camera(lights->shine_dir, lamps[0]); memcpy(lights->shine_color, colors[0], 12);
    body_lamp(0, crowd_color, crowd, 0);
    memset(&struck_lights, 0, sizeof struck_lights);
    for (int i = 0; i < 2; i++) { lamp_direction(struck_lights.dir[i], jars[i]); memcpy(struck_lights.color[i], jar_colors[i], 12); }
    memcpy(struck_lights.ambient, everywhere, 12);
    set_background_color(0, 0, 0, 255); fog_color_real[0] = 0.29f; fog_color_real[1] = 0.26f; fog_color_real[2] = 0.23f; fog_distance = -32;
}

/* Lamps, fog, shadows and how far one sees, from the script's tables. */
static void light_place(SceneLights* lights) {
    scene_lights = lights; in_might = 0; memset(lights->lamp_at, 0, sizeof lights->lamp_at);
    read_lights(level->lights_bgnd, lights->scenery_ambient, lights->scenery_dir, lights->scenery_color);
    /* get_bgnd_specular_light: the first lamp of the arena's own list, or a standard one */
    static const struct { float color[4], dir[4]; } standard = {{0.75f, 0.75f, 0.75f}, {0.2654f, -0.0998f, 0.959f}};
    float none[4], dirs[2][4], colors[2][4];
    read_lights(level->lights_spec, none, dirs, colors);
    for (int i = 0; i < 8; i++) if (turning[i].to == dirs[0]) turning[i].to = lights->scenery_shine_dir; else if (turning[i].to == dirs[1]) turning[i].to = 0;
    int given = dirs[0][0] != 0 || dirs[0][1] != 0 || dirs[0][2] != 0;
    memcpy(lights->scenery_shine_dir, given ? dirs[0] : standard.dir, 16); memcpy(lights->scenery_shine_color, given ? colors[0] : standard.color, 16);
    read_lights(level->lights_plyr, lights->ambient, lights->dir, lights->color);
    memcpy(lights->shine_dir, lights->dir[0], sizeof lights->shine_dir);
    memcpy(lights->shine_color, lights->color[0], sizeof lights->shine_color);
    if (getenv("MKD_WALLS")) for (int i = 0; i < level_count; i++) { const ArenaLevel* l = (ArenaLevel*)WIDE(table->levels) + i; printf("level %d scripts: enter %u fatality %u set up %u\n", i, l->enter_script, l->fatality_script, l->script); }
    if (getenv("MKD_WALLS")) printf("walls listed under %s\n", table->obstacles ? (char*)WIDE(table->obstacles) : "nothing");
    if (table->flags70 & 1) {
        UpdateShadowCameraLightSource(level->shadow_light);
        ShadowStrength = level->shadow_strength;
        lights->shadow_floor = level->ground;
    }
    set_background_color(table->back[0], table->back[1], table->back[2], table->back[3]);
    for (int c = 0; c < 4; c++) fog_color_real[c] = table->fog[c] / 255.0f;
    fog_density = table->fog_density; fog_distance = table->fog_distance;
    if (table->fog_on) turn_fog_on(); else turn_fog_off();
    if (Camera) Camera->farPlane = table->far_clip;
    if (getenv("MKD_LIGHTS")) printf("fog table: %g %g %g on %d from %g; camera sees %g to %g, sky %g\n", table->fog[0], table->fog[1], table->fog[2], table->fog_on, table->fog_distance, table->near_clip, table->far_clip, table->far_clip2);
    lights->near_clip = table->near_clip; lights->far_clip = table->far_clip2 > table->far_clip ? table->far_clip2 : table->far_clip;    /* the sky is further */
    sight = lights->far_clip;
}

int arena_load(const char* path, SceneLights* lights) {
    unsigned char *keep = asset_file, *data = 0;
    unsigned int* head;
    size_t size;
    MkObj* back;
    asset_file = read_file(path, &size);
    if (asset_file == 0) { fprintf(stderr, "cannot open %s\n", path); asset_file = keep; return 0; }
    own_file = asset_file;
    head = (unsigned int*)asset_file;

    number_functions_as_ps2();
    scripts_start();
    open_disc_file(path);
    start_uv_scroll_proc();
    register_c_table("g_game_info", shadow_info);
    for (unsigned int i = 0; i < head[4] && g_game_info.cmdscript == 0; i++) {      /* the first script is the arena's own */
        Member* m = (Member*)(asset_file + 28) + i;
        if ((m->type & 0x3FFFFFFF) == 2) g_game_info.cmdscript = native_load_script(0xB, asset_file + m->offset, m->size);
    }
    if (g_game_info.cmdscript == 0) { fprintf(stderr, "%s has no script\n", path); return 0; }
    table = get_data_table(g_game_info.cmdscript, g_game_info.cmdscript->table_count);
    level = WIDE(table->levels);
    publish_levels();

    back = load_object("BACKGROUND", 0x1004);
    if (back == 0) { fprintf(stderr, "%s: the background did not load\n", path); asset_file = keep; return 0; }
    g_game_info.bgnd_obj = back;
    back->light_flags = level->lights_bgnd ? 0x1009 : 0x1000;      /* as load_bgnd does: without them no lamp and no fog reaches the arena */
    if (table->sky_name && *(char*)WIDE(table->sky_name)) g_game_info.sky = load_object(WIDE(table->sky_name), 0x201F);

    light_place(lights);

    native_missing_ok = 1;
    initialize_bgnd_collisions(g_game_info.section);        /* the walls; the scripts add more */
    racing = table->art_name && !strncmp(WIDE(table->art_name), "MOTOR_", 6);
    load_arena_effects(back);
    if (g_game_info.section->anims) load_background_anims(g_game_info.section->anims, arena_number);      /* after the art, which empties their slot first */
    run_script(table->load_script);
    run_script(level->script);
    deadly = table->art_name && !strncmp(WIDE(table->art_name), "DA_", 3);
    stage_begin(WIDE(table->art_name));
    update_objects();   /* new objects settle on their first update */
    asset_file = keep;
    printf("arena: %d parts, fog %s\n", count, table->fog_on ? "on" : "off");
    return 1;
}


/* Puzzle Kombat's place: a script with everything an arena has, but nothing to see. */
void native_place_without_scenery(void) {
    table = get_data_table(g_game_info.cmdscript, g_game_info.cmdscript->table_count);
    level = WIDE(table->levels);
    publish_levels();
    start_uv_scroll_proc();
    light_place(stage_lights());
}

/* The game's load_background: its own code asks for a place, by its number, from a screen's process. */
int native_load_background(const char* file, int number) {
    char path[128];
    snprintf(path, sizeof path, "data/%s", file);
    g_game_info.bgnd_id = arena_number = number;
    if (!arena_load(path, stage_lights())) return 0;
    if (mode_of_play == 10) mk_chess_init_bgnd_for_fight_mode();
    g_game_info.field_74 = 0;       /* field_08 stays 0: the renderer sees to shadows and reflections, not a second model of each fighter */
    return 1;
}

static void list_state(void);
int objects_update_themselves;          /* the game's own process sees to those in its list */
static int in_game_list(MkObj* o) {
    extern MkPtr* fgnd_mkobj_list;
    if (!objects_update_themselves) return 0;
    for (MkPtr* p = fgnd_mkobj_list; p; p = p->next) if (p->hdr == &o->hdr && p->instance == o->hdr.instance) return 1;
    return 0;
}
static void update_objects(void) {
    for (int i = 0; i < count; i++) if ((i == 0 || owners[i] != owners[i - 1]) && !in_game_list(owners[i])) update_mkobj(owners[i]);
}

/* What moves an arena's own parts, such as the pieces of a broken column. It belongs to the tick and not to the picture: online, both players'
   games must do it equally often, also when ticks are played again. It used to run once per picture. */
static void face_camera(const float at[3]) {        /* flames turn to the camera, but stay upright */
    float l = sqrtf(at[0] * at[0] + at[2] * at[2]);
    RwMatrix* m = &camera_facing_matrix_ay;
    if (l <= 0) return;
    RwMatrixSetIdentityMacro(m);
    m->at.x = at[0] / l; m->at.y = 0; m->at.z = at[2] / l;
    m->right.x = m->at.z; m->right.y = 0; m->right.z = -m->at.x;
}
void arena_faces(const float at[3]) { face_camera(at); }
void arena_tick(void) {
    if (count == 0) return;
    if (camera_mat) face_camera(&camera_mat->at.x);
    forget_dead();
    update_objects();
}

/* Tells the game's code where the camera is. */
void arena_camera(const float eye[4][4]) {
    MkObj* camera = camera_item.obj;
    memcpy(skinned_lights.eye_at, eye[2], 12);
    if (camera_mat) return;     /* in a fight the game moves its own camera; writing to it here would hold it still */
    if (camera == 0) {
        camera = camera_item.obj = get_mkobj_frame(0, 0);
        camera_item.instance = camera->hdr.instance;
    }
    memcpy(&camera->pos.value, eye[3], 12);
    camera->ang.y = atan2f(eye[2][0], eye[2][2]);
    camera->ang.x = -asinf(eye[2][1]);
}

/* A corridor behind the Beetle Lair's door runs behind its left windows, where the PS2 shows it as a dark slab outside. Up close that looks
   wrong, so it is drawn only where the doorway lets one see it. */
static int doorway(RpAtomic* a) {
    RwTexture* t = a->geometry->matList.numMaterials ? a->geometry->matList.materials[0]->texture : 0;
    return t && !strcmp(t->name, "BL_Doorway");
}

/* The game took this out of the list of what it draws, or put it back. Konquest keeps the figures of people who are out of sight that way. */
void arena_put_away(MkObj* o, int away) { for (int i = 0; i < count; i++) if (owners[i] == o) list[i].put_away = away; }

/* Carries what the game's code did to each part over to the renderer. */
extern MkObj* konquest_hero(void);
void arena_update(const float eye[4][4]) {
    static int listed, hide_from = -1, hide_to;
    if (count == 0) return;
    if (getenv("MKD_HIDE")) sscanf(getenv("MKD_HIDE"), "%d,%d", &hide_from, &hide_to);      /* for tests: which part draws that? */
    if (!objects_update_themselves) { if (eye) face_camera(eye[2]); forget_dead(); update_objects(); }       /* only an arena to look at: nothing ticks */
    scene_lights->back[0] = background_color.red / 255.0f; scene_lights->back[1] = background_color.green / 255.0f; scene_lights->back[2] = background_color.blue / 255.0f;
    /* full fog at the end of the camera's view, which fatalities pull in to 10 units */
    for (int c = 0; c < 3; c++) scene_lights->fog[c] = fog_color_real[c];
    if (deadly && fog_on) memcpy(scene_lights->back, scene_lights->fog, 12);        /* that game empties the picture in the fog's colour; it shows through the sky of the Palace Grounds */
    scene_lights->fog[3] = fog_on != 0 && Camera != 0; scene_lights->fog_from = fog_distance; if (Camera) scene_lights->fog_to = Camera->farPlane;
    if (Camera && sight) scene_lights->far_clip = fmaxf(sight, Camera->farPlane);     /* the Sky Temple's script looks further, up from the ground */
    turn_lamps();
    if (in_konquest) konquest_lights(); else memcpy(scene_lights->shine_dir, scene_lights->dir[0], sizeof scene_lights->shine_dir);
    for (int i = 0; i < count; i++) {
        SceneModel* m = &list[i];
        RpAtomic* atomic = atomics[i];
        MksobjPluginData* plug = MK_ATOMIC_PLUGIN(atomic);
        MkSobj* s = plug->sobj;
        pose_mesh(atomic);
        m->hidden = m->put_away || (atomic->object.flags & 4) == 0 || owners[i]->flags.hidden || owners[i]->oid == 0x900D || owners[i]->oid == 0x5013;     /* one only carries the moving camera, the other is a weapon's reflection in a wet floor, which is not done yet: nothing moves it */
        m->flat_shadow = owners[i]->oid == 0x7F00;
        m->sky = owners[i] == g_game_info.sky ? sky_in_haze ? 3 : 1 + in_konquest : 0;
        if (hide_from >= 0 && i >= hide_from && i < hide_to) m->hidden = 1;
        m->copy_count = 0;
        if (s && s->flags.has_pebbles && !m->flat_shadow) {        /* one small model in many places: beetles, flying debris */
            PebbleData* p = MK_HDR_LIVE((PebbleData*)s->bound_hdr, s->bound_instance);
            if (p == 0 || p->pebbles == 0 || p->count == 0) m->hidden = 1;
            else if (!m->hidden) {
                free(m->copies); m->copies = game_alloc_in(15, p->capacity * sizeof *m->copies);        /* a pool of its own: how often this is drawn must not decide where the game's things go */
                for (int k = 0; k < p->count; k++) {
                    RwMatrix at;
                    if (s->flags.bit09_3 && !p->flags[k].bits.visible) continue;        /* the game has put this one away; without that bit it only notes there which are in view */
                    RwMatrixMultiply(&at, RwFrameGetLTM(atomic->object.parent), &p->pebbles[k].matrix);
                    to_columns(m->copies[m->copy_count++], &at);
                }
                if (m->copy_count == 0) m->hidden = 1;
            }
        }
        if (eye && doorway(atomic)) {
            static const float opening[4] = {-3.5f, 1.51f, -13.1f, 1};
            memcpy(m->opening, opening, sizeof opening); memcpy(m->seen_from, eye[3], 12);
            m->opening[3] = eye[3][2] > opening[2];
        }
        m->order = s ? s->priority : plug->flags & 0x80000000 ? 0x12 : 0x10;
        m->over_sprites = m->order >= 0x2D && painted_thing(owners[i]);       /* Motor Kombat's shields, lightning, blades and ice go over flames and smoke */
        m->faces = s && s->flags.bit09_5;
        m->depth_bias = s ? s->z_offset : 0;
        m->no_depth_write = s ? s->flags.bit09_7 : 0;
        m->no_depth_test = s ? s->flags.bit09_6 : 0;
        m->blend_from = s ? s->render_flags >> 16 : 0;
        m->blend_to = s ? s->render_flags & 0xFFFF : 0;
        if (in_konquest && m->mesh->halved && owners[i]->oid == 0x1004 && g_game_info.sky && !m->sky) raise_colors(m->mesh);
        /* trees are drawn without blending; at today's resolutions the faint rim of their leaves would show as a black outline */
        m->cutoff = in_konquest && m->blend_from == 2 && m->blend_to == 1 ? 0.35f : 0;
        to_columns(m->world, RwFrameGetLTM(atomic->object.parent));
        MkObj* on = ridden_by(owners[i]); RpHAnimHierarchy* carries = on ? arena_skeleton(on, 0) : 0;
        if (carries) { RwMatrix there; RwMatrixMultiply(&there, &carries->pMatrixArray[0], RwFrameGetLTM(on->clumps[0]->object.parent)); to_columns(m->world, &there); }
        if (m->bones && !m->hidden && RpSkinGeometryGetSkin(atomic->geometry)) {
            RpHAnimHierarchy* skeleton = 0;
            find_skeleton(owners[i]->clumps[0]->object.parent, &skeleton);
            MkObj* wearer = owners[i]->oid == 0x500D ? outfit_lightning_on(owners[i]) : 0;      /* Raiden's lightning lies on him, bone on bone */
            if (wearer) {
                RpHAnimHierarchy* his = 0;
                find_skeleton(wearer->clumps[0]->object.parent, &his);
                memset(m->bones, 0, m->bone_count * sizeof *m->bones);
                for (int b = 0; his && b < m->bone_count; b++) for (int k = 0; k < his->numNodes; k++) if (((his->pNodeInfo[k].nodeID ^ skeleton->pNodeInfo[b].nodeID) & 0x7FFF) == 0) {
                    RwMatrix bone;
                    RwMatrixMultiply(&bone, &RpSkinGeometryGetSkin(atomic->geometry)->skinToBoneMatrices[b], &his->pMatrixArray[k]);
                    to_columns(m->bones[b], &bone);
                    break;
                }
                to_columns(m->world, RwFrameGetLTM(wearer->clumps[0]->object.parent));
            } else if (pose_of(owners[i])) {
                for (int b = 0; b < m->bone_count; b++) {
                    RwMatrix bone;
                    RwMatrixMultiply(&bone, &RpSkinGeometryGetSkin(atomic->geometry)->skinToBoneMatrices[b], &pose_of(owners[i])[b]);
                    to_columns(m->bones[b], &bone);
                }
            } else if (skeleton == 0 || owners[i]->bones == 0) {        /* the game never set up its bones: it moves as one stiff piece, such as Jade's boomerang */
                memset(m->bones, 0, m->bone_count * sizeof *m->bones);
                for (int b = 0; b < m->bone_count; b++) for (int k = 0; k < 4; k++) m->bones[b][k][k] = 1;
            } else for (int b = 0; b < m->bone_count; b++) {
                RwMatrix bone;
                RwMatrixMultiply(&bone, &RpSkinGeometryGetSkin(atomic->geometry)->skinToBoneMatrices[b], &skeleton->pMatrixArray[b]);
                to_columns(m->bones[b], &bone);
            }
            if (painted_thing(owners[i]) && owners[i]->light_flags == 0 && atomic->geometry->flags & 8) pose_painted(m);
        }
        if (m->scenery && owners[i]->oid == 0xC01D && mode_of_play == 9) {     /* the power squares: the fighters' lamps too, but the board shows through their pictures */
            static SceneLights lent;
            lent = *scene_lights;
            memcpy(lent.scenery_dir, lent.dir, sizeof lent.dir); memcpy(lent.scenery_color, lent.color, sizeof lent.color);
            m->lights = &lent;
        } else if (m->scenery && owners[i]->light_flags == 1 && painted_thing(owners[i])) {      /* what flies over a Motor Kombat track: the karts' lamps, on top of what is painted; the track itself has only its paint */
            static SceneLights lent;
            lent = *scene_lights;
            memcpy(lent.scenery_ambient, lent.ambient, sizeof lent.ambient); memcpy(lent.scenery_dir, lent.dir, sizeof lent.dir); memcpy(lent.scenery_color, lent.color, sizeof lent.color);
            m->lights = &lent;
        } else if (m->scenery && (owners[i]->light_flags & 5) == 4) {      /* the fighters' lamps and not the arena's: the arena's weapon, things that are thrown */
            m->scenery = 0; m->bone_count = 1; m->bones = calloc(1, sizeof *m->bones);
            for (int k = 0; k < 4; k++) m->bones[0][k][k] = 1;
        }
        if (!m->scenery || owners[i]->light_flags & 0x800) m->lights = own_lights(owners[i], (owners[i]->light_flags & 5) == 4 ? 0 : m->usual_lights);
        if (owners[i]->light_flags == 0x400 && painted_thing(owners[i])) {       /* what is left of a burnt kart and what moves on the tracks: the same light from everywhere, on top of what is painted */
            static SceneLights even;
            memset(&even, 0, sizeof even); even.ambient[0] = even.ambient[1] = 0.6f; even.ambient[2] = 0.8f; memcpy(even.scenery_ambient, even.ambient, sizeof even.ambient);
            memcpy(even.fog, scene_lights->fog, sizeof even.fog); even.fog_from = scene_lights->fog_from; even.fog_to = scene_lights->fog_to; m->lights = &even;
        }
        if (in_might && owners[i]->light_flags == 8) {
            memcpy(struck_lights.fog, scene_lights->fog, sizeof struck_lights.fog); struck_lights.fog_from = scene_lights->fog_from; struck_lights.fog_to = scene_lights->fog_to;
            m->lights = &struck_lights;
        }
        if (in_konquest && m->sky) m->lights = &sky_lights;      /* its own light, by the time of day */
        int unlit = owners[i]->light_flags == 0 || (painted_ground && owners[i] == g_game_info.bgnd_obj);
        m->glowed_on = !unlit && (owners[i]->light_flags & 0x1000) != 0;
        if (unlit && atomic->geometry->flags & 8 && (painted_thing(owners[i]) || !RpSkinGeometryGetSkin(atomic->geometry))) {
            static SceneLights none;        /* no lamp reaches it: only the colours painted on it, such as the ice ball's */
            static SceneLights hazy;        /* the arena's own parts still fade into its fog */
            int part = owners[i]->oid == 0x1004 || owners[i]->oid == 0x201F || painted_thing(owners[i]) || in_might;
            memcpy(hazy.fog, scene_lights->fog, sizeof hazy.fog); hazy.fog_from = scene_lights->fog_from; hazy.fog_to = scene_lights->fog_to;
            m->scenery = 1; m->lights = part ? &hazy : &none;
        }
        for (int k = 0; k < m->material_count; k++) {
            RpMaterial* material = atomic->geometry->matList.materials[k];
            int effects = RpMatFXMaterialGetEffects(material);
            RwMatrix *first = 0, *second = 0;
            m->materials[k].color[3] = material->color.alpha / 255.0f;
            if (material->texture && material->texture->raster) {       /* flames go through a row of pictures */
                RwRaster* picture = material->texture->raster;
                m->materials[k].pixels = picture->unk04; m->materials[k].width = picture->unk0C; m->materials[k].height = picture->unk10;
                m->materials[k].sampling = material->texture->filter_flags;
            }
            if (m->materials[k].shadow && (effects == 4 || effects == 6)) {       /* so does a second layer: lightning puts the pillars' shadows on the Sky Temple's floor */
                RwTexture* layer = RpMatFXMaterialGetDualTexture(material);
                if (layer && layer->raster) {
                    m->materials[k].shadow = layer->raster->unk04; m->materials[k].shadow_width = layer->raster->unk0C; m->materials[k].shadow_height = layer->raster->unk10;
                    m->materials[k].shadow_sampling = layer->filter_flags;
                }
            }
            if (m->scenery) {       /* scripts colour koins and portals */
                float full = fminf(material->surface.diffuse, 1);
                m->materials[k].color[0] = material->color.red / 255.0f * full;
                m->materials[k].color[1] = material->color.green / 255.0f * full;
                m->materials[k].color[2] = material->color.blue / 255.0f * full;
                /* painted colours: the PS2 counts 128 as full strength on the ground (part numbers with 0x800) and on what gets no light
                   (portals, koins, the beam), and 255 on houses, trees and moving pictures such as water, flames and the Nexus's sky.
                   In Motor Kombat only the road itself (0x7301) counts 255 */
                m->materials[k].full_at_255 = racing ? owners[i]->oid == 0x7301 : in_konquest && (MK_MATERIAL_PLUGIN(material)->flags & 0x10000000 || (!m->sky && atomic->geometry->flags & 0x20 && !(plug->flags & 0x800)));
                m->materials[k].unlit = !(atomic->geometry->flags & 0x20) && !m->sky ? in_konquest ? 1 : deadly ? 2 : 0 : 0;
            } else if (m->blend_from == 2 && is_trail(material->texture)) {      /* the PS2's models of trails take no light and no colour: at full strength from the first moment to the last, whatever the script fades */
                m->materials[k].color[0] = m->materials[k].color[1] = m->materials[k].color[2] = 1;
            } else if (m->blend_from == 2) {        /* others fade by their colour */
                m->materials[k].color[0] = material->color.red / 255.0f;
                m->materials[k].color[1] = material->color.green / 255.0f;
                m->materials[k].color[2] = material->color.blue / 255.0f;
            } else if (!m->scenery) {
                m->materials[k].color[0] = material->color.red / 255.0f * fminf(material->surface.diffuse, 1);
                m->materials[k].color[1] = material->color.green / 255.0f * fminf(material->surface.diffuse, 1);
                m->materials[k].color[2] = material->color.blue / 255.0f * fminf(material->surface.diffuse, 1);
            }
            if (!m->scenery) refresh_material(&m->materials[k], material);
            if ((owners[i]->oid == 0xC022 || owners[i]->oid == 0x500D || in_konquest) && RpSkinGeometryGetSkin(atomic->geometry)) m->materials[k].hidden = mk_get_specular_material_plugin(material)->flags.bits.hidden != 0;     /* Noob and Smoke share one model; Konquest's people wear parts of one that has every piece of clothing */
            if (owners[i]->light_flags & 0x2000) memset(m->materials[k].shine, 0, 12);      /* the ice clones have no highlight */
            if (effects == 5 || effects == 6) RpMatFXMaterialGetUVTransformMatrices(material, &first, &second);
            m->materials[k].slide[0] = first ? first->pos.x : 0; m->materials[k].slide[1] = first ? first->pos.y : 0;
            m->materials[k].slide[2] = second ? second->pos.x : 0; m->materials[k].slide[3] = second ? second->pos.y : 0;
        }
    }
    memcpy(scene_lights->shadow_axes[0], &ShadowDirectionMatrix.right, 12);
    memcpy(scene_lights->shadow_axes[1], &ShadowDirectionMatrix.up, 12);
    memcpy(scene_lights->shadow_axes[2], &ShadowDirectionMatrix.at, 12);
    scene_lights->shadow_strength = ShadowStrength;
    if (!in_konquest) show_glows();
    if (in_konquest) {
        MkObj* hero = konquest_hero();
        for (int i = 0; i < count; i++) list[i].casts_shadow = hero && owners[i] == hero && list[i].bones;
        if (hero) scene_lights->shadow_floor = hero->ground_colls_y;
    }
    if (table && table->flags70 & 1) scene_lights->shadow_floor = level->ground;
    if (getenv("MKD_STATE") && listed++ == 0) list_state();
    if (in_konquest && getenv("MKD_PEOPLE")) for (int i = 0; i < count; i++) if (list[i].bones && list[i].bone_count > 8 && !list[i].flat_shadow) {      /* any figure that is drawn and does not stir */
        extern int exec_tick_ctr; extern void tour_stiff(void*, unsigned, const float*, int, int);
        int drawn = 0;
        for (int k = 0; k < list[i].material_count; k++) drawn |= !list[i].hidden && !list[i].materials[k].hidden && (list[i].order < 0x12 || list[i].materials[k].color[3] > 0);
        tour_stiff(atomics[i], owners[i]->oid, (float*)list[i].bones[0], list[i].bone_count * 16, drawn);
    }
    if (in_konquest && getenv("MKD_PEOPLE")) for (int i = 0; i < count; i++) if (i == 0 || owners[i] != owners[i - 1]) {       /* what is drawn though the game does not list it */
        extern int exec_tick_ctr; extern int get_game_state(void);
        static struct { unsigned oid; int inside, most; } told[64];
        static int n;
        int drawn = 0, same = 0, inside = get_game_state() == 0x14, k;
        for (int j = i; j < count && owners[j] == owners[i]; j++) drawn |= !list[j].hidden;
        if (!drawn || in_game_list(owners[i])) continue;
        for (int j = 0; j < i; j++) same += owners[j]->oid == owners[i]->oid && (j == 0 || owners[j] != owners[j - 1]) && !list[j].hidden && !in_game_list(owners[j]);
        for (k = 0; k < n && (told[k].oid != owners[i]->oid || told[k].inside != inside); k++) {}
        if (k == n && n < 64) { told[n].oid = owners[i]->oid; told[n].inside = inside; told[n++].most = 0; }
        if (k < n && same + 1 > told[k].most) { told[k].most = same + 1; printf("unlisted %d: kind %x, %d of them, indoors %d, at %.1f %.1f %.1f\n", exec_tick_ctr, owners[i]->oid, same + 1, inside, owners[i]->pos.value.x, owners[i]->pos.value.y, owners[i]->pos.value.z); }
    }
    if (in_konquest && getenv("MKD_PEOPLE")) for (int i = 0; i < count; i++) if (owners[i]->oid == 0xA002 && (i == 0 || owners[i] != owners[i - 1])) {
        extern void tour_person(MkObj*, float, int);
        float seen = 0;
        for (int k = 0; k < list[i].material_count; k++) if (!list[i].hidden && !list[i].materials[k].hidden && (list[i].order < 0x12 ? 1 : list[i].materials[k].color[3]) > seen) seen = list[i].order < 0x12 ? 1 : list[i].materials[k].color[3];      /* a solid figure is drawn whatever its alpha says */
        tour_person(owners[i], seen, in_game_list(owners[i]));
    }
}

/* For tools/check_parts.py: what the game's code left on each part. */
static void list_state(void) {
    for (int i = 0; getenv("MKD_FRAMES") && i < count; i++) if (owners[i]->oid >= 0xC000) {
        MkSobj *mine = MK_ATOMIC_PLUGIN(atomics[i])->sobj, *first = obj_first_sobj(owners[i]);
        printf("object %d %x sobjs %p %p frames %p %p %p flags %x pos %.2f %.2f %.2f frame at %.2f %.2f %.2f\n", i, owners[i]->oid, mine, first, owners[i]->frame, first ? first->frame : 0,
               atomics[i]->object.parent, first ? first->flags_word_08 : 0, first ? first->pos.x : 0, first ? first->pos.y : 0, first ? first->pos.z : 0,
               owners[i]->frame->modelling.pos.x, owners[i]->frame->modelling.pos.y, owners[i]->frame->modelling.pos.z);
    }
    for (int i = 0; getenv("MKD_BOUNDS") && i < count; i++) {
        NativeMesh* m = list[i].mesh; float a[3] = {1e9f, 1e9f, 1e9f}, b[3] = {-1e9f, -1e9f, -1e9f};
        for (unsigned v = 0; m && v < m->vertex_count; v++) for (int k = 0; k < 3; k++) { float x = m->vertices[v].pos[k]; if (x < a[k]) a[k] = x; if (x > b[k]) b[k] = x; }
        printf("part %d: %g..%g %g..%g %g..%g hidden %d\n", i, a[0], b[0], a[1], b[1], a[2], b[2], list[i].hidden);
    }
    for (int i = 0; i < count; i++) {
        MksobjPluginData* plug = MK_ATOMIC_PLUGIN(atomics[i]);
        MkSobj* s = plug->sobj;
        const RwMatrix* m = RwFrameGetLTM(atomics[i]->object.parent);
        if (getenv("MKD_END")) printf("%s alpha %g,%g,%g,%g blend %d %d pebbles %d fog %d oid %x ", list[i].materials->pixels && atomics[i]->geometry->matList.materials[0]->texture ? atomics[i]->geometry->matList.materials[0]->texture->name : "-",
            list[i].materials[0].color[0], list[i].materials[0].color[1], list[i].materials[0].color[2], list[i].materials[0].color[3], list[i].blend_from, list[i].blend_to, list[i].copy_count, s ? s->flags.bit09_0 : 0, owners[i]->oid);
        printf("state %d %08x %d %d %d %d %d %g %x %.2f %.2f %.2f\n", i, plug->flags, !list[i].hidden, s != 0, list[i].order,
               list[i].no_depth_write, list[i].no_depth_test, list[i].depth_bias, s ? s->render_flags : 0, m->pos.x, m->pos.y, m->pos.z);
    }
}

void arena_state(void) { list_state(); }
SceneModel* arena_parts(int* n) { *n = count; return list; }
