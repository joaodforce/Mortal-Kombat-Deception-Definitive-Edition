/* Waypoints in Konquest: places to find, to wake with the button that talks, and then to travel between from the map.
   All of this is ours. Each is one of Chaosrealm's teleporters made smaller, with its lights in the colour of the realm: dark until it
   is woken, then bright, with light and sparks rising from it. Those are the objective's beam in another colour. Which ones are found is kept in the story's save, in bytes that the game leaves alone. */
#include "game/collision.h"
#include "game/game_info.h"
#include "game/konquest.h"
#include "game/konquest_items.h"
#include "game/konquest_pdata.h"
#include "game/konquest_save.h"
#include "game/settings.h"
#include "platform/display_metrics.h"
#include "platform/io.h"
#include "runtime/image.h"
#include "runtime/outlive.h"
#include "libmkparticle/pfx2d.h"
#include "runtime/fonts.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_pebble.h"
#include "runtime/section.h"
#include "rw/rpworld_types.h"
#include "scene.h"
#include "native.h"
#include "waypoints.h"
#include "quests.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAD_SLOT = 0x7D0000, PAD_KIND = 77, NOTE_TEXT = 0x9F10, NOTE_LAYER = 0xB, KOINS = 100, SPARKS = 24 };     /* KOINS: what waking one brings */
#define SMALLER 0.42f       /* the real ones are 11 metres wide */
#define REACH 3.0f
#define TOP 0.36f         /* of its rim, where he stands */

/* The place of each in this list is its place in the save: new ones go at the end, up to WAYPOINT_ROOM. */
const Waypoint waypoints[] = {
#include "waypoints.inc"
};
const int waypoint_count = sizeof waypoints / sizeof *waypoints;

extern MkFileInfo sec_kon_chaosrealm_1_obj;
extern struct KonquestRegionAsset konquest_region_data[9];
extern MkObj* konquest_hero(void);
extern MkObj* load_named_model_from_slot(int slot, const char* name, int type, int see_through);
extern struct UvScrollControl* sobj_start_uv_scroll(MkObj* owner, MkSobj* part, float u1, float v1, float u2, float v2);
extern int get_konquest_game_mode(void), mode_of_play;
extern RpClump* load_part_from_slot(int handle, const char* name, unsigned int id, const char* const* pictures);
extern MkObj* add_scene_object(RpClump* clump, int type);
extern void load_ssf(const struct MkFileEntry* table);
extern void konquest_waypoint_sound(int which), konquest_waypoint_koins(int color, int amount), konquest_waypoint_map(void);
extern void obj_set_color_for_all_materials(MkObj* obj, const RwRGBA* color);

static struct { MkObj* object; unsigned int instance; } pad[2], glow, sparks;     /* the pads still asleep, and the others */
static int map_open;
static int note_left, near_now = -1, flash, flashing = -1;

static unsigned char* byte_of(int i) { struct KonquestProfileSave* p = p1_profile_konquest; return i < 16 ? &p->waypoints_a[i / 8] : &p->waypoints_b[i / 8 - 2]; }
int waypoint_found(int i) { return p1_profile_konquest && i >= 0 && i < WAYPOINT_ROOM && *byte_of(i) >> (i & 7) & 1; }
int waypoints_on(void) { return !(game_settings.extras & EXTRA_NO_WAYPOINTS); }

/* The realm's colour: near that of its name on the screen, and unlike the green of the teleporters that Chaosrealm has */
static const unsigned char realm_colour[8][3] = {{70, 170, 255}, {70, 170, 255}, {70, 170, 255}, {255, 60, 25}, {30, 255, 200}, {170, 70, 255}, {255, 215, 110}, {255, 80, 190}};

typedef struct { MkObj* object; unsigned int instance; } Latch;
static MkObj* alive(const void* latch) { const Latch* l = latch; return l->object && l->object->hdr.instance == l->instance ? l->object : 0; }
static void keep(void* latch, MkObj* o) { Latch* l = latch; l->object = o; l->instance = o->hdr.instance; }

static struct { CollisionObj* object; unsigned int instance; float y; } steps[WAYPOINT_ROOM * 2];       /* what he stands on; level with the ground while the setting is off */
static int were_on;
static void set_steps(void) {
    were_on = waypoints_on();
    for (int i = 0; i < WAYPOINT_ROOM * 2; i++) if (steps[i].object && steps[i].object->hdr.instance == steps[i].instance)
        for (int k = 0; k < 4; k++) steps[i].object->shape.quad.vertices[k].value.y = steps[i].y + (were_on ? TOP : 0);
}

static int parts_grey;      /* 0, 1: a pad's lights in the colour, asleep or awake; 2: a glow without a colour */
static RpMaterial* recolour(RpMaterial* m, void* none) {
    const unsigned char* c = realm_colour[konquest_pdata->region_index & 7];
    RwRaster* r = m->texture ? m->texture->raster : 0;
    unsigned char* p = r ? r->unk04 : 0;
    int lava = m->texture && !strcasecmp(m->texture->name, "MT_PLAIN");
    for (int i = 0; p && i < r->unk0C * r->unk10; i++, p += 4) {
        int most = p[0] > p[1] ? p[0] : p[1], least = p[0] < p[1] ? p[0] : p[1];
        if (p[2] > most) most = p[2];
        if (p[2] < least) least = p[2];
        if (parts_grey == 2) { p[0] = p[1] = p[2] = most; continue; }
        if (most - least < 60 && !lava) continue;        /* metal */
        float light = most / (lava ? 170.0f : 230.0f) * (parts_grey ? 1 : 0.13f);
        for (int k = 0; k < 3; k++) { float v = c[k] * light; if (parts_grey && light > 0.8f) v += (light - 0.8f) * 200; p[k] = v > 255 ? 255 : v; }
    }
    return m;
}
static RpAtomic* recolour_part(RpAtomic* a, void* none) {
    for (int i = 0; i < a->geometry->matList.numMaterials; i++) {
        int seen = 0;
        for (int k = 0; k < i; k++) seen |= a->geometry->matList.materials[k]->texture == a->geometry->matList.materials[i]->texture;
        if (!seen) recolour(a->geometry->matList.materials[i], 0);
    }
    if (parts_grey == 2 || !a->geometry->repEntry) return a;
    /* Its glass and the light on it are painted red and yellow in the model itself */
    const unsigned char* c = realm_colour[konquest_pdata->region_index & 7];
    NativeMesh* mesh = *(NativeMesh**)(a->geometry->repEntry + 1);
    for (unsigned int i = 0; mesh && i < mesh->vertex_count; i++) {
        unsigned char* p = mesh->vertices[i].color;
        int most = p[0] > p[1] ? p[0] : p[1], least = p[0] < p[1] ? p[0] : p[1];
        if (p[2] > most) most = p[2];
        if (p[2] < least) least = p[2];
        if (most - least < 30) continue;
        for (int k = 0; k < 3; k++) p[k] = most * (c[k] + 255) / 510 * (parts_grey ? 1 : 0.3f);
    }
    return a;
}

/* One model in many places */
static void in_places(MkObj* o, int count) {
    for (MkPtr* p = o->sobj_list; p; p = p->next) { MkSobj* s = (MkSobj*)p->hdr; PebbleData* d = create_pebble_userdata(s, count, 0); if (d) d->count = 0; }
}

static MkObj* beam_in_colour(void) {
    const unsigned char* c = realm_colour[konquest_pdata->region_index & 7];
    RwRGBA colour = {c[0], c[1], c[2], 255};
    MkObj* o = load_named_model_from_slot(0x60030, "BEAM", 0x8039, 1);
    if (o == 0) return 0;
    o->flags.airborne = 1;
    obj_create_sobjs(o);
    parts_grey = 2;
    RpClumpForAllAtomics(o->clumps[0], recolour_part, 0);
    obj_set_color_for_all_materials(o, &colour);
    for (int part = 1; part <= 2; part++) {
        MkSobj* s = obj_find_sobj_by_id(o, part);
        if (s == 0) continue;
        sobj_set_priority(s, part == 1 ? 0x14 : 0xB);
        sobj_start_uv_scroll(o, s, 0, part == 1 ? 0.01f : -0.01f, 0, 0);
        s->flags.bit09_7 = 1; s->flags.bit09_0 = 1;
    }
    return o;
}

void waypoints_load(void) {
    static const char* const lights[] = {"TOMB_DETAIl", "CR_METAL_01", "WC_POD_RIM", "MT_PLAIN", "MTP_GLASS", 0};
    int region = konquest_pdata->region_index;
    memset(pad, 0, sizeof pad); memset(&glow, 0, sizeof glow); memset(&sparks, 0, sizeof sparks);
    note_left = map_open = 0; near_now = flashing = -1; flash = 0;
    if (getenv("MKD_WAYPOINTS") && atoi(getenv("MKD_WAYPOINTS")) == 2) { memset(p1_profile_konquest->waypoints_a, 255, 2); memset(p1_profile_konquest->waypoints_b, 255, 3); }     /* a test */
    memset(steps, 0, sizeof steps);
    if (getenv("MKD_WAYPOINTS") && atoi(getenv("MKD_WAYPOINTS")) == 3) game_settings.extras |= EXTRA_NO_WAYPOINTS;
    if (getenv("MKD_WAYPOINTS")) { int n = 0; for (int i = 0; i < waypoint_count; i++) n += waypoint_found(i); printf("region %d, been to %x, %d found\n", region, p1_profile_konquest->regions_dirty, n); }
    if (region < 1 || region > 7) return;
    load_ssf(sec_kon_chaosrealm_1_obj.table);
    load_art_section(PAD_SLOT, &sec_kon_chaosrealm_1_obj);
    for (int i = 0; i < 2; i++) {
        RpClump* clump = load_part_from_slot(PAD_SLOT, "OBJECTS", PAD_KIND, lights);
        MkObj* o = clump ? add_scene_object(clump, 0x1004) : 0;
        if (o == 0) continue;
        o->light_flags = 1;
        parts_grey = i;
        RpClumpForAllAtomics(clump, recolour_part, 0);
        insert_fgnd_mkobj(o);
        obj_create_sobjs(o);
        in_places(o, waypoint_count);
        keep(&pad[i], o);
    }
    unload_section_slot(PAD_SLOT);
    load_ssf(konquest_region_data[region].fight_files);
    MkObj* o = beam_in_colour();
    if (o) { in_places(o, waypoint_count); insert_fgnd_mkobj(o); keep(&glow, o); }
    o = beam_in_colour();
    if (o) { in_places(o, SPARKS * 4); insert_fgnd_mkobj(o); keep(&sparks, o); }
}

/* In the tile's own list, so that they come and go with its walls */
void waypoints_collide(int tile, MkPtr** list) {
    if (!alive(&pad[0])) return;
    for (int i = 0; i < waypoint_count; i++) {
        const Waypoint* w = &waypoints[i];
        Vec at = {w->x, w->y, w->z};
        if (w->region != konquest_pdata->region_index || get_tile_from_position(&at) != tile) continue;
        for (int turn = 0; turn < 2; turn++) {      /* a floor to step on: two squares for its eight sides */
            CollisionShape shape;
            memset(&shape, 0, sizeof shape);
            shape.type = 4;
            for (int k = 0; k < 4; k++) {
                float a = w->angle + (k + turn * 0.5f) * 1.5707963f;
                Vec corner = {w->x + sinf(a) * 5.0f * SMALLER, w->y + (waypoints_on() ? TOP : 0), w->z + cosf(a) * 5.0f * SMALLER};
                shape.quad.vertices[k].value = corner;
            }
            CollisionObj* c = add_shape_to_global_collision_list(&shape, 0);
            if (c == 0) continue;
            mk_insert(&c->hdr, list);
            steps[i * 2 + turn].object = c; steps[i * 2 + turn].instance = c->hdr.instance; steps[i * 2 + turn].y = w->y;
        }
    }
}

/* count: how many there are before this one; none without a place */
static void put(MkObj* o, int part, int count, const Vec* at, float turn, float wide, float high) {
    for (MkPtr* p = o->sobj_list; p; p = p->next) {
        MkSobj* s = (MkSobj*)p->hdr;
        PebbleData* d = MK_HDR_LIVE((PebbleData*)s->bound_hdr, s->bound_instance);
        if (d == 0) continue;
        if (part && (s->id_flags & 0xFFF) != part) { d->count = 0; continue; }
        d->count = count + (at != 0);
        if (at == 0) continue;
        RwMatrix* m = &d->pebbles[count].matrix;
        float c = cosf(turn), n = sinf(turn);
        RwMatrixSetIdentityMacro(m);
        m->right.x = c * wide; m->right.z = -n * wide; m->up.y = high; m->at.x = n * wide; m->at.z = c * wide;
        m->pos.x = at->x; m->pos.y = at->y; m->pos.z = at->z;
    }
}

static void note(const char* text, int ticks) {
    del_string_obj_by_id(NOTE_TEXT);
    note_left = ticks;
    if (text) string_center_xy(NOTE_TEXT, 6, text, screen_width / 2, 0x48, NOTE_LAYER);
}

/* The one he stands before, or -1 */
static int before_him(void) {
    MkObj* hero = konquest_hero();
    if (!waypoints_on() || !hero || !alive(&pad[0]) || get_konquest_game_mode() != 0 || g_game_info.flag_bits.controllers_disabled) return -1;
    for (int i = 0; i < waypoint_count; i++) {
        const Waypoint* w = &waypoints[i];
        if (w->region == konquest_pdata->region_index && hypotf(w->x - hero->pos.value.x, w->z - hero->pos.value.z) < REACH) return i;
    }
    return -1;
}

void waypoints_tick(void) {
    static char prompt[64];
    static int beats;
    int count[2] = {0, 0}, lit = 0, flying = 0;
    MkObj *light = alive(&glow), *dust = alive(&sparks);
    beats++;
    if (were_on != waypoints_on()) set_steps();
    if (alive(&pad[0]) && alive(&pad[1])) {
        if (flash > 0 && --flash == 0) flashing = -1;
        for (int i = 0; i < waypoint_count; i++) {
            const Waypoint* w = &waypoints[i];
            Vec at = {w->x, w->y, w->z};
            if (!were_on || w->region != konquest_pdata->region_index) continue;
            KonquestTileRecord* tile = get_nth_tile_struct(get_tile_from_position(&at));
            if (tile == 0 || !tile->visible) continue;
            int is = waypoint_found(i);
            at.y += 0.02f;
            put(pad[is].object, 0, count[is]++, &at, w->angle, SMALLER, SMALLER);
            if (!is || get_konquest_game_mode() != 0) continue;
            float grow = i == flashing ? sinf(flash / 90.0f * 3.1415927f) : 0, breath = 0.5f + 0.5f * sinf(beats * 0.03f + i);
            if (light) put(light, 1, lit++, &at, beats * 0.004f, 1.25f + grow * 0.4f, 0.045f + breath * 0.01f + grow * 0.6f);
            for (int k = 0; dust && k < SPARKS && flying < SPARKS * 4; k++) {       /* each climbs in a wide turn and thins out */
                float life = fmodf(beats / (150.0f - grow * 60) + k * 0.618034f, 1), round = k * k * 1.7f + life * 1.6f, away = (0.2f + 0.8f * fmodf(k * 0.37f, 1)) * 4.4f * SMALLER;
                float size = sinf(life * 3.1415927f) * (0.02f + 0.012f * (k % 3));
                Vec spot = {w->x + sinf(round) * away, w->y + 0.15f + life * (2.0f + k % 4 * 0.35f + grow * 2), w->z + cosf(round) * away};
                put(dust, 1, flying++, &spot, round, size, size * 0.35f);
            }
        }
        for (int i = 0; i < 2; i++) put(pad[i].object, 0, count[i], 0, 0, 0, 0);
        if (light) {
            const unsigned char* c = realm_colour[konquest_pdata->region_index & 7];
            float strong = 0.3f + 0.08f * sinf(beats * 0.03f) + (flashing >= 0 ? 0.6f * sinf(flash / 90.0f * 3.1415927f) : 0);
            RwRGBA colour = {c[0], c[1], c[2], 255 * strong};
            put(light, 1, lit, 0, 0, 0, 0);
            obj_set_color_for_all_materials(light, &colour);
        }
        if (dust) put(dust, 1, flying, 0, 0, 0, 0);
    }
    if (map_open) return;
    int now = before_him();
    if (note_left > 0) { if (--note_left == 0) { note(0, 0); near_now = -1; } else return; }
    if (now == near_now) return;
    near_now = now;
    if (now < 0) { note(0, 0); return; }
#ifdef MKD_PS2
    const char button = '{';
#else
    const char button = '+';
#endif
    snprintf(prompt, sizeof prompt, "%c  %s", button, waypoint_found(now) ? "Travel" : "Unlock waypoint");
    note(prompt, 0);
}

/* The button that talks. 1: it was for a waypoint */
int waypoints_press(void) {
    static char told[96];
    int i = before_him();
    if (i < 0) return 0;
    if (waypoint_found(i)) { note(0, 0); near_now = -2; konquest_waypoint_map(); return 1; }
    *byte_of(i) |= 1 << (i & 7);
    konquest_waypoint_sound(0);
    konquest_waypoint_koins((waypoints[i].region - 1) % 6, KOINS);
    snprintf(told, sizeof told, "Waypoint unlocked: %s", waypoints[i].name);
    note(told, 180);
    flash = 90; flashing = i;
    if (getenv("MKD_WAYPOINTS")) printf("waypoint %d %s unlocked\n", i, waypoints[i].name);
    return 1;
}

/* ---- the map ---- */

static OUTLIVES int under_way;      /* one more than the waypoint in the realm that loads now */
static ScreenObj* pictures[WAYPOINT_ROOM];
static int chosen = -1, shown_region, may_leave, beat, map_left;

void waypoint_stand(int i, float at[4]) {
    const Waypoint* w = &waypoints[i];
    at[0] = w->x; at[1] = w->y + TOP; at[2] = w->z; at[3] = w->angle;
}
void waypoints_set_out(int to) { under_way = to + 1; }
int waypoints_arriving(void) { return under_way - 1; }
int waypoints_chosen(void) { return chosen; }
const char* waypoints_map_name(int region) {
    static const char* const names[] = {"", "earthrealm", "earthrealm", "netherrealm", "chaosrealm", "outworld", "orderrealm", "edenia", "nexus"};
    static char name[40];
    snprintf(name, sizeof name, "kon_%s_%d_map.sec", names[region], region == 2 ? 2 : 1);
    return name;
}

static int from_here(void) {
    extern int get_konq_profile_value(int type, int index);
    MkObj* hero = konquest_hero();
    return waypoints_on() && konquest_pdata->region_index > 0 && hero && hero->pos.value.x < 900        /* the insides of houses lie far away */
        && !(konquest_pdata->region_index == 6 && get_konq_profile_value(0, 201) && !get_konq_profile_value(0, 214));       /* Seido's jail */
}
/* Realms he has been to, with something found there. The first Earthrealm is a time that is over. */
static int may_go(int region) {
    if (region == konquest_pdata->region_index) return 1;
    if (region < 2 || region > 7 || !may_leave || konquest_pdata->region_index == 1 || !(p1_profile_konquest->regions_dirty >> (region - 1) & 1)) return 0;
    for (int i = 0; i < waypoint_count; i++) if (waypoints[i].region == region && waypoint_found(i)) return 1;
    return 0;
}
static int next_region(void) { for (int i = 1; i <= 8; i++) { int r = (shown_region + i - 1) % 8 + 1; if (may_go(r)) return r; } return shown_region; }

/* where the word Quests stands: beside the next realm, if there is one */
static int quests_at(void) { return waypoints_on() && from_here() && next_region() != shown_region ? 0x100 + 130 : 0x100; }

static void map_words(void) {
    static char line[80], realm[64];
#ifdef MKD_PS2
    const char go = '{', turn = '[', quests = ']';
#else
    const char go = '+', turn = '[', quests = '<';
#endif
    static char list[32];
    int turns = waypoints_on() && from_here() && next_region() != shown_region;
    del_string_obj_by_id(NOTE_TEXT);
    PfxFontSlot* font = &font_table[6].slot;       /* the GameCube's letters have no picture for this button: as much room as its L has */
    if (font->metrics && font->metrics->glyphs[quests - 0x20].advance == 0) font->metrics->glyphs[quests - 0x20] = font->metrics->glyphs[']' - 0x20];
    snprintf(list, sizeof list, "%c  Quests", quests);
    string_center_xy(NOTE_TEXT, 6, list, map_left + quests_at(), screen_height - 0x28, 0x1E);
    if (!waypoints_on()) return;
    if (!from_here()) snprintf(line, sizeof line, "No way to travel from here");
    else if (chosen >= 0) snprintf(line, sizeof line, "%c  Travel to %s", go, waypoints[chosen].name);
    else snprintf(line, sizeof line, shown_region == konquest_pdata->region_index ? "Unlock more waypoints to travel" : "No waypoints here yet");
    if (line[0]) string_center_xy(NOTE_TEXT, 6, line, map_left + 0x100, 0x18, 0x1E);
    if (turns) {
        static const char* const names[] = {"", "", "Earthrealm", "Netherrealm", "Chaosrealm", "Outworld", "Orderrealm", "Edenia", "the Nexus"};
        snprintf(realm, sizeof realm, "%c  Look at %s", turn, names[next_region()]);
        string_center_xy(NOTE_TEXT, 6, realm, map_left + 0x100 - 80, screen_height - 0x28, 0x1E);
    }
}

void waypoints_map_open(void) {
    extern int konquest_portal_open(void);
    map_open = 1;
    chosen = -1; may_leave = konquest_pdata->region_index == 8 || konquest_portal_open();
    note(0, 0); near_now = -2;
    memset(pictures, 0, sizeof pictures);
}
void waypoints_map_add(int i, ScreenObj* picture) { if (i < WAYPOINT_ROOM) pictures[i] = picture; }

/* The nearest is chosen at first: on a waypoint, the next nearest. */
void waypoints_map_drawn(int region, int left) {
    MkObj* hero = konquest_hero();
    float least = 1e9f;
    shown_region = region; map_left = left; chosen = -1;
    for (int i = 0; i < waypoint_count && from_here(); i++) if (pictures[i] && waypoint_found(i)) {
        float d = region == konquest_pdata->region_index ? hypotf(waypoints[i].x - hero->pos.value.x, waypoints[i].z - hero->pos.value.z) : 0;
        if (d < REACH + 1 && region == konquest_pdata->region_index) continue;      /* he stands on it */
        if (d < least) { least = d; chosen = i; }
    }
    map_words();
}

static void colour(ScreenObj* o, int r, int g, int b, int a) {
    for (int i = 0; i < 4; i++) { o->pfx2d->verts[i].r = r; o->pfx2d->verts[i].g = g; o->pfx2d->verts[i].b = b; o->pfx2d->verts[i].a = a; }
}

int waypoints_map_step(int port) {
    static const int ways[4][3] = {{12, 0, 1}, {14, 0, -1}, {15, -1, 0}, {13, 1, 0}};     /* up, down, left, right */
    float x, y;
    int before = chosen, over = -1;
    beat++;
    native_asks(2);
    if (quests_up()) return 0;
    if (check_switch_edge(port, 0)) { quests_open(shown_region, 1); return 0; }
    int moved = pointer_at(&x, &y);
    x *= screen_width; y = (1 - y) * screen_height;
    for (int i = 0; i < WAYPOINT_ROOM; i++) if (pictures[i]) {
        ScreenObj* o = pictures[i];
        int found = waypoint_found(i), can = found && from_here();
        float pulse = i == chosen ? 0.75f + 0.25f * sinf(beat * 0.12f) : 0.75f;
        if (!found) colour(o, 110, 110, 110, 170);
        else if (i == chosen) colour(o, 255 * pulse, 205 * pulse, 40 * pulse, 255);
        else colour(o, 60, 140, 255, 255);
        if (!can) continue;
        native_button(o->x - 4, o->y - 4, 40, 40, 6);
        if (x >= o->x - 4 && x < o->x + 36 && y >= o->y - 4 && y < o->y + 36) over = i;
    }
    if (from_here() && next_region() != shown_region) native_button(map_left + 0x100 - 80 - 115, screen_height - 0x30, 230, 0x28, 2);
    native_button(map_left + quests_at() - 60, screen_height - 0x30, 120, 0x28, 0);
    native_button(0, 0, screen_width, screen_height, 4);
    if (moved && over >= 0) chosen = over;
    for (int w = 0; w < 4; w++) if (chosen >= 0 && check_switch_edge(port, ways[w][0])) {
        float best = 1e9f; int to = -1;
        for (int i = 0; i < WAYPOINT_ROOM; i++) if (pictures[i] && i != chosen && waypoint_found(i)) {
            float dx = pictures[i]->x - pictures[chosen]->x, dy = pictures[i]->y - pictures[chosen]->y;
            float along = dx * ways[w][1] + dy * ways[w][2], aside = fabsf(dx * ways[w][2]) + fabsf(dy * ways[w][1]);
            if (along > 0 && along + aside * 2 < best) { best = along + aside * 2; to = i; }
        }
        if (to >= 0) chosen = to;
    }
    if (chosen != before) { konquest_waypoint_sound(2); map_words(); }
    if (check_switch_edge(port, 6)) return chosen >= 0 ? WAYPOINTS_GO : WAYPOINTS_CLOSE;
    if (check_switch_edge(port, 2) && from_here() && next_region() != shown_region) { memset(pictures, 0, sizeof pictures); return next_region(); }
    if (check_switch_edge(port, 3) || check_switch_edge(port, 4) || check_switch_edge(port, 7)) chosen = -1;
    return 0;
}

void waypoints_map_close(int go) {
    quests_shut();
    if (!go) chosen = -1;
    map_open = 0;
    note(0, 0); near_now = -2;
    memset(pictures, 0, sizeof pictures);
}
