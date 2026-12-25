/* Disc files and their sections: the game's interface (mk_hwfile, section.c, asset.c) over the PS2 files in data/.
   Everything is read at once, so nothing here waits. */
#include "runtime/plyr_pdata.h"
#include "runtime/section.h"
#include "runtime/asset.h"
#include "runtime/image.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_hwfile.h"
#include "runtime/mk_mem.h"
#include "runtime/wide.h"
#include "assets.h"
#include "files.h"
#include "outfits.h"
#include "rw/rwstream.h"
#include "rw/batextur.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- files ---- */

typedef const DiscFile File;
static struct { MkHwFileRequest request; File* file; int at; } open_files[10];
extern void* arena_block(const char* name, int* size);

char* pathname_create(const char* name, int kind) { return (char*)name; }

MkHwFileRequest* mk_hwfile_open(const char* name, const char* mode) {
    File* f = disc_file(name);
    for (int i = 0; f && i < 10; i++) if (open_files[i].file == 0) { open_files[i].file = f; open_files[i].at = 0; return &open_files[i].request; }
    return 0;
}
static int slot_of(MkHwFileRequest* r) { return r ? (int)(((char*)r - (char*)open_files) / sizeof open_files[0]) : -1; }
void mk_hwfile_close(MkHwFileRequest* r) { if (r) open_files[slot_of(r)].file = 0; }
int mk_hwfile_tell(MkHwFileRequest* r) { return r ? open_files[slot_of(r)].at : -1; }
int mk_hwfile_seek(MkHwFileRequest* r, int offset, int origin) { if (r) open_files[slot_of(r)].at = origin == 1 ? open_files[slot_of(r)].at + offset : offset; return 0; }
void* mk_hwfile_read_async(MkHwFileRequest* r, int offset, void* to, int length) {
    static int done;
    File* f = r ? open_files[slot_of(r)].file : 0;
    if (f == 0 || offset < 0 || (size_t)offset > f->size) return 0;
    if ((size_t)offset + length > f->size) length = (int)(f->size - offset);
    return disc_read(f, to, offset, length) ? &done : 0;
}
int mk_hwfile_read(MkHwFileRequest* r, void* to, int length) {
    int at = mk_hwfile_tell(r);
    if (!mk_hwfile_read_async(r, at, to, length)) return -1;
    mk_hwfile_seek(r, length, 1);
    return length;
}
int mk_hwfile_is_file_ready(MkHwFileRequest* r) { return 1; }
int mk_hwfile_link_late_open_callback(MkHwFileRequest* r, MkHwFileOpenCallback c, void* a) { return 0; }
void mk_hwfile_busywait_dowork(void) {}
void mk_hwfile_free_request(void* c) {}
void mk_hwfile_cancel(void** c) {}
void mk_hwfile_wait_for_completion(void** c) {}
void mk_hwfile_wait_for_completion_or_null_request(void** c) {}
void sec_slot_file_wait_on_ssf(const MkFileEntry* f) {}

/* ---- sections ---- */

typedef struct Section {
    MkFileInfo* info;
    unsigned char* data;
    Member* members;
    int count;
    RwTexture** textures;       /* one a member, made when first asked for */
    struct Section* next;
    int outfit;                 /* which, if it is one */
    int red;                    /* with red lightning in it */
} Section;
typedef struct Slot { int handle; Section* first; int count, taken; } Slot;
static Slot slots[64];

static Slot* get_slot(int handle) {
    for (int i = 0; i < 64; i++) {
        if (!slots[i].taken) { slots[i].taken = 1; slots[i].handle = handle; }     /* 0 is a handle too */
        if (slots[i].handle == handle) return &slots[i];
    }
    fprintf(stderr, "too many section slots\n");
    abort();
}

static Section* nth(int handle, int n) {
    Section* s = get_slot(handle)->first;
    while (s && --n > 0) s = s->next;
    return s;
}

int is_section_loading_or_loaded(int handle, MkFileInfo* info) {
    int n = 1;
    for (Section* s = get_slot(handle)->first; s; s = s->next, n++) if (s->info == info) return n;
    return 0;
}

static Section* put(Slot* slot, MkFileInfo* info, File* f, unsigned int offset, unsigned int size) {
    Section *s = calloc(1, sizeof *s), **at = &slot->first;
    s->info = info;
    s->data = game_alloc(size);
    if (!disc_read(f, s->data, offset, size)) { game_free(s->data); free(s); return 0; }
    s->members = (Member*)(s->data + 28);
    s->count = ((unsigned int*)s->data)[4];
    s->textures = calloc(s->count, sizeof *s->textures);
    while (*at) at = &(*at)->next;
    *at = s; slot->count++;
    return s;
}
static Section* add(int handle, MkFileInfo* info) {
    const MkFileEntry* e;
    Slot* slot = get_slot(handle);
    File* f;
    if (info == 0 || info->name == 0 || get_current_ssf_file() == 0) return 0;      /* no name: only on the other disc */
    for (e = get_current_ssf_file() + 1; e->info && strcmp(e->info->name, info->name); e++) {}
    f = e->info ? disc_file(get_current_ssf_file()->info->name) : 0;
    if (f == 0) { fprintf(stderr, "section %s is not in %s\n", info->name, get_current_ssf_file()->info->name); return 0; }
    return put(slot, info, f, e->offset, e->size);
}

/* An outfit of Deadly Alliance's goes over the fighter's own files. */
static MkFileInfo over[2] = {{"outfits.ssf", 0, MK_FILE_TYPE_SECTION}, {"freak.ssf", 0, MK_FILE_TYPE_SECTION}};
static int is_outfit(const Section* s) { return s->info == &over[0] || s->info == &over[1]; }
static int outfit_on(Slot* slot) { return slot->first && slot->count > 1 && is_outfit(nth(slot->handle, slot->count)); }
static void put_outfit_on(int handle) {
    Slot* slot = get_slot(handle);
    int n = outfit_section(handle);
    unsigned int head[4];
    MkFileInfo* info = &over[n >= 24];
    File* f = n < 0 || slot->first == 0 ? 0 : disc_file(info->name);
    if (f && disc_read(f, head, 28 + 16 * (n % 24), 16)) { Section* s = put(slot, info, f, head[1], head[2]); if (s) s->outfit = n; }
}
/* Deadly Alliance's lightning by itself, for a Raiden who wears clothes of this game: 0 or 1 says for which player. It comes with that game's first outfit, whose trousers his are like.
   The slot it is in, or -1 without the file. */
int outfit_lightning_slot(int player) {
    int handle = 0x7D0000 + player;
    Slot* slot = get_slot(handle);
    unsigned int head[4];
    File* f = disc_file(over[0].name);
    if (slot->first) return handle;
    if (f == 0 || !disc_read(f, head, 28, 16)) return -1;
    Section* s = put(slot, &over[0], f, head[1], head[2]);
    lightning_red(2 + player, s ? s->data : 0);
    return s ? handle : -1;
}
/* the pictures of the character select, which come after the outfits themselves */
void outfit_load_pictures(int handle) {
    Slot* slot = get_slot(handle);
    unsigned int head[4];
    File* f = slot->first ? 0 : disc_file(over[0].name);
    if (f && disc_read(f, head, 28 + 16 * 24, 16)) put(slot, &over[0], f, head[1], head[2]);
}
static int outfit_right(int handle) {
    int n = outfit_section(handle);
    Slot* slot = get_slot(handle);
    if (!outfit_on(slot)) return n < 0;
    Section* s = nth(handle, slot->count);
    return s->outfit == n;
}

int add_art_section_async(int handle, MkFileInfo* info) {
    int n = is_section_loading_or_loaded(handle, info);
    return n ? n : add(handle, info) ? get_slot(handle)->count : 0;
}
void add_art_section(int handle, MkFileInfo* info) { add_art_section_async(handle, info); }
int load_art_section_async(int handle, MkFileInfo* info) {
    Slot* s = get_slot(handle);
    int player = handle == 0x3000B ? 0 : handle == 0x4000B ? 1 : -1, red = player >= 0 && outfit_dark_raiden(player);        /* his moves' pictures */
    if (s->first && s->first->info == info && s->count == 1 + outfit_on(s) && outfit_right(handle) && s->first->red == red) return 1;
    unload_section_slot(handle);
    Section* new = add(handle, info);
    if (new) new->red = red;
    if (player >= 0) lightning_red(player, new && red ? new->data : 0);
    put_outfit_on(handle);
    return 1;
}
void load_art_section(int handle, MkFileInfo* info) { load_art_section_async(handle, info); }
void load_art_section_by_name(int handle, const char* name) { MkFileInfo* i = find_section_by_name(name); if (i) load_art_section(handle, i); }
void load_art_section_by_name_async(int handle, const char* name) { load_art_section_by_name(handle, name); }
void add_art_section_by_name_async(int handle, const char* name) { MkFileInfo* i = find_section_by_name(name); if (i) add_art_section(handle, i); }

static int from_gamecube(Section* s) { return ((unsigned int*)s->data)[2]; }     /* tools/gamecube.c says so in there */

int add_anim_section_async(int handle, MkFileInfo* info, AnimScript** table, int again, int clear) {
    int n = again ? 0 : is_section_loading_or_loaded(handle, info);
    Section* s;
    /* The GameCube code expects one more animation in a fighter's file, a camera for 50 Hz, before the faces. Its own files have it. */
    int faces = -1;
    if (n) return n;
    s = add(handle, info);
    if (s == 0 || table == 0) return 0;
    for (int i = 0, to = 0; i < s->count; i++) {
        AnimScript* a = s->members[i].size ? (AnimScript*)(s->data + s->members[i].offset) : 0;
        if (faces < 0 && i == 48 && !strncmp(member_name(s->data, s->members, s->count, i), "FACE_REST", 9) && !from_gamecube(s)) { faces = i; table[to++] = 0; }
        if (a) a->palette_index = to;
        table[to++] = a;
    }
    return get_slot(handle)->count;
}
void add_anim_section_by_name_async(int handle, const char* name, AnimScript** table, int again, int clear) {
    MkFileInfo* i = find_section_by_name(name);
    if (i) add_anim_section_async(handle, i, table, again, clear);
}
void add_anim_section_by_name_async_pal(int handle, const char* name, AnimScript** table, int again, int clear) { add_anim_section_by_name_async(handle, name, table, again, clear); }
void add_anim_section_async_pal(int handle, MkFileInfo* i, AnimScript** table, int again, int clear) { add_anim_section_async(handle, i, table, again, clear); }

void wait_for_slot_load(int handle) {}
int get_slot_file_count(int handle) { return get_slot(handle)->count; }

/* The console took a while to load something over what it had let go. Here that is instant, while a fighter may still be
   easing out of an animation that was in there, so it is kept for two seconds more. */
static struct { unsigned char* data; int since; } leaving[16];
static void let_go(unsigned char* data) {
    extern int exec_tick_ctr;
    int room = 0;
    lightning_gone(data);
    for (int i = 0; i < 16; i++) {
        int age = exec_tick_ctr - leaving[i].since;
        if (leaving[i].data && (age < 0 || age > 120)) { game_free(leaving[i].data); leaving[i].data = 0; }
        if (leaving[i].data == 0) room = i;
        else if (leaving[room].data && leaving[i].since < leaving[room].since) room = i;
    }
    if (leaving[room].data) game_free(leaving[room].data);
    leaving[room].data = data; leaving[room].since = exec_tick_ctr;
}
void unload_section_slot(int handle) {      /* pictures stay: models on screen may still use them */
    Slot* slot = get_slot(handle);
    for (Section *s = slot->first, *next; s; s = next) { next = s->next; let_go(s->data); free(s->textures); free(s); }
    slot->first = 0; slot->count = 0;
}
void unload_section_slot_file(int handle, int file) {      /* always the last one: file counts from 1 */
    Slot* slot = get_slot(handle);
    if (file <= 1) { unload_section_slot(handle); return; }
    for (Section** at = &slot->first; *at; at = &(*at)->next) if (--file == 0) {
        Section* s = *at;
        *at = s->next; slot->count--;
        let_go(s->data); free(s->textures); free(s);
        return;
    }
}
int get_shared_art_section_for_player(MkObj* o) { return o->oid == 0x1001 ? 0x3000B : o->oid == 0x1002 ? 0x4000B : -1; }

int get_shared_art_section_for_plyr_pdata(PlyrPdata* p) { return p->plyr_num == 0 ? 0x3000B : p->plyr_num == 1 ? 0x4000B : -1; }

/* ---- what is in them ---- */

/* An item's name, looked for from the last section added to the first, as the game does. */
static int look(int handle, const char* name, Section** in) {
    if (handle == -1) return -1;
    for (int n = get_slot(handle)->count; n > 0; n--) {
        Section* s = nth(handle, n);
        if (s->info->type != MK_FILE_TYPE_SECTION) continue;
        for (int i = 0; i < s->count; i++)
            if (!strcmp(member_name(s->data, s->members, s->count, i), name)) { *in = s; return i; }
    }
    return -1;
}

/* The number the disc gives a picture file. */
static int section_number(Section* s) { return ((unsigned int*)s->data)[3]; }
unsigned int get_artid_of_named_item_in_slot(int handle, const char* name, int unused) {
    Section* s; int i = look(handle, name, &s);
    return i < 0 ? 0 : (unsigned int)section_number(s) << 16 | (i & 0xFFFF);
}
/* An id's upper half is the file's number on the disc; without such a file here, its place in the slot, or else the last. */
static Section* by_id(int handle, unsigned int id) {
    int n = get_slot(handle)->count - outfit_on(get_slot(handle)), file = id >> 16;
    for (Section* k = get_slot(handle)->first; k; k = k->next) if (section_number(k) == file && (int)(id & 0xFFFF) < k->count) return k;
    Section* s = nth(handle, file < 1 || file > n ? n : file);
    return s && (int)(id & 0xFFFF) < s->count ? s : 0;
}

void* load_named_binary_block(int handle, const char* name, int* size) {
    Section* s; int i = look(handle, name, &s);
    if (i < 0) return handle == 0x2001E ? arena_block(name, size) : 0;     /* that slot is the arena's */
    if (size) *size = s->members[i].size;
    return s->data + s->members[i].offset;
}
void* load_named_bloodpath_data_from_slot(int handle, const char* name) { return load_named_binary_block(handle, name, 0); }
void* load_named_cdf_data_from_slot(int handle, const char* name) { return load_named_binary_block(handle, name, 0); }
void* load_binary_block(int handle, unsigned int id, int* size) {
    Section* s = by_id(handle, id);
    if (s == 0) return 0;
    if (size) *size = s->members[id & 0xFFFF].size;
    return s->data + s->members[id & 0xFFFF].offset;
}

void* load_named_binary_block_from_file(int handle, int file, const char* name, int* size) {     /* files count from 1 */
    Section* s = nth(handle, file);
    for (int i = 0; s && i < s->count; i++) if (!strcmp(member_name(s->data, s->members, s->count, i), name)) {
        if (size) *size = s->members[i].size;
        return s->data + s->members[i].offset;
    }
    return 0;
}

static RwTexture* picture(Section* s, int i) {
    if (s == 0 || (s->members[i].type & 0x3FFFFFFF) - 2 > 1) return 0;      /* 2 a picture, 3 a model's texture */
    if (s->textures[i] == 0) {
        RwTexture* t = s->textures[i] = read_texture(s->data, s->members, i);
        const char* name = member_name(s->data, s->members, s->count, i);
        if (t && name && t->name[0] == 0) snprintf(t->name, sizeof t->name, "%s", name);       /* sprites.c knows the pictures of buttons by it */
    }
    return s->textures[i];
}
/* A picture's id starts with its file's number on the disc, counted over all picture files. A slot rarely holds more than
   one of those, so a number beyond the slot's own count means the last one. */
RwTexture* load_tga(int handle, unsigned int id) {
    Section* s = by_id(handle, id);
    return s ? picture(s, id & 0xFFFF) : 0;
}
RwTexture* load_named_tga_from_slot(int handle, const char* name) {
    if (getenv("MKD_NAMES")) { Section* t; if (look(handle, name, &t) < 0) fprintf(stderr, "no picture %s in %x\n", name, handle); }
    Section* s; int i = look(handle, name, &s);
    return i < 0 ? 0 : picture(s, i);
}
void load_art_section_language(int handle, MkFileInfo* info) { load_art_section(handle, info); }
void add_art_section_by_name_async_language(int handle, const char* name) { add_art_section_by_name_async(handle, name); }

/* The game's own effects are not drawn yet; the picture tables are kept so its code can go through the motions. */
/* The GameCube's lightning in the portal's sky is on plain blue, without any alpha: only what is not blue is lightning. */
static void clear_blue(RwTexture* t) {
    unsigned char* p = t->raster ? t->raster->unk04 : 0; int count = p ? t->raster->unk0C * t->raster->unk10 : 0, blue = 0;
    for (int i = 0; i < count; i++) { if (p[i * 4 + 3] != 255) return; blue += p[i * 4] < 40 && p[i * 4 + 1] < 40 && p[i * 4 + 2] > 190; }
    if (blue * 3 < count || count == 0) return;
    for (int i = 0; i < count; i++) { int light = p[i * 4] > p[i * 4 + 1] ? p[i * 4] : p[i * 4 + 1]; p[i * 4 + 3] = light < 24 ? 0 : (light - 24) * 255 / 231; }
}
static AniTextureControl* wiff(Section* s, int i) {
    AniTextureControl* c;
    int *head, first = 0;
    if (s == 0) return 0;
    c = get_ani_texture_control();
    if (c == 0) return 0;
    head = (int*)(s->data + s->members[i].offset);
    while (first < s->count && (s->members[first].type & 0x3FFFFFFF) != 3) first++;
    first += head[1];
    set_ani_texture_framerate(c, 1.0f);
    for (int f = 0; f < head[0]; f++) {
        RwTexture* t = first < s->count ? s->textures[first] : 0;
        if (t == 0 && first < s->count) {
            t = s->textures[first] = read_texture_and_alpha(s->data, s->members, first, from_gamecube(s) && head[2]);
            if (t && from_gamecube(s) && !head[2]) clear_blue(t);
        }
        first++;
        if (t == 0) { destroy_ani_texture_control(c); return 0; }
        set_ani_texture_numframes(c, f + 1);
        set_ani_texture_rwtexture(c, f, t);
        if (head[2]) first++;       /* on the PS2 the alpha is part of the picture */
    }
    return c;
}
AniTextureControl* load_named_wiff_from_slot(int handle, const char* name) { Section* s; int i = look(handle, name, &s); return i < 0 ? 0 : wiff(s, i); }
AniTextureControl* get_wiff_atc_block(int handle, unsigned int id) { return wiff(by_id(handle, id), id & 0xFFFF); }

MkObj* load_named_model_from_slot(int handle, const char* name, int type, int see_through) {
    Section* s; int i = look(handle, name, &s);
    if (i >= 0 && (type == 0x1001 || type == 0x1002)) {     /* the fighters themselves are drawn by stage.c */
        RpClump* clump = load_model_from(s->data, s->members, s->count, i);
        if (clump && is_outfit(s)) {
            Section* own = nth(handle, 1);
            for (int k = 0; k < own->count; k++) if (!strcmp(member_name(own->data, own->members, own->count, k), name)) {
                RpClump* first = load_model_from(own->data, own->members, own->count, k);
                if (first) { outfit_wounds(clump, first); RpClumpDestroy(first); }
                break;
            }
        }
        MkObj* object = clump ? get_mkobj(type, clump) : 0;
        if (object) MK_CLUMP_PLUGIN(clump)->owner = object;
        return object;
    }
    if (i >= 0) return add_scene_object(load_model_from(s->data, s->members, s->count, i), type);
    return load_arena_model(name, type);    /* the arena's file is read by arena.c */
}
/* One thing out of a model that holds many, and all that hangs on it, with the pictures it needs. */
RpClump* load_part_from_slot(int handle, const char* name, unsigned int id, const char* const* pictures) {
    extern const char* const* wanted_pictures;
    Section* s; int i = look(handle, name, &s);
    RwFrame* top = 0;
    if (i < 0) return 0;
    wanted_pictures = pictures;
    RpClump* clump = load_model_from(s->data, s->members, s->count, i);
    wanted_pictures = 0;
    if (clump == 0) return 0;
    for (RwLLLink *l = clump->atomicList.next, *next; l != &clump->atomicList; l = next) {
        RpAtomic* a = (RpAtomic*)((char*)l - offsetof(RpAtomic, inClumpLink));
        next = l->next;
        if ((MK_ATOMIC_PLUGIN(a)->flags & 0xFFF) == id && top == 0) top = a->object.parent;
    }
    for (RwLLLink *l = clump->atomicList.next, *next; l != &clump->atomicList; l = next) {
        RpAtomic* a = (RpAtomic*)((char*)l - offsetof(RpAtomic, inClumpLink));
        RwFrame* f = a->object.parent;
        next = l->next;
        while (f && f != top) f = f->object.parent;
        if (f && top) {
            if (getenv("MKD_WAYPOINTS")) { RwSphere* b = &a->geometry->morphTarget->sphere; printf("part around %.2f %.2f %.2f, %.2f wide\n", b->center.x, b->center.y, b->center.z, b->radius); }
            if (getenv("MKD_WAYPOINTS")) for (int k = 0; k < a->geometry->matList.numMaterials; k++) printf("part %x vertices %d picture %s\n", MK_ATOMIC_PLUGIN(a)->flags, a->geometry->numVertices, a->geometry->matList.materials[k]->texture ? a->geometry->matList.materials[k]->texture->name : "-");
            continue;
        }
        l->prev->next = l->next; l->next->prev = l->prev;
        RpAtomicDestroy(a);
    }
    return clump;
}
MkObj* load_named_model_for_bgnd(const char* name, int type, int see_through) { return load_arena_model(name, type); }
/* Weapons and the like: lit as the fighters are. */
MkObj* load_named_model_for_player(const char* name, PLYR_NUM player, int type, int flags) {
    extern int fighters_light;
    extern MkObj* plyr_obj;
    if (plyr_obj && plyr_obj->oid == 0xC022) return 0;      /* the fighters on the arcade tower carry nothing */
    int slot = player == 0 ? 0x3000A : 0x4000A;
    for (int k = 0; k < 2; k++) {
        Section* s; int i = look(slot + k, name, &s);
        if (i < 0) continue;
        fighters_light = 1;
        MkObj* o = add_scene_object(load_model_from(s->data, s->members, s->count, i), type);
        fighters_light = 0;
        return o;
    }
    fprintf(stderr, "the fighter's model %s was not found\n", name);
    return 0;
}
MkObj* load_model_from_slot(int handle, unsigned int id, int type) {
    Section* s = by_id(handle, id);
    return s ? add_scene_object(load_model_from(s->data, s->members, s->count, id & 0xFFFF), type) : 0;
}
MkObj* load_model_from_slot_transl(int handle, unsigned int id, int type) { return load_model_from_slot(handle, id, type); }
void* get_nav_data(int handle, unsigned int id) { return load_binary_block(handle, id, 0); }
void* get_cdf_data(int handle, unsigned int id) { return load_binary_block(handle, id, 0); }
