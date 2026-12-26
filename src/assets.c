/* Reads the game's section files and models with the game's own code. */
#include <math.h>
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
#include "assets.h"
#include "runtime/wide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char* asset_file;
int asset_palette;      /* which of a fighter's same-named art sections to take: 0 usual, 1 the other colours */
extern RpClump* inplaceClumpStreamRead(RWbastreamUnk02* stream);
extern int limb_meat_chunk_list[29];
extern void hide_material(RpMaterial* material);

/* ---- section files: kept in host tables so another version's art can be swapped in ---- */

unsigned char* asset_section(int index, unsigned int* size, Member** members, unsigned int* count) {
    unsigned int* head = (unsigned int*)asset_file;
    Member* m = (Member*)(asset_file + 28);
    if (index >= (int)head[4]) return 0;
    *size = m[index].size;
    unsigned char* data = asset_file + m[index].offset;
    unsigned int* inner = (unsigned int*)data;
    if (inner[0] != head[0]) return 0;
    *members = (Member*)(data + 28);
    *count = inner[4];
    return data;
}

const char* member_name(unsigned char* data, Member* members, unsigned int count, unsigned int i) {
    return (const char*)(members + count) + members[i].name;
}

void* find_member(const char* name, unsigned char** owner, Member** list, unsigned int* list_count, unsigned int* size) {
    unsigned int n, count;
    Member* m;
    int skip = asset_palette;
    for (int s = 0; s < (int)((unsigned int*)asset_file)[4]; s++) {
        unsigned char* data = asset_section(s, &n, &m, &count);
        if (data == 0) continue;
        for (unsigned int i = 0; i < count; i++) {
            if (strcmp(member_name(data, m, count, i), name) == 0) {
                if (skip-- > 0) break;
                if (owner) { *owner = data; *list = m; *list_count = count; }
                if (size) *size = m[i].size;
                return data + m[i].offset;
            }
        }
    }
    return 0;
}

static RwTexture* keep_texture(RwTexture* t, void* d) { RwTexDictionaryRemoveTexture(t); return t; }

static RwTexture* read_one_texture(unsigned char* data, Member* m, int i) {
    RWbastreamUnk03 memory;
    RWbastreamUnk02* stream;
    RwTexture* texture = 0;
    unsigned char* p = data + m[i].offset;
    /* a length-prefixed name and the size come first */
    memory.unk00 = p + 1 + p[0] + 8;
    memory.unk04 = m[i].size - (1 + p[0] + 8);
    native_file_start = data;
    stream = RwStreamOpen(3, 1, &memory);
    if (_inplaceNativeTextureRead(stream, &texture) && texture) {
        memset(texture->name, 0, sizeof texture->name);
        memcpy(texture->name, p + 1, p[0] < 31 ? p[0] : 31);
        if (texture->raster) memcpy(&texture->raster->unk28, p + 1 + p[0], 8);      /* the size that flat pictures are laid out by */
    }
    RwStreamClose(stream, 0);
    return texture;
}

/* The GameCube keeps some pictures' alpha in a second picture, right after the first: NAME_alpha for a model's, and
   one of the same name for flat ones. */
static int alpha_follows(unsigned char* data, Member* m, int i) {
    unsigned int count = ((unsigned int*)data)[4], type = m[i].type & 0x3FFFFFFF;
    if (i + 1 >= (int)count || type != (m[i + 1].type & 0x3FFFFFFF)) return 0;
    const unsigned char *a = data + m[i].offset, *b = data + m[i + 1].offset;
    if (type == 2) return ((unsigned int*)data)[2] && !strcmp(member_name(data, m, count, i), member_name(data, m, count, i + 1))
        && strcmp(member_name(data, m, count, i), "HUD_IMAGE");      /* what the Krypt calls every picture it hides */
    return type == 3 && a[0] && b[0] == a[0] + 6 && !strncasecmp((const char*)a + 1, (const char*)b + 1, a[0]) && !strncasecmp((const char*)b + 1 + a[0], "_alpha", 6);
}

/* The dark Raiden's lightning is red: what is blue or violet turns red, as bright as it was, and the white core gets a tinge of it. */
static const unsigned char* red_section[4];         /* the files whose lightning that goes for */
void lightning_red(int place, const unsigned char* section) { red_section[place] = section; }
void lightning_gone(const unsigned char* section) { for (int i = 0; i < 4; i++) if (red_section[i] == section) red_section[i] = 0; }
static void turn_red(RwTexture* t, const unsigned char* section, const char* name) {
    static const char* const all[] = {"RD_PF_LIGHTNING", "RAIDEN_PROJECTILE", "RD_RAIDEN_BOLT", "RD_LIGHTENING", "RD_RAIDEN_PROJECTILE", "RD_NIGHTWOLF_BOLT", "TELE_ENERGY", "ELE_BOLT", "PHOTON", "ELECTRICSPARK",
        "TEXTURE_", "DA_ARC", "DA_SPARK", "WEAPON_SPARK", "SBSPLASH"};       /* the last is a white cloud, which the game tints */
    int here = 0, lightning = 0;
    for (size_t k = 0; k < sizeof red_section / sizeof *red_section; k++) here |= red_section[k] == section;
    for (size_t k = 0; here && k < sizeof all / sizeof *all; k++) lightning |= !strncmp(name, all[k], strlen(all[k]));
    if (!lightning || t->raster->unk04 == 0) return;
    strcpy(t->mask, RED_LIGHTNING);      /* nothing reads this name; particles.c turns blue tints red by it */
    if (!strcmp(name, "SBSPLASH")) return;
    unsigned char* p = t->raster->unk04;
    for (int n = t->raster->unk0C * t->raster->unk10; n-- > 0; p += 4) {
        int high = p[0] > p[1] ? p[0] : p[1], low = p[0] < p[1] ? p[0] : p[1];
        if (p[2] > high) high = p[2];
        if (p[2] < low) low = p[2];
        p[0] = high; p[1] = p[2] = low * low * 3 / (4 * 255);
    }
}

RwTexture* read_texture(unsigned char* data, Member* m, int i) { return read_texture_and_alpha(data, m, i, alpha_follows(data, m, i)); }

RwTexture* read_texture_and_alpha(unsigned char* data, Member* m, int i, int with_alpha) {
    RwTexture *t = read_one_texture(data, m, i), *a = t && t->raster && with_alpha ? read_one_texture(data, m, i + 1) : 0;
    if (a && a->raster) {
        int w = t->raster->unk0C, h = t->raster->unk10, aw = a->raster->unk0C, ah = a->raster->unk10;
        unsigned char *to = t->raster->unk04, *from = a->raster->unk04;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) to[(y * w + x) * 4 + 3] = from[((y * ah / h) * aw + x * aw / w) * 4 + 1];
        free(from); a->raster->unk04 = 0; RwTextureDestroy(a);
    }
    if (t && t->raster) turn_red(t, data, member_name(data, m, ((unsigned int*)data)[4], i));
    return t;
}

const char* const* wanted_pictures;     /* only these are read for the next model; 0: all */
static int picture_wanted(const unsigned char* p) {
    if (wanted_pictures == 0) return 1;
    for (int i = 0; wanted_pictures[i]; i++) if (strlen(wanted_pictures[i]) == p[0] && !strncasecmp(wanted_pictures[i], (const char*)p + 1, p[0])) return 1;
    return 0;
}
RpClump* load_model_from(unsigned char* data, Member* m, unsigned int count, int which) {
    RWbastreamUnk03 memory;
    RWbastreamUnk02* stream;
    RwTexDictionary *old = RwTexDictionaryGetCurrent(), *textures;
    RpClump* clump = 0;
    int* range = (int*)(data + m[which].offset);

    textures = RwTexDictionaryCreate();
    RwTexDictionarySetCurrent(textures);
    for (unsigned int i = 0, n = 0; i < count; i++) {
        if ((m[i].type & 0x3FFFFFFF) != 3) continue;
        if ((int)n >= range[0] && (int)n <= range[1] && picture_wanted(data + m[i].offset)) {
            RwTexture* texture = read_texture(data, m, i);
            if (texture) RwTexDictionaryAddTexture(textures, texture);
        }
        n++;
    }
    native_file_start = data;
    memory.unk00 = (unsigned char*)(range + 2);
    memory.unk04 = m[which].size - 8;
    stream = RwStreamOpen(3, 1, &memory);
    if (RwStreamFindChunk(stream, 0x10, 0, 0)) clump = inplaceClumpStreamRead(stream);
    RwStreamClose(stream, 0);
    RwTexDictionarySetCurrent(old);
    RwTexDictionaryForAllTextures(textures, keep_texture, 0);
    RwTexDictionaryDestroy(textures);
    if (clump) for (RwLLLink* l = clump->atomicList.next; l != &clump->atomicList; l = l->next) {
        RpAtomic* atomic = (RpAtomic*)((char*)l - offsetof(RpAtomic, inClumpLink));
        NativeMesh* mesh = atomic->geometry->repEntry ? *(NativeMesh**)(atomic->geometry->repEntry + 1) : 0;
        int kind = MK_ATOMIC_PLUGIN(atomic)->pipeline_type;
        if (mesh == 0 || !mesh->from_gamecube) continue;
        mesh->from_gamecube = 0; mesh->halved = kind == 0x304 ? 2 : 1;
        for (unsigned int i = 0; i < mesh->vertex_count; i++) {
            NativeVertex* v = &mesh->vertices[i];
            if (kind == 0x303) for (int c = 0; c < 3; c++) v->pos[c] *= 2;
            if (kind >= 0x300 && kind <= 0x303) memset(v->color, 255, 4);       /* moved by bones and lit: their own colours are not used */
            if (kind == 0x304) v->color[3] = (v->color[3] + 1) / 2;             /* 255 is full in these */
        }
    }
    return clump;
}

RpClump* load_model(const char* name) {
    unsigned char* data;
    Member* m;
    unsigned int count;
    unsigned char* at = find_member(name, &data, &m, &count, 0);
    int which = 0;
    if (at == 0) return 0;
    while (data + m[which].offset != at || strcmp(member_name(data, m, count, which), name)) which++;
    return load_model_from(data, m, count, which);
}

/* Fills a table with a section's animations in file order; empty entries stay empty. */
void load_scripts(unsigned char* data, Member* m, unsigned int count, const char* prefix, AnimScript** table, int room) {
    for (unsigned int i = 0, n = 0; i < count && (int)n < room; i++) {
        if ((m[i].type & 0x3FFFFFFF) != 5 || strncmp(member_name(data, m, count, i), prefix, strlen(prefix))) continue;
        table[n++] = m[i].size ? (AnimScript*)(data + m[i].offset) : 0;
    }
}

unsigned char* read_file(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    unsigned char* p;
    if (f == 0) return 0;
    fseek(f, 0, SEEK_END); *size = ftell(f); rewind(f);
    p = game_alloc(*size);
    if (fread(p, 1, *size, f) != *size) { game_free(p); p = 0; }
    fclose(f);
    return p;
}

/* ---- engine ---- */

static void* rw_alloc(unsigned int n, unsigned int hint) { return game_alloc(n); }
static void rw_free(void* p) { game_free(p); }
static void* rw_realloc(void* p, unsigned int n, unsigned int hint) { return game_realloc(p, n); }
static void* rw_calloc(unsigned int a, unsigned int b) { return game_alloc((size_t)a * b); }

int start_engine(void) {
    static RWbamemoryUnk02 memory;
    RwEngineOpenParams parameters = {0};
    memory.unk00 = (void*)rw_alloc; memory.unk04 = (void*)rw_free;
    memory.unk08 = (void*)rw_realloc; memory.unk0C = (void*)rw_calloc;
#define NEED(x) if (!(x)) { fprintf(stderr, "engine start failed at %s\n", #x); return 0; }
    NEED(RwEngineInit(&memory, 0, 0x48000));
    NEED(RpWorldPluginAttach());
    NEED(RpSkinPluginAttach());
    RtAnimInitialize();
    NEED(RpHAnimPluginAttach());
    NEED(RpSpecularPluginAttach());
    NEED(RpMatFXPluginAttach());
    NEED(RpClumpMkobjPluginAttach());
    NEED(RpAtomicMksobjPluginAttach());
    NEED(RpMaterialMkmaterialPluginAttach());
    NEED(RpColorSetPluginAttach());
    NEED(RwEngineOpen(&parameters));
    NEED(RwEngineStart());
#undef NEED
    mkptr_list = game_alloc((size_t)get_mkptr_count() * sizeof(MkPtr));
    init_free_mkptrs();
    return 1;
}

int engine_start(void) { return start_engine(); }

/* The highlight, which the game's code can change at any time. */
extern int mode_of_play;        /* 7 is Konquest, whose people have clothes under the same numbers */
int ice_is_added;
static const float ice_added[3] = {0.5f, 0.58f, 0.45f};       /* measured beside the PS2's */
void refresh_material(SceneMaterial* s, RpMaterial* m) {
    MkmaterialPluginData* plug = MK_MATERIAL_PLUGIN(m);
    SpecularMaterialPluginData* extra = mk_get_specular_material_plugin(m);
    unsigned char* tint = (unsigned char*)&plug->tint;
    /* the console's 128 is full strength, so a bright tint reaches twice that; only the picture itself has a limit */
    float shine = plug->field_04 > 0.0f ? 2.0f * fminf(m->surface.specular, 1.0f) : 0.0f;
    s->shine_limit = shine > 1.0f ? 1.0f / shine : 1.0f;
    RwTexture* saved = mode_of_play == 7 ? 0 : extra->saved_texture;      /* in Konquest: what someone wore before */
    RwTexture* mirror = saved ? saved : extra->texture;
    /* the game keeps three highlight pictures and takes the nearest */
    for (int c = 0; c < 3; c++) s->shine[c] = (tint[c] < 0x40 ? 0x40 : tint[c]) / 255.0f * shine;
    s->shine[3] = plug->field_04 >= 32.5f ? 40.0f : plug->field_04 >= 17.5f ? 25.0f : 10.0f;
    s->iced = saved != 0;
    if (saved && ice_is_added) { s->iced = 2; for (int c = 0; c < 3; c++) s->shine[c] = tint[c] / 255.0f * ice_added[c]; s->shine_limit = 1; }      /* Motor Kombat's is laid over the colours, each part's in its own tint */
    /* set by the fighter's script. Measured: -0.05 raises the PS2's depth by 65.5 of 65535, and that depth is a quarter of 1 / distance */
    s->nearer = plug->z_bias * -0.08f;
    if (getenv("MKD_BIAS") && plug->z_bias != 0) printf("bias %s %08x %g\n", m->texture ? m->texture->name : "-", plug->flags, plug->z_bias);
    s->mirror = mirror && mirror->raster ? mirror->raster->unk04 : 0;
    if (getenv("MKD_SHINE")) printf("shine %s %08x power %.1f: %.2f %.2f %.2f %.0f iced %d mirror %s tint %02x%02x%02x spec %.2f raster %p %dx%d\n", m->texture ? m->texture->name : "-", plug->flags, plug->field_04, s->shine[0], s->shine[1], s->shine[2], s->shine[3], s->iced, mirror ? mirror->name : "-", tint[0], tint[1], tint[2], m->surface.specular, m->texture ? (void*)m->texture->raster : 0, m->texture && m->texture->raster ? m->texture->raster->unk0C : 0, m->texture && m->texture->raster ? m->texture->raster->unk10 : 0);
    s->mirror_width = s->mirror ? mirror->raster->unk0C : 0;
    s->mirror_height = s->mirror ? mirror->raster->unk10 : 0;
}

/* What shines with HDR on, by the names of its pictures. */
static float glare_of(const char* name) {
    static const struct { const char* name; float much; } some[] = {
        {"katana_trail", 6},        /* Scorpion's, made of flames */
        {"st_bolt", 2}, {"st_lightning01", 2}, {"pt_bolt", 2}, {"qfc_webbeam", 1}, {"qfc_weblaser", 1}, {"tv_sun", 1}, {"lw_glow", 1},
        {"hf_liquidmetl", 0.7f}, {"hf_liquidpour", 1}, {"hf_farslab", 0.7f}, {"bl_coals", 0.7f}, {"kt_bowlember", 0.7f}, {"rd_ember", 0.7f}, {"rd_ember_lod", 0.7f},
        {"cy_potember", 0.7f}, {"lw_lavam", 0.5f}, {"kp_lava", 0.5f}, {"kp_lavatop", 0.5f}, {"lm_lava", 0.5f}};
    size_t n = strlen(name);
    for (size_t i = 0; i < sizeof some / sizeof *some; i++) if (!strcasecmp(name, some[i].name)) return some[i].much;
    if (n > 6 && !strcasecmp(name + n - 6, "_trail")) return 1.5f;
    if ((n > 4 && !strcasecmp(name + n - 4, "fire")) || (n > 5 && !strcasecmp(name + n - 5, "firea"))) return 2;
    return 0;
}
static const RwTexture* picture_named(const RpGeometry* g, const char* name) {
    for (int i = 0; i < g->matList.numMaterials; i++) { const RwTexture* t = g->matList.materials[i]->texture; if (t && !strcmp(t->name, name)) return t; }
    return 0;
}
/* Eyes that glow with HDR on. Most fighters' are balls of their own, which take their colour from one corner of the head's picture: a BALL painted in a circle or a WHOLE rectangle. Smoke's are what is RED
   in his mask, and so are the dark Raiden's, who has a red corner. Where there is nothing but a painted face, a SPOT glows on its eye, or a PAIR on both. */
enum { BALL, RED, WHOLE, SPOT, PAIR };
static void give_eyes(SceneMaterial* s, const RpGeometry* g, const char* name) {
    static const struct { const char *name, *beside; float part[4], gaze[4]; int kind, yellow; float around[4]; } all[] = {
        {"sc_head", 0, {0.85f, 0.83f, 1, 1}, {1, 0.96f, 0.85f, 0.6f}},                       /* Scorpion */
        {"head", "stuff", {0.445f, 0.525f, 0.665f, 0.75f}, {1, 0.96f, 0.85f, 0.6f}},
        {"sz_head", 0, {0, 0, 0.14f, 0.125f}, {0.8f, 0.93f, 1, 0.6f}},                       /* Sub-Zero */
        {"alt_sz_head", 0, {0.86f, 0.86f, 1, 1}, {0.8f, 0.93f, 1, 0.6f}},
        {"sm_mask", 0, {0.33f, 0.28f, 0.67f, 0.41f}, {1, 0.09f, 0.05f, 0.8f}, RED},          /* Smoke */
        {"head", "body_remix", {0.3f, 0.66f, 0.7f, 0.79f}, {1, 0.09f, 0.05f, 0.8f}, RED},
        {"SI_face", 0, {0.835f, 0.785f, 0.99f, 0.925f}, {0.93f, 0.9f, 1, 0.6f}},             /* Sindel */
        {"head", "armleg", {0.805f, 0.795f, 1, 1}, {1, 0.98f, 0.62f, 0.6f}, BALL, 1},        /* Tanya; Ashrah's pictures have the same names, with her white hat there */
        {"head", "banner", {0, 0, 0.155f, 0.16f}, {1, 0.98f, 0.9f, 0.6f}},                   /* Hotaru */
        {"head", "body", {0.025f, 0.71f, 0.093f, 0.748f}, {1, 0.98f, 0.9f, 0.6f}, SPOT, 1},   /* in the shadow of his helmet, whose gold is in the corner */
        {"head", "mask", {0.795f, 0, 0.975f, 0.115f}, {0.94f, 0.95f, 1, 0.6f}, WHOLE},       /* Havik */
        {"nb2_head", 0, {0.025f, 0.37f, 0.155f, 0.495f}, {0.94f, 0.95f, 1, 1}, WHOLE, 0, {0.32f, 0.06f, 0.68f, 0.32f}},    /* under a hood that hides them from most sides: they light up the face around them */
        {"sk_head", 0, {0.345f, 0.2f, 0.659f, 0.278f}, {1, 0.09f, 0.05f, 0.8f}, PAIR},       /* Shao Kahn */
        {"alt_sk_head", 0, {0.228f, 0.204f, 0.542f, 0.28f}, {1, 0.09f, 0.05f, 0.8f}, PAIR},
        {"rd_face", "rd_hat", {0.91f, 0.88f, 1, 1}, {1, 0.09f, 0.05f, 0.8f}, RED},           /* Raiden, dark in this game */
        {"alt_rd_face", 0, {0.91f, 0.88f, 1, 1}, {1, 0.09f, 0.05f, 0.8f}, RED},
        {"rd_face", "rd_gold", {0.795f, 0.03f, 0.925f, 0.18f}, {0.72f, 0.88f, 1, 0.6f}},     /* and as he was in Deadly Alliance */
        {"alt_skin_gold", 0, {0.32f, 0.275f, 0.455f, 0.41f}, {0.72f, 0.88f, 1, 0.6f}},
        {"nb_skin", 0, {0, 0, 0.135f, 0.31f}, {0.9f, 0.86f, 1, 0.6f}, WHOLE},                /* Noob as a shadow */
        {"nb1_skin", 0, {0, 0, 0.135f, 0.31f}, {0.9f, 0.86f, 1, 0.6f}, WHOLE}};              /* and as a man */
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(name, all[i].name) && (all[i].beside == 0 || picture_named(g, all[i].beside))) {
        const unsigned char* middle = s->pixels + 4 * ((int)(0.9f * s->height) * s->width + (int)(0.9f * s->width));
        if (all[i].yellow && middle[2] > middle[0] - 25) continue;
        memcpy(s->eyes, all[i].part, sizeof s->eyes); memcpy(s->gaze, all[i].gaze, sizeof s->gaze); s->eye_kind = all[i].kind; memcpy(s->around, all[i].around, sizeof s->around);
        break;
    }
}

SceneMaterial* read_materials(RpGeometry* geometry, int* count_out) {
    int count = *count_out = geometry->matList.numMaterials;
    SceneMaterial* list = calloc(count, sizeof *list);
    for (int i = 0; i < count; i++) {
        RpMaterial* m = geometry->matList.materials[i];
        MkmaterialPluginData* plug = MK_MATERIAL_PLUGIN(m);
        SceneMaterial* s = &list[i];
        unsigned int id = plug->flags & 0xFFF;
        unsigned char* tint = (unsigned char*)&plug->tint;
        if (m->texture != 0) {
            s->pixels = m->texture->raster->unk04;
            s->width = m->texture->raster->unk0C;
            s->height = m->texture->raster->unk10;
            s->sampling = m->texture->filter_flags;
            s->glare = glare_of(m->texture->name); give_eyes(s, geometry, m->texture->name);
        }
        if (RpMatFXMaterialGetEffects(m) == 4 || RpMatFXMaterialGetEffects(m) == 6) {
            int from = 0, to = 0;
            RwTexture* second = RpMatFXMaterialGetDualTexture(m);
            RpMatFXMaterialGetDualBlendModes(m, &from, &to);
            if (second && (from == 1 || from == 5 && (to == 6 || to == 2))) {   /* zero, source alpha: only ever darkens; or an ordinary see-through layer; or one that adds light */
                s->shadow_covers = from != 5 ? 0 : to == 2 ? 2 : 1;
                s->shadow = second->raster->unk04;
                s->shadow_width = second->raster->unk0C;
                s->shadow_height = second->raster->unk10;
                s->shadow_sampling = second->filter_flags;
            } else fprintf(stderr, "a second texture with blend %d %d is not drawn\n", from, to);
        }
        s->color[0] = m->color.red / 255.0f * fminf(m->surface.diffuse, 1);
        s->color[1] = m->color.green / 255.0f * fminf(m->surface.diffuse, 1);
        s->color[2] = m->color.blue / 255.0f * fminf(m->surface.diffuse, 1);
        s->boost = fmaxf(m->surface.diffuse, 1);     /* 100 on some clothes: always fully lit */
        s->color[3] = m->color.alpha / 255.0f;
        for (int c = 0; c < 3; c++) s->ambient[c] = (m->surface.ambient > 1.0f ? 1.0f : m->surface.ambient);
        refresh_material(s, m);
        s->two_sided = (plug->flags & 0x08000000) != 0;
        s->blended = (plug->flags & 0x40000000) != 0;
        s->order = (plug->flags >> 16) & 0xFF;
        s->limb = (int)((plug->flags & 0xBFF) / 10) - 1;        /* as the console's skin drawing works it out */
        if (s->limb >= 15) s->limb = -1;
        for (int k = 0; mode_of_play != 7 && RpSkinGeometryGetSkin(geometry) && limb_meat_chunk_list[k] > -1; k++)      /* a fighter's; scenery uses the same numbers for other things */
            if (id == (unsigned int)limb_meat_chunk_list[k]) { s->hidden = 1; hide_material(m); }
        if (getenv("MKD_VERBOSE") && plug->extra) {
            printf("list %2d: %d;", i, plug->extra->field_00);
            for (int k = 0; k < plug->extra->count; k++) printf(" %d", plug->extra->data[k]);
            printf("\n");
        }
        if (getenv("MKD_VERBOSE") && RpMatFXMaterialGetEffects(m)) {
            int from = 0, to = 0; RwTexture* second = 0;
            if (RpMatFXMaterialGetEffects(m) == 4) { second = RpMatFXMaterialGetDualTexture(m); RpMatFXMaterialGetDualBlendModes(m, &from, &to); }
            printf("effect %d second %s blend %d %d\n", RpMatFXMaterialGetEffects(m), second ? second->name : "-", from, to);
        }
        if (getenv("MKD_VERBOSE"))
            printf("material %2d %-14s flags %08x power %.1f tint %02x%02x%02x color %02x%02x%02x%02x amb %.2f spec %.2f diff %.2f %s\n",
                   i, m->texture ? m->texture->name : "-", plug->flags, plug->field_04, tint[0], tint[1], tint[2],
                   m->color.red, m->color.green, m->color.blue, m->color.alpha,
                   m->surface.ambient, m->surface.specular, m->surface.diffuse, s->hidden ? "hidden" : "");
    }
    return list;
}

void to_columns(float out[4][4], const RwMatrix* m) {
    float r[4][4] = {{m->right.x, m->right.y, m->right.z, 0}, {m->up.x, m->up.y, m->up.z, 0},
                     {m->at.x, m->at.y, m->at.z, 0}, {m->pos.x, m->pos.y, m->pos.z, 1}};
    memcpy(out, r, sizeof r);
}

