/* Loads a fighter with the game's own code and plays an animation on it. */
#include "rw/gcspecular.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_plugins.h"
#include "runtime/anim_types.h"
#include "runtime/anim_pdata.h"
#include "runtime/anim_api_ext.h"
#include "runtime/mk_struct.h"
#include "runtime/instance_api.h"
#include "platform/gcinstance.h"
#include "platform/main.h"
#include "math/mk_math.h"
#include "gameware/bamemory.h"
#include "rw/rphanim.h"
#include "rw/rpskin.h"
#include "rw/rpmatfx.h"
#include "rw/rwengine.h"
#include "rw/rwdevice.h"
#include "rw/batextur.h"
#include "rw/rtquat.h"
#include "rw/rwframe.h"
#include "rw/rwstream.h"
#include "rw/rpworld_registry.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_pdata.h"
#include "runtime/plyr_pdata.h"
#include "game/anim_tables.h"
#include "game/game_info.h"
#include "assets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Fighter {
    MkObj* object;
    RpClump* clump;
    AnimPdata* anim;
    SceneModel model;
    RpSkin* skin;
    RpHAnimHierarchy* skeleton;
    PlyrPdata player;
    GlobalMoveset definition;
    PlyrMirrorSlots slots;
    MkProc* body;
    float start[4][4];
    int placed;
} Fighter;
static Fighter fighters[STAGE_FIGHTERS];     /* the two players, then the partner each may have: Noob-Smoke is two people */
static int fighter_count;
static SceneLights lights = {   /* stand-in until arenas load */
    {{0.43f, -0.50f, 0.75f, 0}, {-0.8f, -0.2f, 0.56f, 0}}, {{0.75f, 0.75f, 0.72f, 0}, {0.15f, 0.17f, 0.22f, 0}}, {0, 0, 1, 0}, {0}, {0.3f, 0.3f, 0.32f, 0},
    {0.43f, -0.50f, 0.75f, 0}, {0.75f, 0.75f, 0.72f, 0}, {0}, {0.16f, 0.17f, 0.20f}, 0.05f, 100};

static RpAtomic* first_atomic(RpAtomic* atomic, void* out) { *(RpAtomic**)out = atomic; return atomic; }

static RwFrame* find_skeleton(RwFrame* frame, void* found) {
    RpHAnimHierarchy** out = found;
    if (*out == 0) *out = RpHAnimFrameGetHierarchy(frame);
    if (*out == 0) RwFrameForAllChildren(frame, find_skeleton, found);
    return frame;
}

extern int exec_tick_ctr;
static void publish(void) {
    for (int k = 0; k < fighter_count; k++) {
        Fighter* f = &fighters[k];
        if (f->object == 0) continue;
        for (int i = 0; i < f->model.bone_count; i++) {
            RwMatrix m;
            RwMatrixMultiply(&m, &f->skin->skinToBoneMatrices[i], &f->skeleton->pMatrixArray[i]);
            to_columns(f->model.bones[i], &m);
        }
        to_columns(f->model.world, RwFrameGetLTM(f->object->clumps[0]->object.parent));
        MkSobj* body = (MkSobj*)first_mkhdr(&f->object->sobj_list);
        RpGeometry* shape = body ? body->atomic->geometry : 0;
        for (int i = 0; shape && i < f->model.material_count; i++) {    /* the game shows the cut ends when it needs them */
            f->model.materials[i].hidden = mk_get_specular_material_plugin(shape->matList.materials[i])->flags.bits.hidden != 0;
            refresh_material(&f->model.materials[i], shape->matList.materials[i]);
            RwTexture* now = shape->matList.materials[i]->texture;
            if (now && now->raster) { f->model.materials[i].pixels = now->raster->unk04; f->model.materials[i].width = now->raster->unk0C; f->model.materials[i].height = now->raster->unk10; }    /* a beaten face takes another picture */
            /* pictures that move by themselves: the lamp on Kabal's back goes on and off that way, and Smoke smokes. Worked out from the
               game's clock, so that nothing of it is kept in the game's memory */
            const MkmaterialPluginData* plug = MK_MATERIAL_PLUGIN(shape->matList.materials[i]);
            if (plug->vec4 && plug->flags & 0x10000000) {
                f->model.materials[i].slide[0] = (float)fmod(exec_tick_ctr * (double)plug->vec4->u1, 1);
                f->model.materials[i].slide[1] = (float)fmod(exec_tick_ctr * (double)plug->vec4->v1, 1);
            }
        }
        f->model.hidden = f->object->flags.hidden;      /* crushed by a statue, or gone for a moment in a teleport */
        f->model.lights = own_lights(f->object, 0);
        f->model.glowed_on = (f->object->light_flags & 0x1000) != 0;
        LimbSet* limbs = body ? (LimbSet*)body->matrices : 0;
        f->model.limbs_off = limbs ? limbs->moved_bones & 0x7FFF : 0;
        for (int i = 0; i < 15; i++) if (f->model.limbs_off >> i & 1) to_columns(f->model.limb_worlds[i], &limbs->matrices[i]);
    }
}

/* ---- the player's animation processes, set up as the game does ---- */

static MkObj target;        /* only a place to look at, when there is no second fighter */
extern void start_bone_hierarchy_proc(void);
extern void update_mkobj(void* obj);
extern float p_animate(void);
extern MkPtr* bone_hierarchy_mkobj_list;
extern MkVtablePlyr vtbl_mkpdata_plyr;
extern MkVtableMkobj vtbl_mkobj;
extern MkProc* create_mkproc_headtracking(int pid, MkObj* obj, PlyrPdata* target);

static AnimPdata* bind(Fighter* f, MkProc* (*make)(int, MkProcEntryFn, AnimPdata**), MkProc** proc, unsigned int* instance) {
    AnimPdata* a = 0;
    MkProc* p = make(0x5002, p_anim_idle, &a);
    if (p == 0) return 0;
    a->obj = f->object; a->obj_instance = f->object->hdr.instance;
    a->owner = &f->player; a->owner_instance = f->player.instance;
    *proc = p; *instance = p->instance;
    return a;
}

static void load_hands(const char* path) {
    unsigned char* keep = asset_file;
    unsigned int size, count;
    size_t n;
    Member* m;
    char name[1024];
    const char* slash = strrchr(path, '/');
    snprintf(name, sizeof name, "%.*smisc_anims_list.ssf", slash ? (int)(slash - path + 1) : 0, path);
    asset_file = read_file(name, &n);
    if (asset_file == 0) { fprintf(stderr, "no hand animations: %s\n", name); asset_file = keep; return; }
    for (int s = 0; s < (int)((unsigned int*)asset_file)[4]; s++) {
        unsigned char* data = asset_section(s, &size, &m, &count);
        if (data) load_scripts(data, m, count, "HAND_", &shared_ani[SHARED_ANI_HAND_ANIMS], SHARED_ANI_COUNT - SHARED_ANI_HAND_ANIMS);
    }
    asset_file = keep;
}

extern MkFlippedBoneMap flipped_human_bones;

static int start_player(Fighter* f, const char* path) {
    Member* m;
    unsigned int size, count;
    f->player.vtbl = &vtbl_mkpdata_plyr; f->player.instance = 1 + (unsigned)(f - fighters);
    f->player.fighter_definition = &f->definition; f->player.mirror_slots = &f->slots;
    f->player.tracked_obj.obj = f->object; f->player.tracked_obj.instance = f->object->hdr.instance;
    for (int s = 0; s < (int)((unsigned int*)asset_file)[4]; s++) {
        unsigned char* data = asset_section(s, &size, &m, &count);
        if (data) load_scripts(data, m, count, "FACE_", f->player.face_animations, 26);
    }
    f->object->flipped_bone_map = &flipped_human_bones;
    if (f == fighters) { load_hands(path); start_bone_hierarchy_proc(); }
    mk_insert(&f->object->hdr, &bone_hierarchy_mkobj_list);
    f->anim = bind(f, create_mkproc_anim, &f->player.anim_proc, &f->player.anim_proc_instance);
    if (f->anim == 0) return 0;
    f->body = f->player.anim_proc;
    bind(f, create_mkproc_hand_anim, &f->player.left_hand_anim.proc, &f->player.left_hand_anim.instance);
    bind(f, create_mkproc_hand_anim, &f->player.field_7C.proc, &f->player.field_7C.instance);
    bind(f, create_mkproc_hand_anim, &f->player.right_hand_anim.proc, &f->player.right_hand_anim.instance);
    bind(f, create_mkproc_hand_anim, &f->player.field_84.proc, &f->player.field_84.instance);
    if (f->player.face_animations[0]) {
        bind(f, create_mkproc_face_anim, &f->player.face_anim.proc, &f->player.face_anim.instance);
        bind(f, create_mkproc_face_anim, &f->player.field_8C.proc, &f->player.field_8C.instance);
    }
    return 1;
}

static void face(Fighter* f, MkObj* at) {
    int tracking = f->player.his_obj != 0;
    f->player.his_obj = at;
    if (!tracking) create_mkproc_headtracking(0x6005, f->object, &f->player);
}

/* Without a second fighter: a point in the world to look at. */
void stage_look_at(const float at[3]) {
    if (fighter_count != 1) return;
    target.hdr.vtbl = (void*)&vtbl_mkobj; target.hdr.instance = 1; target.oid = 1;
    memcpy(&target.pos.value, at, 12);
    face(&fighters[0], &target);
}

/* Draws a fighter that the game's own code has loaded. */
int stage_adopt(int which, MkObj* object, AnimPdata* anim) {
    Fighter* f = &fighters[which];
    RpAtomic* atomic = 0;
    f->object = object; f->clump = object->clumps[0]; f->anim = anim; f->skeleton = 0;
    RpClumpForAllAtomics(object->clumps[0], first_atomic, &atomic);
    f->model.mesh = native_mesh(atomic->geometry);
    f->model.materials = read_materials(atomic->geometry, &f->model.material_count);
    f->model.order = 0x10; f->model.casts_shadow = 1;
    find_skeleton(object->clumps[0]->object.parent, &f->skeleton);
    f->skin = RpSkinGeometryGetSkin(atomic->geometry);
    f->model.bone_count = f->skin->numBones;
    f->model.bones = calloc(f->model.bone_count, sizeof *f->model.bones);
    if (which >= fighter_count) fighter_count = which + 1;
    return 1;
}
/* A fighter can be there alone, as on the ladder, and can be put in another's place. */
static void adopt_new(void) {
    for (int i = 0; i < STAGE_FIGHTERS; i++) {
        PlyrInfo* p = &g_game_info.players[i & 1];
        MkObj* now = p->mirror_a && p->mirror_a->hdr.instance && p->pdata ? p->mirror_a : 0;
        MkProc* anim = now ? p->pdata->anim_proc : 0;
        if (now && i >= 2) {
            now = p->pdata->sidekick_available ? MK_HDR_LIVE(p->pdata->sidekick_obj, p->pdata->sidekick_instance) : 0;
            anim = p->pdata->sidekick_anim_proc;
        }
        if (now == fighters[i].object && (now == 0 || now->clumps[0] == fighters[i].clump)) continue;
        if (now && anim && now->clumps[0]) stage_adopt(i, now, (AnimPdata*)pdata_of_proc(anim)); else fighters[i].object = 0;
    }
}
void stage_publish(void) { adopt_new(); publish(); }

/* Hands Scorpion's spear to cursor.c, which draws the mouse pointer from it. */
static RpAtomic* spear_part(RpAtomic* atomic, void* unused) {
    int count;
    SceneMaterial* materials = read_materials(atomic->geometry, &count);
    cursor_part(native_mesh(atomic->geometry), materials, count);
    return atomic;
}
void stage_pointer(const char* path) {
    unsigned char* keep = asset_file;
    size_t size;
    asset_file = read_file(path, &size);
    RpClump* clump = asset_file ? load_model("SPEAR") : 0;
    if (clump) RpClumpForAllAtomics(clump, spear_part, 0);
    asset_file = keep;
}

/* Loads a fighter; the stance may be named, or the first one found is used. */
int stage_start(const char* path, const char* stance_name, int palette) {
    Fighter* f = &fighters[fighter_count];
    RpClump* clump;
    RpAtomic* atomic = 0;
    AnimScript* stance;
    int tags[256];
    size_t size;
    int n = 0;
    asset_file = read_file(path, &size);
    if (asset_file == 0) { fprintf(stderr, "cannot open %s\n", path); return 0; }
    if (fighter_count >= 2 || (fighter_count == 0 && !start_engine())) return 0;

    asset_palette = palette;
    clump = load_model("COSTUME");
    asset_palette = 0;
    if (clump == 0) { fprintf(stderr, "COSTUME did not load\n"); return 0; }
    RpClumpForAllAtomics(clump, first_atomic, &atomic);
    f->model.mesh = native_mesh(atomic->geometry);
    f->model.materials = read_materials(atomic->geometry, &f->model.material_count);

    f->object = get_mkobj(0x5000 + fighter_count, clump);
    MK_CLUMP_PLUGIN(clump)->owner = f->object;
    f->model.order = 0x10; f->model.casts_shadow = 1;
    f->object->flags.bit0A_6 = fighter_count == 1;    /* the one on the right plays everything mirrored */
    for (int i = 0; i <= 0x2D; i++) tags[n++] = 0x1000 + i;
    tags[n++] = 0x1036; tags[n++] = 0x1037; tags[n++] = 1;
    for (int i = 0; i < 4; i++) tags[n++] = -1;
    for (int i = 6; i <= 10; i++) tags[n++] = i;
    tags[n++] = 0x2001; tags[n++] = 0;
    if (!build_bones_tbl(f->object, tags)) { fprintf(stderr, "no skeleton\n"); return 0; }
    find_skeleton(clump->object.parent, &f->skeleton);
    f->skin = RpSkinGeometryGetSkin(atomic->geometry);
    f->model.bone_count = f->skin->numBones;
    f->model.bones = calloc(f->model.bone_count, sizeof *f->model.bones);

    stance = 0;
    for (int k = 0; k < (int)((unsigned int*)asset_file)[4]; k++) {
        Member* m; unsigned int count, size;
        unsigned char* data = asset_section(k, &size, &m, &count);
        for (unsigned int i = 0; data && i < count && stance == 0; i++) {
            const char* name = member_name(data, m, count, i);
            if (strncmp(name, "STANCE__", 8) == 0 && (stance_name == 0 || strcmp(name + 8, stance_name) == 0)) stance = (AnimScript*)(data + m[i].offset);
        }
    }
    if (stance == 0) { fprintf(stderr, "no stance animation\n"); return 0; }
    if (!start_player(f, path)) return 0;
    /* where the arena's scripts look for the fighters */
    PlyrInfo* info = fighter_count ? &g_game_info.plyr1 : &g_game_info.plyr0;
    info->mirror_a = f->object; info->pdata = &f->player; info->plyr_num = fighter_count;
    f->player.plyr_info = info; f->player.plyr_num = fighter_count;
    fighter_count++;
    exec_tick_ctr++;
    if (!getenv("MKD_REST")) {
        set_anim_script(f->anim, stance, 0x20);
        xfer_proc(f->body, p_animate);
    }
    /* the animation carries the fighter, so the hips sit at the object's own place, as in the game */
    f->anim->root_movement_weight = 0.0f; f->anim->obj_movement_weight = 1.0f;
    if (fighter_count == 2) { face(&fighters[0], fighters[1].object); face(&fighters[1], fighters[0].object); }
    game_speed = 0.0f;
    mkproc_dispatch();
    publish();
    printf("fighter: %u vertices, %u triangles, %d materials, %d bones; %s: %u frames, %d tracks\n",
           f->model.mesh->vertex_count, f->model.mesh->index_count / 3, f->model.material_count, f->model.bone_count,
           stance->name, stance->frame_count, stance->track_count);
    return 1;
}


void stage_step(float frames) {
    set_game_speed(frames);
    exec_tick_ctr++;
    mkproc_dispatch();
    for (int i = 0; i < fighter_count; i++) update_mkobj(fighters[i].object);
    publish();
}

static void put(Fighter* f) {
    f->object->pos.value.x = f->start[3][0]; f->object->pos.value.y = f->start[3][1]; f->object->pos.value.z = f->start[3][2];
    f->object->ang.x = 0; f->object->ang.y = atan2f(f->start[2][0], f->start[2][2]); f->object->ang.z = 0;
    f->object->flags.airborne = 1; f->object->flags.angular_velocity_enabled = 1;   /* follow pos and ang */
    update_mkobj(f->object);
}

void stage_place(int which, const float world[4][4]) {
    if (which >= fighter_count) return;
    memcpy(fighters[which].start, world, sizeof fighters[which].start);
    fighters[which].placed = 1;
    put(&fighters[which]);
    publish();
}

/* Plays from the start to the given frame of the given loop of the first fighter's stance, one game tick at a
   time, and then puts everyone back in place. A second frame moves the other fighter on to that point. */
void stage_play(int loops, float frame, float other) {
    float last = -1;
    AnimPdata* anim = fighters[0].anim;
    for (int guard = 0; guard < 100000; guard++) {
        if (loops <= 0 && anim->frame >= frame) break;
        if (loops <= 0 && anim->frame + 1 >= frame && other >= 0 && fighter_count == 2) fighters[1].anim->frame = other - 1;
        stage_step(1.0f);
        if (anim->frame < last) loops--;
        last = anim->frame;
    }
    for (int i = 0; i < fighter_count; i++) if (fighters[i].placed) put(&fighters[i]);
    publish();
}

/* Writes the skeleton at every tick of one loop, after some loops of play, for checking against the reference. */
int stage_dump(int which, const char* path) {
    Fighter* f = &fighters[which];
    FILE* out = fopen(path, "wb");
    int steps = (int)(f->anim->script->frame_count - 1);
    int head[2] = {steps, f->model.bone_count};
    if (out == 0) return 0;
    stage_play(2, 0, -1);
    fwrite(head, 4, 2, out);
    for (int i = 0; i < steps; i++) {
        float at = f->anim->frame;
        fwrite(&at, 4, 1, out);
        for (int b = 0; b < f->model.bone_count; b++) {
            float m[4][4];
            to_columns(m, &f->skeleton->pMatrixArray[b]);
            fwrite(m, sizeof m, 1, out);
        }
        stage_step(1.0f);
    }
    fclose(out);
    return 1;
}

SceneModel* stage_model(int which) { return which < fighter_count && fighters[which].object ? &fighters[which].model : 0; }
void stage_head(int which, float at[3]) {       /* a little above a fighter's head, for the tests' close-ups */
    Vec head; get_bone_world_pos(fighters[which].object, 0x10, &head);
    at[0] = head.x; at[1] = head.y + 0.2f; at[2] = head.z;
}
SceneLights* stage_lights(void) { return &lights; }
