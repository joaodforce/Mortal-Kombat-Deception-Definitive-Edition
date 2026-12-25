/* The menus' screens, as the PS2 disc has them: tables that point at each other with 32-bit offsets. The console turned
   the offsets into addresses in place; an address takes twice the room here, so the tables are built anew
   (ScreenInstancer::LoadSetData and what it calls). Texts and animation keys hold no addresses and are used where they are. */
#include "mwScreenEngine/Screen.h"
#include "mwScreenEngine/ScreenObject.h"
#include "mwScreenEngine/ScreenPoly.h"
#include "mwScreenEngine/ScreenSet.h"
#include "mwScreenEngine/ScreenText.h"
#include "mwScreenEngine/ScreenUtil.h"
#include "mwScreenEngine/ScreenMgr.h"
#include "places.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

extern "C" { void* game_alloc(size_t size); void game_free(void* p); int has_top_shelf(void); char* getenv(const char*); }

/* What the menus make with new lives in the game's memory, so that a snapshot holds it too. */
void* operator new(size_t size) { return game_alloc(size); }
extern "C" void __cxa_pure_virtual(void) { fprintf(stderr, "a menu part without its code was called\n"); __builtin_trap(); }
void operator delete(void* p) throw() { game_free(p); }

extern "C" {
#include "game/settings.h"
int* native_menu_mode(void);
}
extern ScreenMgr screen_manager;
typedef unsigned int Off;       /* an offset from the start of its screen; 0 is nothing */

static SEObject_t* motor_asks;       /* the window with the tracks */
extern "C" int motor_asks_track(void) { return motor_asks && motor_asks->liveObject && motor_asks->liveObject->IsVisible(); }
static struct { SEPoly_t* picture; const char* name; } motor_dressed[24];      /* what comes from the select screen's own section */
static int motor_dresses;
static SEText_t* motor_text[3];
static const char* const motor_fonts[3] = {"minionCond_14", "minionCond_18", "MadeInChina_22"};
extern "C" PfxFontSlot* motor_font(int which) { SEText_t* t = motor_text[which]; return t && t->liveObject ? t->liveObject->font : 0; }

extern "C" int screen_width;
extern "C" float motor_band_scale(void) { return screen_width > 640 ? screen_width / 704.0f : 1; }       /* as LOADING_SCALE in game.c */
extern "C" RwTexture* load_named_tga_from_slot(int slot, const char* name);
extern "C" void motor_dress(int slot) {      /* once the select screen's pictures are there */
    for (int i = 0; i < motor_dresses; i++) if (ScreenPoly* p = motor_dressed[i].picture->liveObject) if (RwTexture* t = load_named_tga_from_slot(slot, motor_dressed[i].name)) p->SetTexture(t);
}

namespace {

/* The menus on a wide screen. Their pictures reach a little past a 4:3 screen, as televisions cut off more or less of the edges. To
   go on from there, plain shades are pulled wider, clouds that repeat repeat again, and painted scenery is mirrored: nothing is
   stretched out of shape. Lists and figures at the edges of a 4:3 screen stay at the edges. The numbers go to pad04, which the
   original leaves unused, and native_widen in sprites.c acts on them. */
class Places {
    static bool one_of(const char* name, const char* const* all) { for (; *all; all++) if (!strcasecmp(name, *all)) return true; return false; }
    static bool shows(const SEObject_t* o, const char* picture, float x, float* at) {       /* and how far right it starts */
        if (o->typeTag == kScreenTagPOLY) {
            const SEPoly_t* p = (const SEPoly_t*)o;
            if (p->textureString == 0 || strcasecmp(p->textureString, picture)) return false;
            *at = x + p->positions[0].x;
            return true;
        }
        if (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) return false;
        if (o->transform) x += o->transform->translation.x;
        for (int i = 0; o->children && i < o->children->count; i++) if (shows((const SEObject_t*)o->children->entries[i], picture, x, at)) return true;
        return false;
    }

public:
    static int of(const SEPoly_t* p) {
        static const char *const shades[] = {"8x8", "black_tint", 0}, *const tiles[] = {"layer_10_8bit", "longCloudBank", "cloudLayer2", "mistLayer", 0},
            *const scenery[] = {"kontent_bkgd", "topClouds", "bg_mountains_a", "bg_mountains_b", "waterLeft", "lakeMountains",
                "sky_left", "sky_right", "house", "tree", "dippyHill", "waterfall", "waterBacking_left", "waterBacking_right", "waterMove_left", "waterMove_right",
                "controllerLback1", "controllerLback2", "bgAnim_largeTemple1", "bgAnim_largeTemple2",
                "onlineKart_btmLeft", "onlineKart_btmMiddle", "onlineKart_btmRight", "redBar", 0},
            *const strips[] = {"mountains_wide", "waterLeft_wide", 0};      /* the few dots beyond a 4:3 screen, where the mirrored picture is now */
        if (p->textureString == 0) return 0;
        if (one_of(p->textureString, shades)) return PLACE_SHADE;
        if (one_of(p->textureString, tiles)) return PLACE_TILES;
        if (one_of(p->textureString, strips)) return PLACE_STRIP;
        /* the menu's courtyard is in two halves, and only the right one grows lighter and darker: the fighter stood before the join */
        if (!strcasecmp(p->textureString, "light1") || !strcasecmp(p->textureString, "dark1")) return PLACE_MIRROR | PLACE_LEADS;
        if (!strcasecmp(p->textureString, "light2") || !strcasecmp(p->textureString, "dark2")) return PLACE_MIRROR | PLACE_FOLLOWS;
        if (!strcasecmp(p->textureString, "pf_floor")) return PLACE_MIRROR | PLACE_STRIP;       /* its side pieces are of another brightness */
        if (one_of(p->textureString, scenery)) return PLACE_MIRROR;
        return 0;
    }
    static bool only(const SEObject_t* o, const char* picture) {
        if (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) return o->typeTag == kScreenTagPOLY && ((const SEPoly_t*)o)->textureString && !strcasecmp(((const SEPoly_t*)o)->textureString, picture);
        for (int i = 0; o->children && i < o->children->count; i++) if (!only((const SEObject_t*)o->children->entries[i], picture)) return false;
        return true;
    }
    static bool says(const SEObject_t* o) {         /* any text */
        if (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) return o->typeTag == kScreenTagTEXT;
        for (int i = 0; o->children && i < o->children->count; i++) if (says((const SEObject_t*)o->children->entries[i])) return true;
        return false;
    }
    static bool lake(const SEObject_t* o) { float at; return shows(o, "lakeMountains", 0, &at); }
    static void range(const SEPoly_t* p, bool y, float* from, float* to) {
        for (int i = 0; i < 4; i++) {
            float at = y ? p->positions[i].y : p->positions[i].x;
            if (i == 0 || at < *from) *from = at;
            if (i == 0 || at > *to) *to = at;
        }
    }
    static void joins(SEObject_t* o) {       /* pictures that already go on in the next one */
        if ((o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) || !o->children) return;
        for (int i = 0; i < o->children->count; i++) {
            SEPoly_t* a = (SEPoly_t*)o->children->entries[i];
            if (a->typeTag != kScreenTagPOLY) { joins((SEObject_t*)a); continue; }
            for (int k = 0; k < o->children->count; k++) {
                SEPoly_t* b = (SEPoly_t*)o->children->entries[k];
                float al, ar, at, ab, bl, br, bt, bb;
                if (b->typeTag != kScreenTagPOLY || !(a->reserved04 & b->reserved04 & PLACE_MIRROR)) continue;
                range(a, 0, &al, &ar); range(b, 0, &bl, &br); range(a, 1, &at, &ab); range(b, 1, &bt, &bb);
                if (fabsf(ar - bl) >= 2 || at >= bb - 2 || bt >= ab - 2) continue;
                if (br - bl < 100) b->reserved04 = PLACE_STRIP;         /* a narrow end piece that does not match, on the chess screen */
                else { a->reserved04 |= PLACE_NOT_RIGHT; b->reserved04 |= PLACE_NOT_LEFT; }
            }
        }
    }
    static void bars(SEObject_t* o, float x) {      /* the pills half out of sight at both sides of the select screens */
        float at;
        if ((o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) || !shows(o, "bars", x, &at)) return;
        if (only(o, "bars")) { o->pad04 = at < 0 ? PLACE_LEFT : PLACE_RIGHT; return; }
        if (o->transform) x += o->transform->translation.x;
        for (int i = 0; o->children && i < o->children->count; i++) bars((SEObject_t*)o->children->entries[i], x);
    }
    static float bottom(const SEObject_t* o, float y) {        /* where its lowest picture ends */
        float from, to = 0;
        if (o->typeTag == kScreenTagPOLY) { range((const SEPoly_t*)o, 1, &from, &to); return y + to; }
        if (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) return 0;
        if (o->transform) y += o->transform->translation.y;
        for (int i = 0; o->children && i < o->children->count; i++) to = fmaxf(to, bottom((const SEObject_t*)o->children->entries[i], y));
        return to;
    }
    /* Motor Kombat's. PROFILE goes, as ours is always there and has no kode; what is left moves to the middle. */
    static void letters(SEObject_t* o) {        /* what it writes with, for the third and the fourth player's names (motormenu.cpp) */
        if (o->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)o; if (t->string1) for (int i = 0; i < 3; i++) if (motor_text[i] == 0 && !strcasecmp(t->string1, motor_fonts[i])) motor_text[i] = t; }
        if (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP) for (int i = 0; o->children && i < o->children->count; i++) letters((SEObject_t*)o->children->entries[i]);
    }
    static SEObject_t* object(SEElements_t* in, int which) {
        for (int i = 0; in && i < in->count; i++) if (((SEObject_t*)in->entries[i])->typeTag == kScreenTagOBJ && which-- == 0) return (SEObject_t*)in->entries[i];
        return 0;
    }
    static SEElements_t* inside(SEObject_t* o) {        /* an object's pieces are in a group of it */
        SEObject_t* g = o && o->children && o->children->count ? (SEObject_t*)o->children->entries[0] : 0;
        return g && g->typeTag == kScreenTagGROP ? g->children : 0;
    }
    static void put(SEObject_t* o, float x, float y) { o->transform->translation.x = x; o->transform->translation.y = y; }
    static void dress(SEPoly_t* p, const char* name, float l, float t, float r, float b, float u0, float u1, float v1) {
        for (int i = 0; i < 4; i++) {
            p->positions[i].x = i & 1 ? r : l; p->positions[i].y = i & 2 ? b : t;
            p->uvs[i][0] = i & 1 ? u1 : u0; p->uvs[i][1] = i & 2 ? v1 : 0; memset(p->colors[i], 255, 4);
        }
        p->textureString = (char*)"8x8";
        motor_dressed[motor_dresses].picture = p; motor_dressed[motor_dresses++].name = name;
    }
    /* The window with the tracks looks as the one with the arenas: its frame, its arrows and its places, from p_arena. What it does stays Armageddon's.
       Its own pieces are used again, so that they light up and take clicks as before. */
    static void motor_window(SEScreen_t* s, SEObject_t* o) {
        enum { X = 25, Y = -61, FRAME = 0, TITLE = 1, PICKER = 2, SELECT = 3, GO_BACK = 4 };     /* where the arenas' window begins, seen from this one */
        SEElements_t* all = inside(o);
        SEObject_t *frame = object(all, FRAME), *title = object(all, TITLE), *picker = object(all, PICKER), *select = object(all, SELECT), *back = object(all, GO_BACK);
        SEElements_t *pieces = inside(frame), *shows = inside(picker);
        SEObject_t *right = object(shows, 0), *left = object(shows, 1), *name = object(shows, 2);
        if (back == 0 || pieces == 0 || name == 0) return;
        SEPoly_t* part[4]; int parts = 0;
        for (int i = 0; i < pieces->count && parts < 4; i++) if (((SEPoly_t*)pieces->entries[i])->typeTag == kScreenTagPOLY) part[parts++] = (SEPoly_t*)pieces->entries[i];
        if (parts < 4) return;
        for (int i = 0; i < 4; i++) pieces->entries[i] = (SEBaseElement_t*)part[i];
        pieces->count = 4;
        put(frame, X, Y);
        dress(part[0], "ARENAPIECE2", 396, 147, 652, 403, 0, 1, 1); dress(part[1], "ARENAPIECE2", 140, 147, 396, 403, 1, 0, 1);
        dress(part[2], "ARENANAME_BKGD", 398.6f, 379, 526.6f, 443, 0, 1, 1); dress(part[3], "ARENANAME_BKGD", 270.6f, 379, 398.6f, 443, 1, 0, 1);
        put(title, X + 287, Y + 177); if (SEText_t* t = (SEText_t*)inside(title)->entries[0]) { t->wrapW = 217; t->string0 = (char*)"SELECT_TRACK"; }
        put(picker, X + 165, Y + 206);
        SEPoly_t* track = (SEPoly_t*)shows->entries[0];
        for (int i = 0; i < 4; i++) {        /* its picture has an empty edge on the right and below */
            track->positions[i].x = i & 1 ? 358.6f : 102.6f; track->positions[i].y = i & 2 ? 128 : 0;
            track->uvs[i][0] = i & 1 ? 381 / 512.0f : 0; track->uvs[i][1] = i & 2 ? 188 / 256.0f : 0;
        }
        put(name, 117.6f, 177); SEText_t* t = (SEText_t*)inside(name)->entries[0]; t->string1 = (char*)motor_fonts[1]; t->wrapW = 232; t->yOff = 56;
        for (int i = 0; i < 2; i++) {
            SEObject_t* a = i ? left : right; float x = i ? 115.6f : 345.6f, y = i ? 3 : 8;
            a->transform->scale.x = i ? -1.7f : 1.7f; a->transform->scale.y = 2.5f; put(a, x, y);
            dress((SEPoly_t*)inside(a)->entries[0], "ARROW", 13, 12, 53, 86, 0, 2.5f, 2.31f);
            for (int n = 0; s->animScenes && n < s->animScenes->count; n++) {        /* what makes them appear says where, too */
                ScreenAnimScene* m = &s->animScenes->scenes[n];
                for (int k = 0; k < m->m_data->trackCount; k++) for (int q = 0; q < m->m_data->tracks[k].effects->count; q++) {
                    ScreenAnimEffect* e = m->m_data->tracks[k].effects->effects[q];
                    if ((SEObject_t*)m->m_elements->entries[e->m_elementIndex] != a) continue;
                    for (unsigned int c = 0; c < e->m_tracks->count; c++) if (e->m_tracks->controls[c]->type == 0)
                        for (unsigned int d = 0; d < e->m_tracks->controls[c]->m_keys->count; d++) { float* at = e->m_tracks->controls[c]->m_keys->keys[d]->samples; at[0] = x; at[1] = y; }
                }
            }
        }
        put(back, X + 246, Y + 340); put(select, X + 444, Y + 340);
    }
    /* What is shown while a track is read looks as before a fight: the band as high as the pictures there, between two lines, and
       the game's own bar (motormenu.cpp draws those). Armageddon's bar and title go. */
    static void motor_wait(SEObject_t* root, SEObject_t* all) {
        for (int i = 0; all->children && i < all->children->count; i++) {
            SEObject_t* o = (SEObject_t*)all->children->entries[i];
            if (o->typeTag != kScreenTagOBJ || o->transform == 0) continue;
            float x = o->transform->translation.x, y = o->transform->translation.y;
            if (x == 107 && y == 28) o->children->count = 0;
            if (x != 129 || y != 371 || inside(o) == 0 || inside(o)->count < 2) continue;
            SEPoly_t* p = (SEPoly_t*)inside(o)->entries[1];         /* the pictures before a fight are dark where the bar is, and snow is not */
            dress(p, 0, -400, -140, 900, -5, 0, 1, 1); motor_dresses--;
            for (int k = 0; k < 4; k++) { p->colors[k][0] = p->colors[k][1] = p->colors[k][2] = 0; p->colors[k][3] = k & 2 ? 240 : 0; }
            inside(o)->entries[0] = (SEBaseElement_t*)p; inside(o)->count = 1;
        }
        float scale = motor_band_scale(); if (root->transform == 0) return;
        root->transform->scale.x = root->transform->scale.y = scale; put(root, 320 - 320 * scale, 240 - 237 * scale);
    }
#ifdef MKD_GAMECUBE
    /* That disc has the letters under another name, and buttons of its own. */
    static void gamecube(SEObject_t* o) {
        if (o->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)o; if (t->string1 && !strcasecmp(t->string1, "minionCond_14")) t->string1 = (char*)"gc_minionCond_14"; }
        if (o->typeTag == kScreenTagPOLY) {
            static const char* const signs[][2] = {{"Ps2_x_btn", "GC_A_BTN"}, {"Ps2_triangle_btn", "GC_Y_BTN"}};
            SEPoly_t* p = (SEPoly_t*)o;
            for (auto& n : signs) if (p->textureString && !strcasecmp(p->textureString, n[0]) && motor_dresses < 24) { p->textureString = (char*)n[1]; motor_dressed[motor_dresses].picture = p; motor_dressed[motor_dresses++].name = n[1]; }
        }
        if (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP) for (int i = 0; o->children && i < o->children->count; i++) gamecube((SEObject_t*)o->children->entries[i]);
    }
#endif
    static void motor(SEScreen_t* s, SEObject_t* all) {
        memset(motor_text, 0, sizeof motor_text); letters(all);
        motor_dresses = 0;
        for (int i = 0; all->children && i < all->children->count; i++) {
            SEObject_t* o = (SEObject_t*)all->children->entries[i];
            if (o->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)o; if ((t->string0 && !strcmp(t->string0, "PROFILE")) || (t->string1 && !strcmp(t->string1, "PROFILE"))) t->posY = 600; }
            if (o->typeTag != kScreenTagOBJ || !o->transform) continue;
            float& x = o->transform->translation.x;
            if (x == 406) o->children->count = 0;
            if (x == -100) { motor_asks = o; motor_window(s, o); }
            if (x == 142 || x == 281) x += 62;
        }
#ifdef MKD_GAMECUBE
        gamecube(all);
#endif
    }
    static void edges(SEScreen_t* s, const char* name) {
        SEObject_t* all = s->objects && s->objects->children && s->objects->children->count ? (SEObject_t*)s->objects->children->entries[0] : 0;
        bool menu = !strcmp(name, "m_mode_select"), select = !strcmp(name, "p_select") || !strcmp(name, "p_arena") || !strcmp(name, "p_practice") || !strcmp(name, "bg_player_select") || !strcmp(name, "bg_arena") || !strcmp(name, "pf_player_select") || !strcmp(name, "pf_arena");
        bool options = !strncmp(name, "op_", 3);
        if (s->objects) joins(s->objects);
        if (select && s->objects) bars(s->objects, 0);
        if (all && !strcmp(name, "kart_main2v2")) motor(s, all);
        if (all && !strncmp(name, "kart_", 5) && strcmp(name, "kart_main2v2")) motor_wait(s->objects, all);
        if (!menu && !options) return;
        for (int k = 0; k < 2; k++) {
            SEElements_t* list = k ? (all && all->typeTag != kScreenTagPOLY ? all->children : 0) : s->objects->children;
            for (int i = 0; list && i < list->count; i++) {
                SEObject_t* o = (SEObject_t*)list->entries[i];
                float at;
                if (o == all && k == 0) continue;
                if (menu && (shows(o, "bannerTop", 0, &at) || i == 9)) o->pad04 = PLACE_LEFT;       /* the banner and the list */
                if (menu && i == 6) {       /* the fighter, whose boots are cut off below the PS2's last line, but above ours */
                    float end = bottom(o, 0);
                    o->pad04 = PLACE_RIGHT;
                    if (o->transform && end > 440 && end < 480) o->transform->translation.y += 480 - end;
                }
                /* the lake: its building stands at the right edge, and the water and the mountains go on to the left */
                if (options && k == 1 && lake(all) && !shows(o, "kontent_titleBar", 0, &at) && !says(o)) o->pad04 |= PLACE_RIGHT;
            }
        }
    }
};

struct Reader {
    unsigned char* base;
    SEStringTable_t* strings;
    struct Seen { Off at; void* made; }* seen;       /* what was read already: things are pointed at from several places */
    int count, room;
    bool newer;         /* from Armageddon, whose tables say a few things in another way */

    Off word(Off at) const { Off v; memcpy(&v, base + at, 4); return v; }
    void* find(Off at) const { for (int i = at & (room - 1); room && seen[i].at; i = (i + 1) & (room - 1)) if (seen[i].at == at) return seen[i].made; return 0; }
    void keep(Off at, void* made) {
        if (count * 2 >= room) {
            Seen* old = seen; int had = room;
            room = room ? room * 2 : 1024; seen = (Seen*)game_alloc(room * sizeof *seen); count = 0;
            for (int i = 0; i < had; i++) if (old[i].at) keep(old[i].at, old[i].made);
            game_free(old);
        }
        int i = at & (room - 1);
        while (seen[i].at) i = (i + 1) & (room - 1);
        seen[i].at = at; seen[i].made = made; count++;
    }
    /* room for a thing that ends in a list of n; its first entry is part of the thing */
    template <class T> T* make(Off at, size_t more = 0) { T* t = (T*)game_alloc(sizeof(T) + more); keep(at, t); return t; }
    char* text(Off number) const { return number < strings->count ? strings->strings[number] : 0; }

    SEStringTable_t* string_table(Off at) {
        Off n = word(at);
        SEStringTable_t* t = make<SEStringTable_t>(at, n * sizeof(char*));
        t->count = n;
        for (Off i = 0; i < n; i++) { Off s = word(at + 4 + 4 * i); t->strings[i] = s ? (char*)base + s : 0; }
        return t;
    }

    SEAttributes_t* attributes(Off at) {
        if (at == 0) return 0;
        if (void* known = find(at)) return (SEAttributes_t*)known;
        Off n = word(at);
        SEAttributes_t* list = make<SEAttributes_t>(at, n * sizeof(void*));
        list->count = n;
        for (Off i = 0; i < n; i++) {
            Off a = word(at + 4 + 4 * i), type = word(a), value = word(a + 4);
            SEBaseAttribute_T* one = (SEBaseAttribute_T*)game_alloc(sizeof *one);
            one->type = type; one->value = value;
            if (newer && (type == 10 || type == 11)) type = one->type = 5;       /* a picture or a text; the older one calls both a part */
            if (type == 4 || type == 7) one->value = (size_t)text(value);
            if (type == 5 || type == 6) one->value = (size_t)element(value);
            list->attributes[i] = one;
        }
        return list;
    }

    ScreenEventList* events(Off at) {
        if (at == 0) return 0;
        Off n = word(at);
        ScreenEventList* list = (ScreenEventList*)game_alloc(sizeof *list + n * sizeof(void*));
        list->count = n;
        for (Off i = 0; i < n; i++) {
            Off e = word(at + 4 + 4 * i), actions = e ? word(e + 4) : 0;
            if (e == 0) continue;
            SEEvent_t* event = (SEEvent_t*)game_alloc(sizeof *event + actions * sizeof(SEAction_t));
            memcpy(event, base + e, 12);
            if (newer) event->id = event->id == 0x40B ? 0x3F3 : event->id == 0x3F8 ? 0 : event->id;     /* it has a number of its own for the button that goes back, and one for the profile, which we have no use for */
            for (Off k = 0; k < actions; k++) {
                memcpy(&event->actions[k], base + e + 12 + 16 * k, 12);
                event->actions[k].attrs = attributes(word(e + 12 + 16 * k + 12));
            }
            list->events[i] = (ScreenEvent*)event;
        }
        return list;
    }

    SEElements_t* elements(Off at) {
        if (at == 0) return 0;
        if (void* known = find(at)) return (SEElements_t*)known;
        Off n = word(at);
        SEElements_t* list = make<SEElements_t>(at, n * sizeof(void*));
        list->count = n;
        for (Off i = 0; i < n; i++) list->entries[i] = element(word(at + 4 + 4 * i));
        return list;
    }

    SEBaseElement_t* element(Off at) {
        if (at == 0) return 0;
        if (void* known = find(at)) return (SEBaseElement_t*)known;
        switch (word(at)) {
        case kScreenTagOBJ: case kScreenTagGROP: {
            SEObject_t* o = make<SEObject_t>(at);
            o->typeTag = word(at);
            o->flags = word(at + 12);
            o->events = events(word(at + 16));
            if (word(at + 20)) { o->transform = (SETransform*)game_alloc(sizeof(SETransform)); memcpy(o->transform, base + word(at + 20), sizeof(SETransform)); }
            o->children = elements(word(at + 24));
            if (Off c = word(at + 28)) {
                o->classInfo = (SEObjectClassInfo*)game_alloc(sizeof(SEObjectClassInfo));
                o->classInfo->typeId = word(c);
                o->classInfo->params = attributes(word(c + 4));
            }
            return (SEBaseElement_t*)o;
        }
        case kScreenTagPOLY: {
            SEPoly_t* p = make<SEPoly_t>(at);
            p->typeTag = word(at);
            memcpy(&p->flags, base + at + 12, 0x70 - 12);
            p->textureString = text(word(at + 0x70));
            p->reserved04 = Places::of(p);
            return (SEBaseElement_t*)p;
        }
        case kScreenTagTEXT: {
            SEText_t* t = make<SEText_t>(at);
            t->typeTag = word(at);
            t->unk0c = word(at + 12);
            t->string0 = text(word(at + 16)); t->string1 = text(word(at + 20));
            memcpy(&t->posX, base + at + 24, 26);
            return (SEBaseElement_t*)t;
        }
        default: {      /* a particle or a model: numbers after the first three words */
            SEBaseElement_t* e = make<SEBaseElement_t>(at, 64);
            memcpy(e, base + at, 8);        /* the second is a model's name */
            memcpy(e + 1, base + at + 12, 64);
            return e;
        }
        }
    }

    /* Armageddon's take less room: when, in sixteens, and the flags in one word; how it eases in and out, in 64ths, in the next. */
    ScreenAnimKey* key(Off at) {
        Off first = word(at), ease = word(at + 4), n = word(at + 8);
        ScreenAnimKey* y = (ScreenAnimKey*)game_alloc(sizeof *y + n * sizeof(float));
        memset((void*)y, 0, sizeof *y);
        y->m_time = (first & 0xFFFF) * 16; y->m_flags = first >> 16;
        y->m_easeIn = (short)(ease & 0xFFFF) / 64.0f; y->m_easeOut = (short)(ease >> 16) / 64.0f;
        y->m_count = n; memcpy(y->samples, base + at + 12, n * sizeof(float));
        return y;
    }

    SEAnimControls_t* controls(Off at) {
        Off n = word(at);
        SEAnimControls_t* list = (SEAnimControls_t*)game_alloc(sizeof *list + n * sizeof(void*));
        list->count = n;
        for (Off i = 0; i < n; i++) {
            Off c = word(at + 4 + 4 * i), k = word(c + 24), keys = word(k);
            ScreenAnimControl* control = (ScreenAnimControl*)game_alloc(sizeof *control);
            memcpy(control, base + c, 24);
            control->m_keys = (SEAnimKeys_t*)game_alloc(sizeof(SEAnimKeys_t) + keys * sizeof(void*));
            control->m_keys->count = keys;
            for (Off j = 0; j < keys; j++) control->m_keys->keys[j] = newer ? key(word(k + 4 + 4 * j)) : (ScreenAnimKey*)(base + word(k + 4 + 4 * j));
            list->controls[i] = control;
        }
        return list;
    }

    SEAnimSceneData_t* movement(Off at) {
        if (void* known = find(at)) return (SEAnimSceneData_t*)known;
        Off n = word(at + 8);
        SEAnimSceneData_t* d = make<SEAnimSceneData_t>(at, n * sizeof(SEAnimTrack_t));
        d->flags = 1; d->trackCount = n;
        for (Off i = 0; i < n; i++) {
            Off t = at + 12 + 12 * i, e = word(t + 8), count = word(e);
            SEAnimEffects_t* list = (SEAnimEffects_t*)game_alloc(sizeof *list + count * sizeof(void*));
            memcpy(&d->tracks[i], base + t, 8);
            d->tracks[i].effects = list;
            list->count = count;
            for (Off k = 0; k < count; k++) {
                Off f = word(e + 4 + 4 * k);
                list->effects[k] = (ScreenAnimEffect*)game_alloc(sizeof(ScreenAnimEffect));
                memcpy(list->effects[k], base + f, 12);
                list->effects[k]->m_tracks = controls(word(f + 12));
            }
        }
        return d;
    }

    SEAnimBlock_t* scenes(Off at) {
        if (at == 0) return 0;
        Off n = word(at);
        SEAnimBlock_t* b = (SEAnimBlock_t*)game_alloc(sizeof *b + n * sizeof(ScreenAnimScene));
        b->count = n;
        for (Off i = 0; i < n; i++) {
            Off s = at + 4 + 24 * i;
            memcpy(&b->scenes[i], base + s, 12);
            b->scenes[i].m_flags = 0x20;
            b->scenes[i].m_elements = elements(word(s + 16));
            b->scenes[i].m_data = movement(word(s + 20));
            b->scenes[i].CalculateMaxTime();
        }
        return b;
    }

    SEScreen_t* screen() {
        SEScreen_t* s = (SEScreen_t*)game_alloc(sizeof *s);
        memcpy(s, base, 12);
        strings = s->strings = string_table(word(20));
        s->objects = (SEObject_t*)element(word(12));
        s->animScenes = scenes(word(16));
        return s;
    }
};

/* Lines of our own in the original's menus are copies of a line that does much the same, with movements of their own. */
class LineCopy {
protected:
    enum { UP = 0x3EE, DOWN = 0x3EF, MOST = 80 };
    SEScreen_t* screen;
    unsigned int was, number;       /* what the line stands for, in the original and in the copy */
    const char *was_name, *name;
    struct { SEBaseElement_t *from, *to; } copies[MOST];
    int count = 0, first_scene = 0, scene_from[MOST], scenes = 0;

    template <class T> static T* again(const T* from, size_t size) { if (from == 0) return 0; T* t = (T*)game_alloc(size); memcpy((void*)t, (const void*)from, size); return t; }
    static size_t list_size(const SEElements_t* l) { return sizeof *l + l->count * sizeof(void*); }
    static bool holds(const SEObject_t* o) { return o && (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP); }
    static int place(const SEElements_t* l, const void* e) { for (int i = 0; l && i < l->count; i++) if (l->entries[i] == e) return i; return -1; }
    static SEElements_t* with(const SEElements_t* l, SEBaseElement_t* e) { SEElements_t* t = (SEElements_t*)game_alloc(list_size(l) + sizeof(void*)); memcpy(t, l, list_size(l)); t->entries[t->count++] = e; return t; }

    SEBaseElement_t* copy(SEBaseElement_t* from) {
        if (from == 0 || count == MOST) return from;
        SEBaseElement_t* to;
        if (from->typeTag == kScreenTagPOLY) to = (SEBaseElement_t*)again((SEPoly_t*)from, sizeof(SEPoly_t));
        else if (from->typeTag == kScreenTagTEXT) {
            SEText_t* t = again((SEText_t*)from, sizeof *t);
            if (t->string0 && !strcmp(t->string0, was_name)) t->string0 = (char*)name;       /* mkScreenEngineResourceLibrary::GetString asks extra_option_text for it */
            to = (SEBaseElement_t*)t;
        } else if (holds((SEObject_t*)from)) {
            SEObject_t* o = again((SEObject_t*)from, sizeof *o);
            o->transform = again(o->transform, sizeof(SETransform));
            if (o->children) { o->children = again(o->children, list_size(o->children)); for (int i = 0; i < o->children->count; i++) o->children->entries[i] = copy(o->children->entries[i]); }
            if (o->classInfo) { o->classInfo = again(o->classInfo, sizeof *o->classInfo); o->classInfo->params = settings(o->classInfo->params); }
            to = (SEBaseElement_t*)o;
        } else return from;
        copies[count].from = from; copies[count++].to = to;
        return to;
    }
    SEBaseElement_t* copied(void* from) { for (int i = 0; i < count; i++) if (copies[i].from == from) return copies[i].to; return 0; }

    SEAttributes_t* settings(SEAttributes_t* from) {
        if (from == 0) return 0;
        SEAttributes_t* to = again(from, sizeof *from + from->count * sizeof(void*));
        for (unsigned int i = 0; i < to->count; i++) {
            SEBaseAttribute_T* a = to->attributes[i] = again(to->attributes[i], sizeof(SEBaseAttribute_T));
            if (a->type == 9 && a->value == was) a->value = number;
            if (a->type == 5 || a->type == 6) if (SEBaseElement_t* e = copied((void*)a->value)) a->value = (size_t)e;
        }
        return to;
    }
    /* the copy of a movement of the line's own parts, such as lighting up; others stay shared */
    int scene(int number) {
        SEElements_t* moved = number >= 0 && number < first_scene ? screen->animScenes->scenes[number].m_elements : 0;
        if (moved == 0 || moved->count == 0 || copied(moved->entries[0]) == 0) return number;
        for (int i = 0; i < scenes; i++) if (scene_from[i] == number) return first_scene + i;
        if (scenes == MOST) return number;
        scene_from[scenes] = number;
        return first_scene + scenes++;
    }
    void events(SEObject_t* o) {
        if (o->events == 0) return;
        o->events = again(o->events, sizeof *o->events + o->events->count * sizeof(void*));
        for (int i = 0; i < o->events->count; i++) if (SEEvent_t* from = (SEEvent_t*)o->events->events[i]) {
            SEEvent_t* e = again(from, sizeof *from + from->actionCount * sizeof(SEAction_t));
            for (unsigned int k = 0; k < e->actionCount; k++) {
                SEAttributes_t* a = e->actions[k].attrs = settings(e->actions[k].attrs);
                unsigned int does = e->actions[k].actionType;
                if ((does == 0x3F8 || does == 0x3FC || does == 0x3FD) && a && a->count && a->attributes[0]->type == 1) a->attributes[0]->value = scene((int)a->attributes[0]->value);
            }
            o->events->events[i] = (ScreenEvent*)e;
        }
    }
    static void lead(SEObject_t* from, unsigned int event, SEObject_t* to) {
        for (int i = 0; from->events && i < from->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)from->events->events[i];
            if (e && e->id == event && e->actionCount && e->actions[0].attrs && e->actions[0].attrs->count) e->actions[0].attrs->attributes[0]->value = (size_t)to;
        }
    }
    /* Where the screen has a line show its value again, as after RESET, the added one does too. Actions point at others by number. */
    static void show_again(SEObject_t* whole, SEObject_t* like, SEObject_t* added) {
        for (int i = 0; whole->events && i < whole->events->count; i++) for (unsigned int k = 0; ; k++) {
            SEEvent_t* old = (SEEvent_t*)whole->events->events[i];
            if (old == 0 || k >= old->actionCount) break;
            SEAttributes_t* a = old->actions[k].attrs;
            if (old->actions[k].actionType != 0x7DB || a == 0 || a->count == 0 || a->attributes[0]->value != (size_t)like) continue;
            SEEvent_t* e = (SEEvent_t*)game_alloc(sizeof *e + (old->actionCount + 1) * sizeof(SEAction_t));
            memcpy(e, old, sizeof *old); memcpy(e->actions, old->actions, (k + 1) * sizeof(SEAction_t));
            memcpy(e->actions + k + 1, old->actions + k, (old->actionCount - k) * sizeof(SEAction_t));
            e->actionCount++; if (k < e->numActions) e->numActions++;
            for (unsigned int n = 0; n < e->actionCount; n++) {
                SEAction_t* t = &e->actions[n];
                if (t->startOfSubAction > k) t->startOfSubAction++;
                else if (t->startOfSubAction + t->numOfSubActions > k) t->numOfSubActions++;
            }
            a = again(a, sizeof *a + a->count * sizeof(void*)); a->attributes[0] = again(a->attributes[0], sizeof(SEBaseAttribute_T));
            a->attributes[0]->value = (size_t)added; e->actions[k + 1].attrs = a;
            whole->events->events[i] = (ScreenEvent*)e; k++;
        }
    }
    /* the same movement, further down the screen, and starting later: what is there from the first moment on only waits longer */
    static SEAnimControls_t* lowered(const SEAnimControls_t* from, float down, int later) {
        enum { PLACE = 0 };
        SEAnimControls_t* to = again(from, sizeof *from + from->count * sizeof(void*));
        for (unsigned int i = 0; i < to->count; i++) {
            ScreenAnimControl* c = to->controls[i] = again(to->controls[i], sizeof(ScreenAnimControl));
            c->m_keys = again(c->m_keys, sizeof *c->m_keys + c->m_keys->count * sizeof(void*));
            for (unsigned int k = 0; k < c->m_keys->count; k++) {
                ScreenAnimKey* key = c->m_keys->keys[k];
                key = c->m_keys->keys[k] = again(key, sizeof *key + key->m_count * sizeof(float));
                if (key->m_time > 0) key->m_time += later;
                if (c->type == PLACE) key->samples[1] += down;       /* sideways, down, and what the curve needs */
            }
        }
        return to;
    }
    /* where the screen has a movement play up to its end, that is the new end */
    static void play_on(SEObject_t* o, int scene, int was, int end) {
        enum { PLAY_UNTIL = 0x3FD };
        if (!holds(o)) return;
        for (int i = 0; o->events && i < o->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)o->events->events[i];
            for (unsigned int k = 0; e && k < e->actionCount; k++) {
                SEAttributes_t* a = e->actions[k].attrs;
                if (e->actions[k].actionType == PLAY_UNTIL && a && a->count > 1 && (int)a->attributes[0]->value == scene && (int)a->attributes[1]->value == was) a->attributes[1]->value = end;
            }
        }
        for (int i = 0; o->children && i < o->children->count; i++) play_on((SEObject_t*)o->children->entries[i], scene, was, end);
    }
    void join(SEObject_t* like, SEObject_t* added, float down = 0, int later = 0) {     /* the movements that take in every line */
        for (int i = 0; i < first_scene; i++) {
            ScreenAnimScene* s = &screen->animScenes->scenes[i];
            int at = place(s->m_elements, like);
            if (at < 0) continue;
            int now = s->m_elements->count;
            s->m_elements = with(s->m_elements, (SEBaseElement_t*)added);
            for (int t = 0; t < s->m_data->trackCount; t++) {
                SEAnimEffects_t* old = s->m_data->tracks[t].effects;
                for (int k = 0; k < old->count; k++) if (old->effects[k]->m_elementIndex == (unsigned int)at) {
                    SEAnimEffects_t* more = (SEAnimEffects_t*)game_alloc(sizeof *more + (old->count + 1) * sizeof(void*));
                    memcpy(more, old, sizeof *old + old->count * sizeof(void*));
                    more->effects[more->count] = again(old->effects[k], sizeof(ScreenAnimEffect));
                    if (down) more->effects[more->count]->m_tracks = lowered(old->effects[k]->m_tracks, down, later);
                    more->effects[more->count++]->m_elementIndex = now;
                    s->m_data->tracks[t].effects = more;
                    break;
                }
            }
            if (later) { int was = s->CalculateMaxTime() - later; play_on(screen->objects, i, was, was + later); }
        }
    }

    /* once every line is copied: they do what the copied ones do, but to themselves */
    void wire() { for (int i = 0; i < count; i++) if (holds((SEObject_t*)copies[i].to)) events((SEObject_t*)copies[i].to); }
    void keep_scenes() {
        SEAnimBlock_t* all = (SEAnimBlock_t*)game_alloc(sizeof *all + (first_scene + scenes) * sizeof(ScreenAnimScene));
        memcpy((void*)all, (void*)screen->animScenes, sizeof *all + (first_scene - 1) * sizeof(ScreenAnimScene));
        for (int i = 0; i < scenes; i++) {
            ScreenAnimScene* a = &all->scenes[all->count++];
            memcpy((void*)a, (void*)&all->scenes[scene_from[i]], sizeof *a);
            a->m_elements = again(a->m_elements, list_size(a->m_elements));
            for (int k = 0; k < a->m_elements->count; k++) if (SEBaseElement_t* e = copied(a->m_elements->entries[k])) a->m_elements->entries[k] = e;
        }
        screen->animScenes = all;
    }
    LineCopy(SEScreen_t* s, unsigned int was, unsigned int number, const char* was_name, const char* name) : screen(s), was(was), number(number), was_name(was_name), name(name) { if (s->animScenes) first_scene = s->animScenes->count; }
};

enum { CRT_LOOK = 0x3725, CRT_STEPS = 0x37DE };
static const struct { unsigned int number; const char *name, *text; } video_options[] = {{CRT_LOOK, "CRT_LOOK", "CRT LOOK"}, {0x3717, "TEXTURE_FILTER", "TEXTURE FILTER"}, {0x3724, "HDR", "HDR"}};
enum { VIDEO_OPTIONS = sizeof video_options / sizeof *video_options };

/* A line of our own in Game Options, Gameplay: a copy of the DEATH TRAPS line, which is ON or OFF too, put below the last
   one, with its reflection in the water. What was read is left as it is where nothing matches. */
class ExtraOption : LineCopy {
    enum { LIKE = 0x3332, WATER = 350 };

    static SEObject_t* row(SEObject_t* in, unsigned int option, bool in_water, SEObject_t** parent = 0) {
        if (!holds(in)) return 0;
        SEAttributes_t* a = in->classInfo ? in->classInfo->params : 0;
        if (a && a->count > 2 && a->attributes[2]->type == 9 && a->attributes[2]->value == option && in->transform && in->transform->translation.y > WATER == in_water) return in;
        for (int i = 0; in->children && i < in->children->count; i++)
            if (SEObject_t* found = row((SEObject_t*)in->children->entries[i], option, in_water, parent)) { if (parent && *parent == 0) *parent = in; return found; }
        return 0;
    }

public:
    enum { FIRST = 0x332C, LAST = 0x3333 };
    /* The Video page set up a television: contrast, brightness, widescreen, progressive scan and the picture's place. None of
       it means anything here. Its WIDESCREEN line, which is ON or OFF, becomes DEEP BLACKS, at the top, and copies below it
       the others. TEXTURE FILTER stands for what was progressive scan's number; the numbers after it are our own. */
    static void video_page(SEScreen_t* s) {
        enum { WIDESCREEN = 0x3716, TOP = 98, SET_FOCUS = 0x3E8 };
        for (int water = 0; water < 2; water++) {
            SEObject_t *parent = 0, *line = row(s->objects, WIDESCREEN, water, &parent);
            if (line == 0) continue;
            for (int i = 0; i < parent->children->count; i++) {
                SEObject_t* o = (SEObject_t*)parent->children->entries[i];
                if (!holds(o) || (o == line && !water)) continue;       /* so near the top, a line has no reflection in sight */
                o->flags &= ~kObjectFlagVisible;
                for (int e = 0; !water && s->objects->events && e < s->objects->events->count; e++) {
                    SEEvent_t* event = (SEEvent_t*)s->objects->events->events[e];
                    for (unsigned int k = 0; event && k < event->actionCount; k++)
                        if (event->actions[k].actionType == SET_FOCUS && event->actions[k].attrs->attributes[0]->value == (size_t)o) event->actions[k].attrs->attributes[0]->value = (size_t)line;
                }
            }
            if (water) continue;
            line->flags |= kObjectFlagVisible | kObjectFlagEnabled;      /* the GameCube disc has the line but does not show it */
            line->transform->translation.y = TOP;
            SEObject_t* last = line;
            for (int i = 0; i < VIDEO_OPTIONS; i++) ExtraOption(s, line, parent, &last, video_options[i].number, video_options[i].name);
            rename(line, "WIDESCREEN", "DEEP_BLACKS");
        }
    }
    ExtraOption(SEScreen_t* s, SEObject_t* like, SEObject_t* parent, SEObject_t** last, unsigned int number, const char* name) : LineCopy(s, 0x3716, number, "WIDESCREEN", name) {
        if (s->animScenes == 0) return;
        SEObject_t* added = (SEObject_t*)copy((SEBaseElement_t*)like);
        wire();
        if (number == CRT_LOOK) added->classInfo->params->attributes[1]->value = CRT_STEPS;       /* the words to choose from */
        added->transform->translation.y = (*last)->transform->translation.y + 29;
        parent->children = with(parent->children, (SEBaseElement_t*)added); join(like, added); show_again(s->objects, like, added);
        lead(added, UP, *last); lead(added, DOWN, like); lead(like, UP, added); lead(*last, DOWN, added);
        *last = added;
        keep_scenes();
    }
    static void rename(SEObject_t* in, const char* from, const char* to) {
        for (int i = 0; in->children && i < in->children->count; i++) {
            SEBaseElement_t* e = in->children->entries[i];
            if (holds((SEObject_t*)e)) rename((SEObject_t*)e, from, to);
            else if (e->typeTag == kScreenTagTEXT && ((SEText_t*)e)->string0 && !strcmp(((SEText_t*)e)->string0, from)) ((SEText_t*)e)->string0 = (char*)to;
        }
    }
    static SEObject_t* line(SEScreen_t* s, unsigned int option, bool in_water) { return row(s->objects, option, in_water); }

    ExtraOption(SEScreen_t* s, unsigned int number, const char* name) : LineCopy(s, LIKE, number, "DEATH_TRAPS", name) {
        enum { EVERY_WORDS = 0x37DF };
        SEObject_t *parents[2] = {0, 0}, *like[2], *last[2], *added[2], *top = row(s->objects, FIRST, false);
        for (int i = 0; i < 2; i++) { like[i] = row(s->objects, LIKE, i, &parents[i]); last[i] = row(s->objects, number - 1, i); }
        if (s->animScenes == 0 || top == 0 || like[0] == 0 || last[0] == 0) return;
        for (int i = 0; i < 2; i++) added[i] = like[i] && last[i] ? (SEObject_t*)copy((SEBaseElement_t*)like[i]) : 0;
        wire();
        for (int i = 0; i < 2 && !strcmp(name, "MINIGAME_EVERY"); i++) if (added[i]) added[i]->classInfo->params->attributes[1]->value = EVERY_WORDS;
        for (int i = 0; i < 2; i++) if (added[i]) { parents[i]->children = with(parents[i]->children, (SEBaseElement_t*)added[i]); join(like[i], added[i]); show_again(s->objects, like[i], added[i]); }
        lead(added[0], UP, last[0]); lead(added[0], DOWN, top); lead(last[0], DOWN, added[0]); lead(top, UP, added[0]);
        keep_scenes();
    }
};

/* The page behind MK ONLINE (src/lobby.c): the main menu's own list, with lines that say and do something else. A line that is
   chosen only leaves its number in the menu's variable for the last choice; CHOSEN + 0 is the first line's, BACK the button's. */
extern "C" int might_there(void), motor_there(void);
extern "C" int sight_there(void);
struct OnlinePage { enum { MOST = 12 }; SEObject_t* line[MOST]; SEText_t* text[MOST][3]; SEText_t* help; int count, shown; };
OnlinePage page;
char page_text[OnlinePage::MOST][24], page_help[OnlinePage::MOST][120];
bool page_wanted;
char no_text[2] = " ";

/* QUIT GAME, below the main menu's last line: a console has a power button instead. It is made from PUZZLE KOMBAT, a line
   that leads straight to another part of the game; p_main_menu ends the game for the number it leads to. */
class QuitLine : LineCopy {
    enum { LINE_CHOSEN = 0x238D, PUZZLE = 3, QUIT = 10, BETWEEN = 29, AFTER = 256, SET_NUMBER = 0x2AF8, SET_TEXT = 0x2AFA, LEAVE_FOR = 0x1389, SET_FOCUS = 0x3E8, MODE_PUZZLE = 9, MODE_QUIT = 25, MODE_ONLINE = 26, ONLINE_CHOSEN = 0x400, ONLINE_BACK = 0x3FF };

    static bool says(const SEObject_t* o, const char* text) {
        if (!holds(o)) return o && o->typeTag == kScreenTagTEXT && ((const SEText_t*)o)->string0 && !strcmp(((const SEText_t*)o)->string0, text);
        for (int i = 0; o->children && i < o->children->count; i++) if (says((const SEObject_t*)o->children->entries[i], text)) return true;
        return false;
    }
    static SEAttributes_t* does(const SEObject_t* o, unsigned int action, unsigned int count, size_t value, unsigned int at) {
        for (int i = 0; o->events && i < o->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)o->events->events[i];
            for (unsigned int k = 0; e && k < e->actionCount; k++) {
                SEAttributes_t* a = e->actions[k].attrs;
                if (e->actions[k].actionType == action && a && a->count >= count && (value == 0 || a->attributes[at]->value == value)) return a;
            }
        }
        return 0;
    }
    /* the first list of lines with PUZZLE KOMBAT in it; a second one is for the menus behind KOMBAT, KONTENT and PROFILES */
    static SEObject_t* list(SEObject_t* in, SEObject_t** line) {
        if (!holds(in)) return 0;
        for (int i = 0; in->children && i < in->children->count; i++) {
            SEObject_t* o = (SEObject_t*)in->children->entries[i];
            if (holds(o) && o->transform && in->children->count > 4 && says(o, "puzzle_kombat") && does(o, LEAVE_FOR, 1, MODE_PUZZLE, 0)) { *line = o; return in; }
            if (SEObject_t* found = list(o, line)) return found;
        }
        return 0;
    }

    static SEEvent_t* event_of(const SEAction_t* a, const SEAction_t* b, unsigned int id) {
        SEEvent_t* e = (SEEvent_t*)game_alloc(sizeof *e + sizeof(SEAction_t));
        e->id = id; e->actionCount = e->numActions = b ? 2 : 1; e->actions[0] = *a; if (b) e->actions[1] = *b;
        return e;
    }
    static const SEAction_t* action(const SEObject_t* o, unsigned int event, unsigned int kind) {
        for (int i = 0; o->events && i < o->events->count; i++) {
            const SEEvent_t* e = (const SEEvent_t*)o->events->events[i];
            for (unsigned int k = 0; e && e->id == event && k < e->actionCount; k++) if (e->actions[k].actionType == kind) return &e->actions[k];
        }
        return 0;
    }
    static void texts(SEObject_t* o, int i, int* n) {
        for (int k = 0; o->children && k < o->children->count; k++) {
            SEObject_t* c = (SEObject_t*)o->children->entries[k];
            if (holds(c)) texts(c, i, n);
            else if (c->typeTag == kScreenTagTEXT && *n < 3) { page.text[i][*n] = (SEText_t*)c; page.text[i][(*n)++]->string0 = page_text[i]; }
        }
    }
    static void without_kode(SEObject_t* o, SEObject_t* above) {      /* no profile is entered here */
        enum { KODE_BUTTON = 0x3F5 };
        if (!holds(o)) return;
        for (int i = 0; o->events && i < o->events->count; i++) { SEEvent_t* e = (SEEvent_t*)o->events->events[i]; if (e && e->id == KODE_BUTTON) e->id = 0; }
        if (above && o->typeTag == kScreenTagGROP && o->children && o->children->count == 1 && o->children->entries[0]->typeTag == kScreenTagTEXT) {
            const char* t = ((SEText_t*)o->children->entries[0])->string0;
            if (t && !strcmp(t, "__ENTER_PROFILE_KODE")) ((SEText_t*)o->children->entries[0])->string0 = no_text;
        }
        for (int i = 0; o->children && i < o->children->count; i++) without_kode((SEObject_t*)o->children->entries[i], o);
    }

public:
#ifdef MKD_PS2
    enum { CHOOSE = 0x3F2, BACK = 0x3F3, LIGHT_UP = 0x3EC, SOUND = 0x138A };
#else
    enum { CHOOSE = 0x3F2, BACK = 0x3F7, LIGHT_UP = 0x3EC, SOUND = 0x138A };      /* the GameCube's menus go back with another button */
#endif
    /* The movements of a scene that move one line */
    template <class Do> static void moves(ScreenAnimScene* a, const SEObject_t* line, Do each) {
        int which = place(a->m_elements, line);
        for (int t = 0; which >= 0 && t < a->m_data->trackCount; t++) for (int k = 0; k < a->m_data->tracks[t].effects->count; k++)
            if (a->m_data->tracks[t].effects->effects[k]->m_elementIndex == (unsigned int)which) each(a->m_data->tracks[t].effects->effects[k]);
    }
    /* The GameCube's menu has the line MK ONLINE too, but hidden and moving to a colour that cannot be seen, and the lines below it
       come in one place higher and one beat sooner. Here it comes in the way the next line did, and they where they stand, as on the PS2. */
    static void show_online(SEScreen_t* s) {
        SEObject_t *like = 0, *parent = s->animScenes ? list(s->objects, &like) : 0;
        int at = 0;
        while (parent && at < parent->children->count && !says((SEObject_t*)parent->children->entries[at], "mk_online")) at++;
        if (parent == 0 || at == 0 || at + 1 >= parent->children->count) return;
        SEObject_t** line = (SEObject_t**)parent->children->entries;
        if (!holds(line[at]) || line[at]->flags & kObjectFlagVisible) return;
        line[at]->flags |= kObjectFlagVisible | kObjectFlagEnabled;
        lead(line[at - 1], DOWN, line[at]); lead(line[at + 1], UP, line[at]);
        for (int i = 0; i < s->animScenes->count; i++) {
            ScreenAnimScene* a = &s->animScenes->scenes[i];
            int was = a->CalculateMaxTime(); bool moved = false;
            SEAnimControls_t* first = 0;
            moves(a, line[at + 1], [&](ScreenAnimEffect* e) { first = e->m_tracks; });
            if (first) moves(a, line[at], [&](ScreenAnimEffect* e) { e->m_tracks = first; });
            for (int l = at + 1; l < parent->children->count; l++) moves(a, line[l], [&](ScreenAnimEffect* e) { e->m_tracks = lowered(e->m_tracks, BETWEEN, AFTER); moved = true; });
            if (moved) play_on(s->objects, i, was, was + AFTER);
        }
    }
    /* MK ONLINE itself: straight to the page, without the console's network being set up and a kode asked for */
    static void lead_online(SEScreen_t* s) {
        SEObject_t *like = 0, *parent = list(s->objects, &like);
        const SEAction_t* leave = like ? action(like, CHOOSE, LEAVE_FOR) : 0;
        for (int i = 0; leave && i < parent->children->count; i++) {
            SEObject_t* o = (SEObject_t*)parent->children->entries[i];
            if (!holds(o) || !says(o, "mk_online")) continue;
            for (int k = 0; o->events && k < o->events->count; k++) {
                SEEvent_t* e = (SEEvent_t*)o->events->events[k];
                if (e == 0 || e->id != CHOOSE || e->actionCount == 0 || e->actions[0].actionType == SOUND) continue;
                SEAction_t a = *leave;
                a.attrs = settings_of(leave->attrs); a.attrs->attributes[0]->value = MODE_ONLINE;
                o->events->events[k] = (ScreenEvent*)event_of(&a, 0, CHOOSE);
            }
        }
    }
    static SEAttributes_t* settings_of(const SEAttributes_t* from) {
        SEAttributes_t* to = again(from, sizeof *from + from->count * sizeof(void*));
        for (unsigned int i = 0; i < to->count; i++) to->attributes[i] = again(to->attributes[i], sizeof(SEBaseAttribute_T));
        return to;
    }
    static void online_page(SEScreen_t* s) {
        SEObject_t *like = 0, *parent = list(s->objects, &like);
        memset((void*)&page, 0, sizeof page);
        if (parent == 0) return;
        for (int i = 0; i < parent->children->count && page.count < OnlinePage::MOST; i++) {
            SEObject_t* o = (SEObject_t*)parent->children->entries[i];
            const SEAction_t *set = holds(o) && o->transform ? action(o, LIGHT_UP, SET_NUMBER) : 0, *help = set ? action(o, LIGHT_UP, SET_TEXT) : 0, *sound[2] = {set ? action(o, CHOOSE, SOUND) : 0, set ? action(o, BACK, SOUND) : 0};
            if (help == 0) continue;
            int n = 0, at = page.count++;
            page.line[at] = o; texts(o, at, &n);
            page.help = (SEText_t*)help->attrs->attributes[0]->value;
            for (int k = 0; k < o->events->count; k++) {
                SEEvent_t* e = (SEEvent_t*)o->events->events[k];
                if (e == 0) continue;
                if (e->id == CHOOSE || e->id == BACK) { e->id = 0; continue; }
                for (unsigned int m = 0; m < e->actionCount; m++) if (e->actions[m].actionType == SET_TEXT) { e->actions[m].attrs = settings_of(e->actions[m].attrs); e->actions[m].attrs->attributes[1]->value = (size_t)page_help[at]; }
            }
            for (int back = 0; back < 2; back++) {
                SEAction_t a = *set;
                a.attrs = settings_of(set->attrs); a.attrs->attributes[1]->value = back ? ONLINE_BACK : ONLINE_CHOSEN + at;
                for (int k = 0; k < o->events->count; k++) if (SEEvent_t* e = (SEEvent_t*)o->events->events[k]) if (e->id == 0) { o->events->events[k] = (ScreenEvent*)event_of(&a, sound[back], back ? BACK : CHOOSE); break; }
            }
        }
        without_kode(s->objects, 0);
        page.shown = page.count;
    }
    /* below: the line it goes under, or 0 for the last one. Those further down must have made room for it. */
    enum { MOTOR = 11, MODE_MOTOR = 30 };
    QuitLine(SEScreen_t* s, const char* name, const char* help, int chosen, int mode, const char* below = 0) : LineCopy(s, 0, 0, "puzzle_kombat", name) {
        SEObject_t *like = 0, *parent = s->animScenes ? list(s->objects, &like) : 0;
        if (parent == 0) return;
        int at = parent->children->count - 1, of = parent->children->count + 1;
        if (below) for (at = 0; at < of - 1 && !says((SEObject_t*)parent->children->entries[at], below); ) at++;
        if (at == of - 1) return;
        SEObject_t *next = (SEObject_t*)parent->children->entries[(at + 1) % (of - 1)], *last = (SEObject_t*)parent->children->entries[at];
        if (!holds(next) || !holds(last) || last->transform == 0) return;
        SEObject_t* added = (SEObject_t*)copy((SEBaseElement_t*)like);
        wire();
        if (SEAttributes_t* a = does(added, LEAVE_FOR, 1, MODE_PUZZLE, 0)) a->attributes[0]->value = mode;
        if (SEAttributes_t* a = does(added, SET_NUMBER, 2, LINE_CHOSEN, 0)) a->attributes[1]->value = chosen;
        if (SEAttributes_t* a = does(added, SET_TEXT, 2, 0, 0)) a->attributes[1]->value = (size_t)help;
        added->transform->translation.y = last->transform->translation.y + BETWEEN;
        parent->children = with(parent->children, (SEBaseElement_t*)added);
        for (int i = of - 1; i > at + 1; i--) parent->children->entries[i] = parent->children->entries[i - 1];
        parent->children->entries[at + 1] = (SEBaseElement_t*)added;
        join(last, added, BETWEEN, below ? 0 : AFTER);      /* the lines come in one after the other */
        if (below) for (int i = 0; i < first_scene; i++) moves(&s->animScenes->scenes[i], added, [&](ScreenAnimEffect* e) { e->m_tracks = lowered(e->m_tracks, 0, AFTER); });
        lead(added, UP, last); lead(added, DOWN, next); lead(last, DOWN, added); lead(next, UP, added);
        keep_scenes();
    }
    static void instead(SEObject_t* o, const SEObject_t* gone, SEObject_t* now) {
        if (!holds(o)) return;
        for (int i = 0; o->events && i < o->events->count; i++) if (SEEvent_t* e = (SEEvent_t*)o->events->events[i])
            for (unsigned int k = 0; k < e->actionCount; k++) if (e->actions[k].actionType == SET_FOCUS && e->actions[k].attrs && e->actions[k].attrs->count && e->actions[k].attrs->attributes[0]->value == (size_t)gone) e->actions[k].attrs->attributes[0]->value = (size_t)now;
        for (int i = 0; o->children && i < o->children->count; i++) instead((SEObject_t*)o->children->entries[i], gone, now);
    }
    /* PROFILES is a line of Game Options now (ListMenus). Motor Kombat takes a place below PUZZLE KOMBAT, for those who have
       Armageddon's disc, so the lines between the two move down; for others those below PROFILES move up. */
    static bool without_profiles(SEScreen_t* s) {
        SEObject_t *like = 0, *parent = s->animScenes ? list(s->objects, &like) : 0;
        if (parent == 0) return false;
        SEElements_t* all = parent->children;
        int from = 0, at = 0, motor = motor_there();
        while (from < all->count && all->entries[from] != (SEBaseElement_t*)like) from++;
        while (at < all->count && !says((SEObject_t*)all->entries[at], "profiles")) at++;
        if (at <= from || at + 1 >= all->count) return false;
        SEObject_t *gone = (SEObject_t*)all->entries[at], *next = (SEObject_t*)all->entries[at + 1], *before = (SEObject_t*)all->entries[at - 1];
        if (!holds(next) || !next->transform || !holds(before) || !holds(gone) || !gone->transform) return false;
        float up = gone->transform->translation.y - next->transform->translation.y;
        for (int i = motor ? from + 1 : at + 1; i < (motor ? at : all->count); i++) {
            SEObject_t* o = (SEObject_t*)all->entries[i];
            if (!holds(o) || !o->transform) continue;
            o->transform->translation.y += motor ? BETWEEN : up;
            for (int n = 0; n < s->animScenes->count; n++) moves(&s->animScenes->scenes[n], o, [&](ScreenAnimEffect* e) { e->m_tracks = lowered(e->m_tracks, motor ? BETWEEN : up, motor ? AFTER : -AFTER); });
        }
        instead(s->objects, gone, next); lead(before, DOWN, next); lead(next, UP, before);
        SEElements_t* fewer = again(all, list_size(all));
        for (int i = at; i + 1 < all->count; i++) fewer->entries[i] = all->entries[i + 1];
        fewer->count--; parent->children = fewer;
        return true;
    }
public:
    static void add(SEScreen_t* s) {
        if (!page_wanted && without_profiles(s) && motor_there()) QuitLine(s, "MOTOR_KOMBAT", "MOTOR_KOMBAT_HELP", MOTOR, MODE_MOTOR, "puzzle_kombat");      /* MK ONLINE's page needs all the lines */
        QuitLine(s, "QUIT_GAME", "QUIT_GAME_HELP", QUIT, MODE_QUIT);
    }
};

/* OPTIONS in the pause menu, below MOVES LIST and made from MAIN MENU: it opens the page in src/pauseoptions.c. Each mode shows only
   some of the lines. One movement holds a place for every line in every mode, one after the other; they are set anew for a line more. */
SEText_t* pause_text[4];        /* the title, and a line's text: lit up, its shadow, and not chosen */
class PauseLine : LineCopy {
    enum { CHOOSE = 0x3F2, ASK = 0x3726, SET_FOCUS = 0x3E8, SET_NUMBER = 0x2AF8, PLACE = 0, COLOUR = 21, ROWS = 5 };
    bool tight = false;
    static bool has(const SEObject_t* o, const char* text) {
        if (!holds(o)) return o && o->typeTag == kScreenTagTEXT && ((const SEText_t*)o)->string0 && !strcmp(((const SEText_t*)o)->string0, text);
        for (int i = 0; o->children && i < o->children->count; i++) if (has((const SEObject_t*)o->children->entries[i], text)) return true;
        return false;
    }
    static bool hears(const SEObject_t* o, unsigned int id) { for (int i = 0; o->events && i < o->events->count; i++) if (o->events->events[i] && ((SEEvent_t*)o->events->events[i])->id == id) return true; return false; }
    static SEObject_t* line(SEObject_t* in, const char* text, SEObject_t** parent = 0) {
        for (int i = 0; holds(in) && in->children && i < in->children->count; i++) {
            SEObject_t* o = (SEObject_t*)in->children->entries[i];
            if (holds(o) && o->transform && hears(o, UP) && hears(o, DOWN) && has(o, text)) { if (parent) *parent = in; return o; }
            if (SEObject_t* found = line(o, text, parent)) return found;
        }
        return 0;
    }
    static void texts(SEBaseElement_t* e, SEText_t** to, int* n, int most) {
        if (e->typeTag == kScreenTagTEXT && *n < most) to[(*n)++] = (SEText_t*)e;
        SEObject_t* o = (SEObject_t*)e;
        for (int i = 0; holds(o) && o->children && i < o->children->count; i++) texts(o->children->entries[i], to, n, most);
    }
    /* Konquest's frame is less high */
    float place_of(int at, int of) { return tight ? 67 + 20.5f * at : of >= ROWS ? 70 + 24.5f * at : of == ROWS - 1 ? 78 + 29.0f * at : 91 + 29.5f * at; }
    static bool shown(const SEObject_t* line, const ScreenAnimControl* c, int time) {        /* without a colour of its own: in every mode */
        bool is = line != 0;
        for (unsigned int k = 0; c && k < c->m_keys->count && c->m_keys->keys[k]->m_time <= time; k++) is = c->m_keys->keys[k]->samples[3] > 0.5f;
        return is;
    }
    void arrange(ScreenAnimScene* s, SEObject_t** row) {
        ScreenAnimControl *places[2 * ROWS], *colours[ROWS] = {0};        /* MAIN MENU has two places in it, the same twice */
        int whose[2 * ROWS], count = 0;
        for (int t = 0; t < s->m_data->trackCount; t++) for (int k = 0; k < s->m_data->tracks[t].effects->count; k++) {
            ScreenAnimEffect* e = s->m_data->tracks[t].effects->effects[k];
            for (int r = 0; r < ROWS; r++) if (row[r] && s->m_elements->entries[e->m_elementIndex] == (SEBaseElement_t*)row[r]) for (unsigned int c = 0; c < e->m_tracks->count; c++) {
                if (e->m_tracks->controls[c]->type == PLACE && count < 2 * ROWS) { e->m_tracks = lowered(e->m_tracks, 0, 0); whose[count] = r; places[count++] = e->m_tracks->controls[c]; }
                if (e->m_tracks->controls[c]->type == COLOUR) colours[r] = e->m_tracks->controls[c];
            }
        }
        for (int p = 0, was = 0; p < count; p++, was = 0) for (unsigned int k = 0; k < places[p]->m_keys->count; k++) {
            ScreenAnimKey* key = places[p]->m_keys->keys[k];
            int r = whose[p], of = 0, at = 0;
            for (int o = 0; o < ROWS; o++) if (shown(row[o], colours[o], key->m_time)) { of++; at += o < r; }
            key->samples[1] = place_of(shown(row[r], colours[r], key->m_time) ? at : was, of);
            was = at;
            for (unsigned int n = 3; n < key->m_count; n++) key->samples[n] = 0;
        }
    }

public:
    /* quests: Konquest's line QUESTS above OPTIONS, added after it */
    PauseLine(SEScreen_t* s, bool konquest, bool quests = false) : LineCopy(s, 0, 0, konquest ? "Quit_without_Saving" : "Main_Menu", quests ? "PAUSE_QUESTS" : "PAUSE_OPTIONS") {
        static const char* const lines[3][ROWS] = {{"Resume", "MoveList", 0, "Player_Select", "Main_Menu"}, {"Resume", 0, 0, "Save_and_Quit_Game", "Quit_without_Saving"}, {"Resume", 0, "PAUSE_OPTIONS", "Save_and_Quit_Game", "Quit_without_Saving"}};
        const char* const* names = lines[konquest + quests];
        const int OURS = quests ? 1 : 2;
        tight = quests;
        SEObject_t *row[ROWS] = {0}, *parent = 0;
        int n = 0;
        memset(pause_text, 0, sizeof pause_text);
        for (int i = 0; i < ROWS; i++) if (names[i]) row[i] = line(s->objects, names[i], &parent);
        SEObject_t* like = row[ROWS - 1];
        if (s->animScenes == 0 || row[0] == 0 || like == 0) return;
        texts((SEBaseElement_t*)parent, pause_text, &n, 1); n = 0; texts((SEBaseElement_t*)row[0], pause_text + 1, &n, 3);
        SEObject_t* added = row[OURS] = (SEObject_t*)copy((SEBaseElement_t*)like);
        wire();
        for (int i = 0; i < added->events->count; i++) if (SEEvent_t* e = (SEEvent_t*)added->events->events[i]) if (e->id == CHOOSE) for (unsigned int k = 0; k < e->actionCount; k++) if (e->actions[k].actionType == SET_FOCUS) {
            SEAttributes_t* a = (SEAttributes_t*)game_alloc(sizeof *a + 2 * sizeof(void*));
            a->count = 2;
            for (int v = 0; v < 2; v++) { a->attributes[v] = (SEBaseAttribute_T*)game_alloc(sizeof(SEBaseAttribute_T)); a->attributes[v]->type = v ? 1 : 9; a->attributes[v]->value = v ? 1 + quests : ASK; }
            e->actions[k].actionType = SET_NUMBER; e->actions[k].attrs = a; e->actionCount = k + 1;
        }
        parent->children = with(parent->children, (SEBaseElement_t*)added); join(like, added);
        SEObject_t *above = 0, *below = 0;
        for (int i = 0; i < ROWS; i++) if (row[i] && i != OURS) { if (i < OURS) above = row[i]; else if (below == 0) below = row[i]; }
        lead(above, DOWN, added); lead(added, UP, above); lead(added, DOWN, below); lead(below, UP, added);
        int of = 0, at = 0;
        for (int i = 0; i < ROWS; i++) of += row[i] != 0;
        if (konquest) of = ROWS;        /* its frame is less high: as close together as five lines in the other */
        for (int i = 0; i < ROWS; i++) if (row[i]) row[i]->transform->translation.y = place_of(at++, of);
        for (int i = 0; i < first_scene; i++) { ScreenAnimScene* a = &s->animScenes->scenes[i]; if (place(a->m_elements, row[0]) >= 0 && place(a->m_elements, like) >= 0) arrange(a, row); }
        keep_scenes();
    }
};
/* what the pause menu writes with: 0 its title, 1 the chosen line, 3 the others */
extern "C" PfxFontSlot* pause_font(int which) { SEText_t* t = pause_text[which]; return t && t->liveObject ? t->liveObject->font : 0; }

/* The profiles. The page that shows them gets a button that makes one the default, beside BACK and made from it. The start-up screen,
   where the console told what was on its two memory cards, is for making the first profile: the second card's place says so. */
SEObject_t* default_button;
SEText_t *default_text, *first_title[2], *first_says;
/* the discs' screens name some of their parts differently, and { and the others are the buttons of their consoles */
#ifdef MKD_PS2
#define BUTTON_YES "{"
#define BUTTON_NO "+"
const char *const card_missing = "NO_CARD", *const card_new = "Press_to_create_profileB_ps2", *const card_picture = "mc_grey_PS2", *const card_start = "Press_START_Button";
#else
#define BUTTON_YES "{"
#define BUTTON_NO "}"
const char *const card_missing = "NO_MEMORY_CARD", *const card_new = "Press_to_create_profileB_gc", *const card_picture = "mc_grey_GC", *const card_start = "Press_START";
#endif
char default_says[] = "DEFAULT PROFILE: OFF", first_text[] = "A profile keeps your\nkoins, your fighters\nand your story in\nKonquest.\n\n\n" BUTTON_YES "  Create a profile\n\n" BUTTON_NO "  Not now";
class ProfileScreens : LineCopy {
    static SEText_t* text(SEBaseElement_t* e, const char* name) {
        if (e == 0) return 0;
        if (e->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)e; return t->string0 && !strcmp(t->string0, name) ? t : 0; }
        SEObject_t* o = (SEObject_t*)e;
        for (int i = 0; holds(o) && o->children && i < o->children->count; i++) if (SEText_t* t = text((SEBaseElement_t*)o->children->entries[i], name)) return t;
        return 0;
    }
    /* the innermost part that has both */
    static SEObject_t* part(SEObject_t* o, const char* one, const char* other) {
        if (!holds(o) || !text((SEBaseElement_t*)o, one) || !text((SEBaseElement_t*)o, other)) return 0;
        for (int i = 0; o->children && i < o->children->count; i++) if (SEObject_t* in = part((SEObject_t*)o->children->entries[i], one, other)) return in;
        return o;
    }
    static void hide(SEObject_t* o, const char* picture) {
        for (int i = 0; holds(o) && o->children && i < o->children->count; i++) {
            SEPoly_t* p = (SEPoly_t*)o->children->entries[i];
            if (p->typeTag != kScreenTagPOLY) hide((SEObject_t*)p, picture);
            else if (p->textureString && !strcmp(p->textureString, picture)) memset(p->positions, 0, sizeof p->positions);
        }
    }
    static SEObject_t* above(SEObject_t* o, const void* what) {
        for (int i = 0; holds(o) && o->children && i < o->children->count; i++) {
            if (o->children->entries[i] == what) return o;
            if (SEObject_t* in = above((SEObject_t*)o->children->entries[i], what)) return in;
        }
        return 0;
    }

public:
    explicit ProfileScreens(SEScreen_t* s) : LineCopy(s, 0, 0, "BACK_nav", default_says) {}
    void view() {
        enum { ASIDE = 190, WIDER = 150 };
        default_button = 0; default_text = 0;
        SEText_t* t = text((SEBaseElement_t*)screen->objects, "BACK_nav");
        SEObject_t *back = t ? above(screen->objects, t) : 0, *in = back ? above(screen->objects, back) : 0;
        while (in && back->transform == 0) { back = in; in = above(screen->objects, back); }       /* its pieces are in a group */
        if (in == 0) return;
        SEObject_t* o = (SEObject_t*)copy((SEBaseElement_t*)back);
        o->transform->translation.x += ASIDE;
        in->children = with(in->children, (SEBaseElement_t*)o);
        default_button = o; default_text = text((SEBaseElement_t*)o, default_says);
        default_text->wrapW += WIDER;
        o = above(o, default_text);
        float far = 0;
        for (int i = 0; i < o->children->count; i++) { SEPoly_t* p = (SEPoly_t*)o->children->entries[i]; if (p->typeTag == kScreenTagPOLY) for (int k = 0; k < 4; k++) if (p->positions[k].x > far) far = p->positions[k].x; }
        for (int i = 0; i < o->children->count; i++) {
            SEPoly_t* p = (SEPoly_t*)o->children->entries[i];
            if (p->typeTag != kScreenTagPOLY) continue;
            if (p->textureString && !strcasecmp(p->textureString, "Ps2_triangle_btn")) p->textureString = (char*)"Ps2_x_btn";
            if (p->textureString && !strcasecmp(p->textureString, "GC_B_btn")) p->textureString = (char*)"GC_A_btn";
            float l, r;
            Places::range(p, 0, &l, &r);
            bool last = r == far;
            for (int k = 0; k < 4; k++) if (last || (l > 30 && p->positions[k].x == r)) p->positions[k].x += WIDER;       /* the end, and the middle's right side */
        }
    }
    /* L1 with a profile loaded put it away, and a second press asked for a kode. It goes on to the list at once now. */
    void menu() {
        enum { STYLE = 0x3F8, IF_NUMBER = 0x2AF9, STATE = 0x1FA9, LOADED = 7, NEVER = 0x7F, HOLD_AT = 0x3FE, SET_NUMBER = 0x2AF8 };
        for (int i = 0; screen->objects->events && i < screen->objects->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)screen->objects->events->events[i];
            SEAction_t* still = 0;
            for (unsigned int k = 0; e && e->id == STYLE && k < e->actionCount; k++) {
                SEAttributes_t* a = e->actions[k].attrs;
                if (e->actions[k].actionType == HOLD_AT && still == 0) still = &e->actions[k];        /* the profile's name and this button's text taking turns */
                if (e->actions[k].actionType == SET_NUMBER && a->attributes[0]->value == STATE && still) { e->actions[k].actionType = HOLD_AT; e->actions[k].attrs = still->attrs; }     /* TELL_ALL before it has done that */
                if (e->actions[k].actionType != IF_NUMBER || a->count < 3 || a->attributes[0]->value != STATE || a->attributes[2]->value != LOADED) continue;
                a = e->actions[k].attrs = settings(a); a->attributes[2]->value = NEVER;
            }
        }
    }
    void first() {
        enum { ASIDE = 119, DOWN = 138 };
        memset(first_title, 0, sizeof first_title); first_says = 0;
        for (int i = 0; i < 2; i++) if ((first_title[i] = text((SEBaseElement_t*)screen->objects, "PROFILES_LOADED"))) first_title[i]->string0 = (char*)"CREATE_FIRST";
        if (SEText_t* t = text((SEBaseElement_t*)screen->objects, card_start)) t->string0 = no_text;
        SEObject_t *card = part(screen->objects, card_missing, card_new), *title = first_title[1] ? above(screen->objects, first_title[1]) : 0, *in = title ? above(screen->objects, title) : 0;
        while (in && title->transform == 0) { title = in; in = above(screen->objects, title); }
        if (card == 0 || in == 0) return;
        hide(card, card_picture);
        SEText_t* small = text((SEBaseElement_t*)card, card_missing);
        small->string0 = no_text;
        SEObject_t* o = (SEObject_t*)copy((SEBaseElement_t*)title);      /* it stays where it is when the second card's part moves */
        first_says = text((SEBaseElement_t*)o, "CREATE_FIRST");
        first_says->string0 = first_text; first_says->string1 = small->string1;       /* the font, one with buttons in it */
        memcpy(first_says->color, small->color, 4);
        o->transform->translation.x += ASIDE; o->transform->translation.y += DOWN;
        o->transform->colorScale.x = o->transform->colorScale.y = o->transform->colorScale.z = 0.8f;     /* the buttons keep their colours */
        in->children = with(in->children, (SEBaseElement_t*)o);
    }
};

struct PageLines : LineCopy { static void lead_to(SEObject_t* o, SEObject_t* up, SEObject_t* down) { lead(o, UP, up); lead(o, DOWN, down); } };

const struct { const char *name, *text; } extra_options[] = {      /* numbers 0x3334 on, in settings.c */
    {"DARK_FATALITIES", "DARK FATALITIES"}, {"SKIP_LOADING", "SKIP LOADING"}, {"DETAILED_TOWER", "DETAILED TOWER"}, {"PUZZLE_IN_FRONT", "PUZZLE IN FRONT"}, {"WAYPOINTS", "WAYPOINTS"}, {"RANDOM_TOWER", "RANDOM TOWER"},
    {"MINIGAME_EVERY", "MINIGAME EVERY"},
    {"TOP_SHELF", "TOP SHELF"},      /* the last, because only an Apple TV has it */
};
enum { EXTRA_OPTIONS = sizeof extra_options / sizeof *extra_options };

/* Game Options: a line for each topic of the gameplay options, and the original's other pages. */
const struct { const char *name, *text, *help_name, *help; int number, topic; } topics[] = {     /* number: what the main menu leaves for the page */
    {"TOPIC_KOMBAT", "KOMBAT", "TOPIC_KOMBAT_HELP", "Difficulty, rounds, blood\nand finishing moves", 0x385, TOPIC_KOMBAT},
    {"TOPIC_BOARDS", "CHESS AND PUZZLE", "TOPIC_BOARDS_HELP", "Chess Kombat and\nPuzzle Kombat", 0x385, TOPIC_BOARDS},
    {"TOPIC_KONQUEST", "KONQUEST", "TOPIC_KONQUEST_HELP", "Settings for\nKonquest", 0x385, TOPIC_KONQUEST},
    {"TOPIC_GENERAL", "GENERAL", "TOPIC_GENERAL_HELP", "Settings for\nthe whole game", 0x385, TOPIC_GENERAL},
    {"TOPIC_AUDIO", "AUDIO", "TOPIC_AUDIO_HELP", "Volume of the music,\neffects and voices", 0x386, -1},
    {"TOPIC_VIDEO", "VIDEO", "TOPIC_VIDEO_HELP", "How the picture\nlooks", 0x387, -1},
    {"TOPIC_CONTROLS", "CONTROLS", "TOPIC_CONTROLS_HELP", "Buttons, keys\nand vibration", 0x388, -1},
    {"TOPIC_PROFILES", "PROFILES", "TOPIC_PROFILES_HELP", "Create, view or delete\na profile", 0, -1},      /* leads to the list that PROFILES in the main menu had */
};
enum { TOPIC_LINES = sizeof topics / sizeof *topics };

/* Deadly Alliance's two tests, for those who have its disc, are lines of Kontent (src/might.c, src/sight.c). */
const struct { const char *name, *text, *help_name, *help; int number, mode; } tests[] = {
    {"TEST_MIGHT", "TEST YOUR MIGHT", "TEST_MIGHT_HELP", "Break what is before\nyou, as in Deadly\nAlliance", 0x2C6, 27},
    {"TEST_SIGHT", "TEST YOUR SIGHT", "TEST_SIGHT_HELP", "Follow the koin among\nthe jars, as in\nDeadly Alliance", 0x2C7, 28},
};

/* The list behind GAME OPTIONS is the one that KOMBAT, KONTENT and PROFILES use too: nine lines whose texts and actions depend on the
   line of the main menu that is chosen. For Game Options they get events of their own, and the original's do nothing; so do the last
   lines of Kontent, when there are two more. */
class ListMenus : LineCopy {
    enum { KONTENT = 7, PROFILES = 8, GAME_OPTIONS = 9, LINE_CHOSEN = 0x238D, TOPIC = 0x3727, NEVER = 0x7FFF, LINES = 9, LIGHT_UP = 0x3EC, CHOOSE = 0x3F2, TO_MENU = 0x23F1,
        IF_NUMBER = 0x2AF9, ELSE_ = 0x429, SET_NUMBER = 0x2AF8, SET_TEXT = 0x2AFA, SET_FOCUS = 0x3E8, SEND = 0x3EC, TELL_ALL = 0x408, VISIBLE = 0x3F0, ENABLED = 0x403, LEAVE_FOR = 0x1389, MODE_OPTIONS = 15, MODE_CONTROLS = 14, MODE_CREDITS = 23, CREDITS = 0x2C5 };
    enum { FLAG = 0, WHOLE = 1, NAME = 4, PART = 5, VARIABLE = 9 };       /* kinds of values */
    struct Value { int type; size_t value; };
    static Value V(int type = 0, size_t value = 0) { Value v = {type, value}; return v; }

    static bool is_if(const SEAction_t* a, int number) { return a->actionType == IF_NUMBER && a->attrs && a->attrs->count > 2 && a->attrs->attributes[0]->value == LINE_CHOSEN && a->attrs->attributes[1]->value == 0 && a->attrs->attributes[2]->value == (size_t)number; }
    static SEAction_t* branch(SEObject_t* o, unsigned int id, int number, SEEvent_t** in = 0) {
        for (int i = 0; o->events && i < o->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)o->events->events[i];
            for (unsigned int k = 0; e && e->id == id && k < e->actionCount; k++) if (is_if(&e->actions[k], number)) { if (in) *in = e; return &e->actions[k]; }
        }
        return 0;
    }
    /* the list whose lines are given texts when it lights up */
    static SEObject_t* list(SEObject_t* in) {
        if (!holds(in)) return 0;
        SEEvent_t* e = 0;
        if (SEAction_t* a = branch(in, LIGHT_UP, GAME_OPTIONS, &e)) for (unsigned int k = 0; k < a->numOfSubActions; k++) if (e->actions[a->startOfSubAction + k].actionType == SET_TEXT) return in;
        for (int i = 0; in->children && i < in->children->count; i++) if (SEObject_t* found = list((SEObject_t*)in->children->entries[i])) return found;
        return 0;
    }
    static int lines_of(SEObject_t* in, SEObject_t** line, int n, SEObject_t** parent) {
        for (int i = 0; holds(in) && in->children && i < in->children->count && n < LINES; i++) {
            SEObject_t* o = (SEObject_t*)in->children->entries[i];
            if (!holds(o)) continue;
            bool is = false;
            for (int k = 0; o->events && k < o->events->count; k++) if (SEEvent_t* e = (SEEvent_t*)o->events->events[k]) is |= e->id == DOWN;
            if (is) { line[n++] = o; *parent = in; } else n = lines_of(o, line, n, parent);
        }
        return n;
    }
    static int texts(SEObject_t* o, SEText_t** to, int n) {
        for (int i = 0; o->children && i < o->children->count; i++) {
            SEObject_t* c = (SEObject_t*)o->children->entries[i];
            if (holds(c)) n = texts(c, to, n); else if (c->typeTag == kScreenTagTEXT && n < 3) to[n++] = (SEText_t*)c;
        }
        return n;
    }
    static void set(SEAction_t* a, unsigned int does, int count, Value x = V(), Value y = V(), Value z = V()) {
        const Value all[] = {x, y, z};
        memset(a, 0, sizeof *a);
        a->actionType = does;
        a->attrs = (SEAttributes_t*)game_alloc(sizeof *a->attrs + count * sizeof(void*));
        a->attrs->count = count;
        for (int i = 0; i < count; i++) {
            SEBaseAttribute_T* v = a->attrs->attributes[i] = (SEBaseAttribute_T*)game_alloc(sizeof(SEBaseAttribute_T));
            memset(v, 0, sizeof *v); v->type = all[i].type; v->value = all[i].value;
        }
    }
    /* An event in the making: what always happens, and what only does while a line of the main menu is chosen. */
    struct Event {
        SEAction_t top[8], sub[72];
        int tops = 0, subs = 0, in = -1;
        void put(const SEAction_t& a) {
            if (in < 0) { if (tops < 8) top[tops++] = a; return; }
            if (subs == 72) return;
            sub[subs++] = a; top[in].numOfSubActions++;
        }
        void does(unsigned int what, int count, Value x = V(), Value y = V(), Value z = V()) { SEAction_t a; set(&a, what, count, x, y, z); put(a); }
        void open(unsigned int what, int count, Value x = V(), Value y = V(), Value z = V()) { in = -1; does(what, count, x, y, z); in = tops - 1; top[in].startOfSubAction = subs; }
        void when(int number) { open(IF_NUMBER, 3, V(VARIABLE, LINE_CHOSEN), V(WHOLE, 0), V(WHOLE, number)); }
        void otherwise() { open(ELSE_, 0); }       /* only counts right after its if */
        void shows(SEObject_t* line, bool on) { does(VISIBLE, 2, V(PART, (size_t)line), V(FLAG, on)); does(ENABLED, 2, V(PART, (size_t)line), V(FLAG, on)); }
        void says(SEObject_t* line, const char* name) { SEText_t* t[3]; for (int k = 0, n = texts(line, t, 0); k < n; k++) does(SET_TEXT, 2, V(PART, (size_t)t[k]), V(NAME, (size_t)name)); }
        SEEvent_t* made(unsigned int id) {
            int all = tops + subs;
            SEEvent_t* e = (SEEvent_t*)game_alloc(sizeof *e + all * sizeof(SEAction_t));
            e->id = id; e->actionCount = all; e->numActions = tops;
            for (int i = 0; i < all; i++) {
                SEAction_t* a = &e->actions[i]; *a = i < tops ? top[i] : sub[i - tops];
                if (i < tops && (a->actionType == IF_NUMBER || a->actionType == ELSE_)) a->startOfSubAction += tops; else { a->startOfSubAction = all; a->numOfSubActions = 0; }
            }
            return e;
        }
        void add(SEObject_t* o, unsigned int id) {
            ScreenEventList* more = (ScreenEventList*)game_alloc(sizeof *more + (o->events->count + 1) * sizeof(void*));
            memcpy((void*)more, (void*)o->events, sizeof *more + o->events->count * sizeof(void*));
            more->events[more->count++] = (ScreenEvent*)made(id);
            o->events = more;
        }
    };
    static void silence(SEObject_t* line, unsigned int id, int number) {
        if (SEAction_t* a = branch(line, id, number)) { SEAction_t never; set(&never, IF_NUMBER, 3, V(VARIABLE, LINE_CHOSEN), V(WHOLE, 0), V(WHOLE, NEVER)); a->attrs = never.attrs; }
    }
    static const char* help_of(SEObject_t* line, int number) {
        SEEvent_t* e = 0; SEAction_t* a = branch(line, LIGHT_UP, number, &e);
        for (unsigned int k = 0; a && k < a->numOfSubActions; k++) { SEAction_t* t = &e->actions[a->startOfSubAction + k]; if (t->actionType == SET_TEXT) return (const char*)t->attrs->attributes[1]->value; }
        return 0;
    }

    /* a tenth line, for Kontent alone */
    ListMenus(SEScreen_t* s, SEObject_t* parent, SEObject_t** line, SEObject_t** added) : LineCopy(s, 0, 0, "", "") {
        SEObject_t* o = *added = (SEObject_t*)copy((SEBaseElement_t*)line[LINES - 1]);
        wire();
        o->transform->translation.y += 29;
        parent->children = with(parent->children, (SEBaseElement_t*)o); join(line[LINES - 1], o, 29, 0);
        lead(o, UP, line[LINES - 1]); lead(o, DOWN, line[0]); lead(line[LINES - 1], DOWN, o); lead(line[0], UP, o);
        keep_scenes();
    }
    /* The last three lines of Kontent: the two tests, and KREDITS after them. */
    static void kontent(SEObject_t* all, SEObject_t** line, SEObject_t* tenth, SEText_t* help, Event* lit) {
        SEObject_t* last[] = {line[LINES - 2], line[LINES - 1], tenth};
        const char* credits_help = help_of(last[1], KONTENT);       /* there on both discs' lists: the other one may still speak of the trailer */
        for (int i = 0; i < 3; i++) {
            const char *name = i < 2 ? tests[i].name : "CREDITS", *says = i < 2 ? tests[i].help_name : credits_help;
            lit->says(last[i], name); lit->shows(last[i], true);
            silence(last[i], LIGHT_UP, KONTENT); silence(last[i], CHOOSE, KONTENT);
            Event light, chosen;
            light.when(KONTENT); if (says) light.does(SET_TEXT, 2, V(PART, (size_t)help), V(NAME, (size_t)says));
            light.add(last[i], LIGHT_UP);
            chosen.when(KONTENT);
            chosen.does(SET_NUMBER, 2, V(VARIABLE, LINE_CHOSEN), V(WHOLE, i < 2 ? tests[i].number : CREDITS));
            chosen.does(LEAVE_FOR, 2, V(WHOLE, i < 2 ? tests[i].mode : MODE_CREDITS), V(FLAG, 0));
            chosen.add(last[i], CHOOSE);
        }
    }

public:
    /* chosen: what the main menu left when it was gone from. Coming back, the same line is chosen again. */
    static void make(SEScreen_t* s, int chosen) {
        SEObject_t *all = list(s->objects), *line[LINES] = {0}, *parent = 0, *tenth = 0;
        SEText_t* help = 0;
        int back = 0;
        if (all == 0 || s->animScenes == 0 || lines_of(all, line, 0, &parent) < LINES) return;
        for (int i = 0; line[0]->events && i < line[0]->events->count; i++) if (SEEvent_t* e = (SEEvent_t*)line[0]->events->events[i])
            for (unsigned int k = 0; k < e->actionCount; k++) if (e->id == LIGHT_UP && e->actions[k].actionType == SET_TEXT) help = (SEText_t*)e->actions[k].attrs->attributes[0]->value;
        if (help == 0) return;
        SEEvent_t* e = 0;
        branch(all, LIGHT_UP, GAME_OPTIONS, &e);
        if (e->actions[0].actionType != SET_FOCUS) return;
        SEAction_t first_line = e->actions[0];
        set(&e->actions[0], ENABLED, 2, V(PART, (size_t)line[0]), V(FLAG, 1));         /* which line lights up is decided below */
        e->actions[0].startOfSubAction = first_line.startOfSubAction;
        for (int i = 0; i < TOPIC_LINES; i++) if (chosen && chosen == topics[i].number && (topics[i].topic < 0 || topics[i].topic == options_topic)) back = i;
        if (might_there() && sight_there()) ListMenus(s, parent, line, &tenth);

        Event lit;
        if (tenth) lit.shows(tenth, false);
        lit.when(GAME_OPTIONS);
        for (int i = 0; i < TOPIC_LINES; i++) { lit.says(line[i], topics[i].name); lit.shows(line[i], true); }
        lit.does(SET_FOCUS, 1, V(PART, (size_t)line[back]));
        lit.otherwise(); lit.put(first_line);
        lit.add(all, LIGHT_UP);
        if (tenth) {
            Event more;
            more.when(KONTENT); kontent(all, line, tenth, help, &more);
            for (int i = 0; i < 2; i++) if (chosen == tests[i].number) more.does(SET_FOCUS, 1, V(PART, (size_t)line[LINES - 2 + i]));
            more.add(all, LIGHT_UP);
        }
        for (int i = 0; i < TOPIC_LINES; i++) {
            const bool profiles = topics[i].number == 0;
            silence(line[i], CHOOSE, GAME_OPTIONS);
            Event light, choose;
            light.when(GAME_OPTIONS); light.does(SET_TEXT, 2, V(PART, (size_t)help), V(NAME, (size_t)topics[i].help_name));
            light.add(line[i], LIGHT_UP);
            choose.when(GAME_OPTIONS);
            if (topics[i].topic >= 0) choose.does(SET_NUMBER, 2, V(VARIABLE, TOPIC), V(WHOLE, (size_t)topics[i].topic));
            choose.does(SET_NUMBER, 2, V(VARIABLE, LINE_CHOSEN), V(WHOLE, (size_t)(profiles ? PROFILES : topics[i].number)));
            if (profiles) choose.does(SEND, 2, V(PART, (size_t)all), V(VARIABLE, LIGHT_UP));       /* the same list, with other lines */
            else choose.does(LEAVE_FOR, 2, V(WHOLE, (size_t)(topics[i].number == 0x388 ? MODE_CONTROLS : MODE_OPTIONS)), V(FLAG, 0));
            choose.add(line[i], CHOOSE);
            if (profiles) back = i;
        }
        for (int i = 0; i < all->events->count; i++) {       /* the button that goes back: from the profiles to Game Options */
            SEEvent_t* old = (SEEvent_t*)all->events->events[i];
            bool leaves = false;
            for (unsigned int k = 0; old && k < old->actionCount; k++) leaves |= old->actions[k].actionType == TELL_ALL && old->actions[k].attrs->attributes[0]->value == TO_MENU;
            if (!leaves || old->numActions != old->actionCount) continue;
            Event goes;
            goes.when(PROFILES);
            goes.does(SET_NUMBER, 2, V(VARIABLE, LINE_CHOSEN), V(WHOLE, GAME_OPTIONS)); goes.does(SEND, 2, V(PART, (size_t)all), V(VARIABLE, LIGHT_UP)); goes.does(SET_FOCUS, 1, V(PART, (size_t)line[back]));
            goes.otherwise();
            for (unsigned int k = 0; k < old->actionCount; k++) goes.put(old->actions[k]);
            all->events->events[i] = (ScreenEvent*)goes.made(old->id);
        }
    }
};

/* The page has places for the original's eight lines and, upside down in the water, for the last three of them.
   Each topic (option_topic in settings.c) is a page of its own that shows only its lines. With more lines than places,
   they move through these as the player goes up and down. An arrow beside the first or last place shows that there is more. */
class OptionList {
    enum { PLACES = 8, TOP = 86, FEW = 7, TOP_OF_FEW = 98 /* as on the Audio page */, SET_FOCUS = 0x3E8, SET_TEXT = 0x2AFA, IF_NUMBER = 0x2AF9, GAMEPLAY = 0x385, TITLE = 240, BETWEEN = 29, REFLECTED = 3, IN_WATER = 397, BETWEEN_IN_WATER = 30, MOST = 40 };
    struct { SEObject_t *line, *below, *more[2]; } lines[MOST];     /* more: the arrows up and down */
    int count, first;

    static void show(SEObject_t* o, bool on) { if (o) o->flags = on ? o->flags | kObjectFlagVisible : o->flags & ~kObjectFlagVisible; }
    static void put(SEObject_t* o, float y) {
        if (o == 0) return;
        o->transform->translation.y = y;
        if (o->liveObject) ((ScreenObject*)o->liveObject)->UpdateTransform();
    }
    /* The arrow beside a value, turned to point up or down and put right of the line. As it is drawn it points left. */
    static SEObject_t* arrow(SEObject_t* line, bool down) {
        SEElements_t* parts = line->children && line->children->count ? ((SEObject_t*)line->children->entries[0])->children : 0;
        for (int i = parts ? parts->count - 1 : -1; i >= 0; i--) {
            SEObject_t* like = (SEObject_t*)parts->entries[i];
            if (like->typeTag != kScreenTagOBJ || like->children == 0 || like->children->count == 0) continue;
            SEObject_t* group = (SEObject_t*)like->children->entries[0];
            if (group->typeTag != kScreenTagGROP || group->children == 0 || group->children->count == 0 || group->children->entries[0]->typeTag != kScreenTagPOLY) continue;
            SEPoly_t* picture = (SEPoly_t*)group->children->entries[0];
            if (picture->textureString == 0 || strcmp(picture->textureString, "arrow_small_hilite")) continue;
            SEObject_t* o = (SEObject_t*)game_alloc(sizeof *o); *o = *like;
            SEObject_t* g = (SEObject_t*)game_alloc(sizeof *g); *g = *group;
            SEPoly_t* p = (SEPoly_t*)game_alloc(sizeof *p); *p = *picture;
            o->events = 0;
            o->transform = (SETransform*)game_alloc(sizeof(SETransform)); *o->transform = *like->transform;
            memset(&o->transform->rotation, 0, sizeof o->transform->rotation);
            o->transform->translation.x += 20; o->transform->translation.y = 7;
            o->children = (SEElements_t*)game_alloc(sizeof(SEElements_t) + sizeof(void*)); o->children->count = 1; o->children->entries[0] = (SEBaseElement_t*)g;
            g->children = (SEElements_t*)game_alloc(sizeof(SEElements_t) + sizeof(void*)); g->children->count = 1; g->children->entries[0] = (SEBaseElement_t*)p;
            for (int k = 0; k < 4; k++) {
                float along = picture->positions[k].x, across = picture->positions[k].y;
                p->colors[k][0] = 0xC8; p->colors[k][1] = 0x90; p->colors[k][2] = 0x48;
                p->positions[k].x = across; p->positions[k].y = down ? 15 - along : along;
            }
            return o;
        }
        return 0;
    }
    void place() {
        for (int i = 0; i < count; i++) {
            int at = i - first;
            int from_last = (count < PLACES ? count : PLACES) - 1 - at;
            bool seen = at >= 0 && from_last >= 0, reflected = seen && from_last < REFLECTED;
            show(lines[i].line, seen); show(lines[i].below, reflected);
            if (seen) put(lines[i].line, (count < FEW ? TOP_OF_FEW : TOP) + BETWEEN * at);
            if (reflected) put(lines[i].below, IN_WATER + BETWEEN_IN_WATER * from_last);
            show(lines[i].more[0], at == 0 && first > 0);
            show(lines[i].more[1], at == PLACES - 1 && first + PLACES < count);
        }
    }

    /* the page's title, and the line that is chosen when it opens */
    void open(SEScreen_t* s, SEObject_t* was) {
        for (int i = 0; s->objects->events && i < s->objects->events->count; i++) {
            SEEvent_t* e = (SEEvent_t*)s->objects->events->events[i];
            for (unsigned int k = 0; e && k < e->actionCount; k++) {
                SEAction_t* a = &e->actions[k];
                if (a->actionType == SET_FOCUS && a->attrs->attributes[0]->value == (size_t)was) a->attrs->attributes[0]->value = (size_t)lines[0].line;
                if (a->actionType != IF_NUMBER || a->attrs->count < 3 || a->attrs->attributes[2]->value != GAMEPLAY) continue;
                for (unsigned int n = a->startOfSubAction; n < (unsigned int)a->startOfSubAction + a->numOfSubActions; n++)
                    if (e->actions[n].actionType == SET_TEXT) {
                        SEText_t* title = (SEText_t*)e->actions[n].attrs->attributes[0]->value;
                        e->actions[n].attrs->attributes[1]->value = (size_t)topics[options_topic].name;
                        if (title->wrapW < TITLE) { title->posX -= (TITLE - title->wrapW) / 2; title->wrapW = TITLE; }     /* the longest in one line */
                    }
            }
        }
    }

public:
    void start(SEScreen_t* s) {
        SEObject_t* top = ExtraOption::line(s, ExtraOption::FIRST, false);
        count = first = 0;
        if (options_topic < 0 || options_topic >= TOPICS) options_topic = 0;
        for (int number = 0; number < MOST; number++) {
            int i = count;
            SEObject_t* o = ExtraOption::line(s, ExtraOption::FIRST + number, false);
            if (o == 0) break;
            lines[i].line = o; lines[i].below = ExtraOption::line(s, ExtraOption::FIRST + number, true);
            if (option_topic(number) != options_topic) { show(o, false); show(lines[i].below, false); continue; }
            for (int k = 0; k < 2; k++) lines[i].more[k] = arrow(o, k == 1);
            if (lines[i].more[0]) {
                SEObject_t* group = (SEObject_t*)o->children->entries[0];
                SEElements_t* longer = (SEElements_t*)game_alloc(sizeof *longer + (group->children->count + 2) * sizeof(void*));
                memcpy((void*)longer, (void*)group->children, sizeof *longer + group->children->count * sizeof(void*));
                for (int k = 0; k < 2; k++) longer->entries[longer->count++] = (SEBaseElement_t*)lines[i].more[k];
                group->children = longer;
            }
            count++;
        }
        for (int i = 0; i < count; i++) PageLines::lead_to(lines[i].line, lines[(i + count - 1) % count].line, lines[(i + 1) % count].line);
        if (count) open(s, top);
        place();
    }
    void chosen(const SEObject_t* line) {
        for (int i = 0; i < count; i++) if (lines[i].line == line) {
            int was = first;
            if (i < first) first = i;
            if (i >= first + PLACES) first = i - PLACES + 1;
            if (first != was) place();
            return;
        }
    }
} option_list;

void add_options(SEScreen_t* s) {
    for (int i = 0; i < EXTRA_OPTIONS - !has_top_shelf(); i++) ExtraOption add(s, ExtraOption::LAST + 1 + i, extra_options[i].name);
    option_list.start(s);
    ExtraOption::video_page(s);
}

/* The PS2's Kontent list has a trailer for another game, Area 51, as its last line but one. The GameCube's leaves it out: KREDITS takes
   its place, and the last line goes. The lines are the main menu's own, given other texts, so it is what happens to them that changes. */
class KontentList {
    enum { ONLY_IF = 0x2AF9, SET_TEXT = 0x2AFA, VISIBLE = 0x3F0, ENABLED = 0x403 };
    typedef void Visit(SEObject_t* o, SEEvent_t* e, SEObject_t** lines);

    static void each_event(SEObject_t* o, Visit* visit, SEObject_t** lines) {
        if (o == 0 || (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP)) return;
        for (int i = 0; o->events && i < o->events->count; i++) if (o->events->events[i]) visit(o, (SEEvent_t*)o->events->events[i], lines);
        for (int i = 0; o->children && i < o->children->count; i++) each_event((SEObject_t*)o->children->entries[i], visit, lines);
    }
    static const char* new_text(const SEAction_t* a) { return a->actionType == SET_TEXT && a->attrs && a->attrs->count > 1 && a->attrs->attributes[1]->type == 4 ? (const char*)a->attrs->attributes[1]->value : 0; }
    static void find(SEObject_t* o, SEEvent_t* e, SEObject_t** lines) {
        for (unsigned int k = 0; k < e->actionCount; k++) if (const char* t = new_text(&e->actions[k])) {
            if (!strcmp(t, "button7kontent_text")) lines[0] = o;
            if (!strcmp(t, "button8kontent_text")) lines[1] = o;
        }
    }
    static void shorten(SEObject_t* o, SEEvent_t* e, SEObject_t** lines) {
        bool in_list = false;
        for (unsigned int k = 0; k < e->actionCount; k++) {
            SEAction_t* a = &e->actions[k];
            const char* t = new_text(a);
            if (a->actionType == ONLY_IF) in_list = false;
            if (t && !strcmp(t, "kontent_submenu_AREA_51_DEMO")) { a->attrs->attributes[1]->value = (size_t)"CREDITS"; in_list = true; }
            if (in_list && (a->actionType == VISIBLE || a->actionType == ENABLED) && a->attrs->attributes[0]->value == (size_t)lines[1]) a->attrs->attributes[1]->value = 0;
        }
    }

public:
    static void without_trailer(SEScreen_t* s) {
        SEObject_t* lines[2] = {0, 0};
        each_event(s->objects, find, lines);
        if (lines[0] == 0 || lines[1] == 0 || lines[0] == lines[1]) return;
        each_event(s->objects, shorten, lines);
        for (int i = 0; i < lines[0]->events->count; i++) for (int j = 0; j < lines[1]->events->count; j++) {     /* what it says and where it leads */
            SEEvent_t *to = (SEEvent_t*)lines[0]->events->events[i], *from = (SEEvent_t*)lines[1]->events->events[j];
            if (to && from && to->id == from->id && to->actionCount == from->actionCount && to->actionCount && to->actions[0].actionType == ONLY_IF && from->actions[0].actionType == ONLY_IF)
                memcpy(to->actions, from->actions, to->actionCount * sizeof *to->actions);
        }
    }
};

}

/* The main menu's PROFILE REQUIRED, which can also say that a gamepad is. Whether something is missing is asked in one place,
   native_menu_refuses, so the line for Konquest leaves the menu in both of its cases instead of asking for a profile itself. */
static SEText_t* required;
static void find_required(SEObject_t* o) {
    enum { LEAVE_FOR = 0x1389, TELL_ALL = 0x408, MODE_KONQUEST = 2, SHOW_REQUIRED = 0x927CF };
    if (o == 0) return;
    if (o->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)o; if (t->string0 && !strcmp(t->string0, "PROFILE_REQUIRED")) required = t; return; }
    if (o->typeTag != kScreenTagOBJ && o->typeTag != kScreenTagGROP) return;
    for (int i = 0; o->events && i < o->events->count; i++) {
        SEEvent_t* e = (SEEvent_t*)o->events->events[i];
        SEAction_t* leave = 0;
        for (unsigned int k = 0; e && k < e->actionCount; k++) if (e->actions[k].actionType == LEAVE_FOR && e->actions[k].attrs->attributes[0]->value == MODE_KONQUEST) leave = &e->actions[k];
        for (unsigned int k = 0; leave && k < e->actionCount; k++) if (e->actions[k].actionType == TELL_ALL && e->actions[k].attrs->attributes[0]->value == SHOW_REQUIRED) e->actions[k] = *leave;
    }
    for (int i = 0; o->children && i < o->children->count; i++) find_required((SEObject_t*)o->children->entries[i]);
}
extern "C" ScreenText* native_required(void) { return required ? required->liveObject : 0; }

/* a line of some menu lights up */
extern "C" void native_menu_line_chosen(const void* line) { option_list.chosen((const SEObject_t*)line); }

/* For src/lobby.c. What the lines say and explain can change while they are on the screen; those from the count on are not there. */
extern "C" void online_page_wanted(int on) { page_wanted = on; page.count = 0; }
extern "C" int online_page_ready(void) { return page.count && page.text[0][0] && page.text[0][0]->liveObject; }
extern "C" void online_page_line(int i, const char* text, const char* help, int lit) {
    if (i >= page.count) return;
    if (strcmp(page_text[i], text)) {
        snprintf(page_text[i], sizeof page_text[i], "%s", text);
        for (int k = 0; k < 3; k++) if (page.text[i][k] && page.text[i][k]->liveObject) page.text[i][k]->liveObject->SetString(page_text[i]);
    }
    if (strcmp(page_help[i], help)) {
        snprintf(page_help[i], sizeof page_help[i], "%s", help);
        if (lit && page.help && page.help->liveObject) page.help->liveObject->SetString(page_help[i]);
    }
}
extern "C" void online_page_count(int n) {
    if (n > page.count) n = page.count;
    for (int i = 0; i < page.count; i++) page.line[i]->flags = i < n ? page.line[i]->flags | kObjectFlagVisible : page.line[i]->flags & ~kObjectFlagVisible;
    for (int i = 0; i < n; i++) { PageLines::lead_to(page.line[i], page.line[(i + n - 1) % n], page.line[(i + 1) % n]); }
    page.shown = n;
}
extern "C" void online_page_light(int i) {
    ScreenObject* o = i < page.shown ? (ScreenObject*)page.line[i]->liveObject : 0;
    if (o && o->m_parent) o->m_parent->SetFocus(&screen_manager, o, 0, 1);
}

/* For the game's code for profiles (plyrprofile.c) */
extern "C" void profile_page_shows(int is_default, int there) {
    if (default_button == 0) return;
    default_button->flags = there ? default_button->flags | kObjectFlagVisible : default_button->flags & ~kObjectFlagVisible;
    snprintf(default_says, sizeof default_says, "DEFAULT PROFILE: %s", is_default ? "ON" : "OFF");
    if (default_text && default_text->liveObject) default_text->liveObject->SetString(default_says);
}
extern "C" void first_profile_arrived(void) {
    for (int i = 0; i < 2; i++) if (first_title[i] && first_title[i]->liveObject) first_title[i]->liveObject->SetString((char*)"THESE PROFILES ARE LOADED");
    if (first_says && first_says->liveObject) first_says->liveObject->SetString(no_text);
}

/* No kode is entered, so the menus speak of the list. ([ is the L1 button.) */
extern "C" char* changed_text(const char* name) {
    static const char* const texts[][2] = {{"ENTER_KODE", " "}, {"MULTIPLE_PROFILES", "CHOOSE PROFILE"}, {"__ENTER_PROFILE_KODE", "[ CHOOSE PROFILE"}, {"__RESET_PROFILE", "[ CHANGE PROFILE"}};
    for (size_t i = 0; i < sizeof texts / sizeof *texts; i++) if (!strcmp(name, texts[i][0])) return (char*)texts[i][1];
    return 0;
}

/* The button in the line that is that far down in a text (0 to 1), or just above or below it: 1 yes, -1 no, 0 none. */
extern "C" int native_first_profile(const char* text) { return text == first_text; }
extern "C" int native_text_button(const char* text, float down) {
    if (text != first_text) return 0;
    int lines = 1, line = 0;
    for (const char* c = text; *c; c++) lines += *c == '\n';
    for (const char* c = text; *c; c++) {
        float off = down * lines - (line + 0.5f);
        if ((*c == *BUTTON_YES || *c == *BUTTON_NO) && off > -1 && off < 1) return *c == *BUTTON_YES ? 1 : -1;
        line += *c == '\n';
    }
    return 0;
}

extern "C" char* extra_option_text(const char* name) {
    if (name == default_says || name == first_text || name == no_text) return (char*)name;
    if (!strcmp(name, "CREATE_FIRST")) return (char*)"CREATE YOUR PROFILE";
    for (int i = 0; i < OnlinePage::MOST; i++) if (name == no_text || name == page_text[i] || name == page_help[i]) return (char*)name;
    if (!strcmp(name, "DEEP_BLACKS")) return (char*)"DEEP BLACKS";
    for (int i = 0; i < VIDEO_OPTIONS; i++) if (!strcmp(name, video_options[i].name)) return (char*)video_options[i].text;
    if (!strcmp(name, "PAUSE_OPTIONS")) return (char*)"OPTIONS";
    if (!strcmp(name, "PAUSE_QUESTS")) return (char*)"QUESTS";
    if (!strcmp(name, "QUIT_GAME")) return (char*)"QUIT GAME";
    if (!strcmp(name, "MOTOR_KOMBAT")) return (char*)"MOTOR KOMBAT";
    if (!strcmp(name, "SELECT_TRACK")) return (char*)"Select A Track";
    if (!strcmp(name, "MOTOR_KOMBAT_HELP")) return (char*)"Race karts against\nthe other fighters";
    for (int i = 0; i < 2; i++) { if (!strcmp(name, tests[i].name)) return (char*)tests[i].text; if (!strcmp(name, tests[i].help_name)) return (char*)tests[i].help; }
    if (!strcmp(name, "QUIT_GAME_HELP")) return (char*)"Close the game";
    for (int i = 0; i < EXTRA_OPTIONS; i++) if (!strcmp(name, extra_options[i].name)) return (char*)extra_options[i].text;
    for (int i = 0; i < TOPIC_LINES; i++) { if (!strcmp(name, topics[i].name)) return (char*)topics[i].text; if (!strcmp(name, topics[i].help_name)) return (char*)topics[i].help; }
    return 0;
}

/* For tests: MKD_DUMP_SCREEN=name writes out what a screen is made of. */
static void dump_part(SEBaseElement_t* e, int deep) {
    if (e == 0 || deep > 14) return;
    if (e->typeTag == kScreenTagTEXT) { SEText_t* t = (SEText_t*)e; printf("%*stext %s, %s at %.0f %.0f", deep * 2, "", t->string0 ? t->string0 : "-", t->string1 ? t->string1 : "-", (double)t->posX, (double)t->posY); for (int k = 0; k < 26; k++) printf(" %02x", ((unsigned char*)&t->posX)[k]); puts(""); return; }
    if (e->typeTag == kScreenTagPOLY) { SEPoly_t* p = (SEPoly_t*)e; printf("%*spicture %s flags %x", deep * 2, "", p->textureString ? p->textureString : "-", p->flags); for (int k = 0; k < 4; k++) printf(" [%.1f %.1f, %.2f %.2f, %08x]", p->positions[k].x, p->positions[k].y, p->uvs[k][0], p->uvs[k][1], *(unsigned int*)p->colors[k]); puts(""); return; }
    if (e->typeTag != kScreenTagOBJ && e->typeTag != kScreenTagGROP) { printf("%*sother %x\n", deep * 2, "", e->typeTag); return; }
    SEObject_t* o = (SEObject_t*)e;
    printf("%*s%s flags %x", deep * 2, "", e->typeTag == kScreenTagOBJ ? "object" : "group", o->flags);
    if (o->transform) { printf(" at %.0f %.0f {", o->transform->translation.x, o->transform->translation.y); for (int i = 0; i < (int)(sizeof(SETransform) / 4); i++) printf("%.2f ", ((float*)o->transform)[i]); printf("}"); }
    for (int i = 0; o->classInfo && o->classInfo->params && i < (int)o->classInfo->params->count; i++) printf(" [%d %zx]", o->classInfo->params->attributes[i]->type, (size_t)o->classInfo->params->attributes[i]->value);
    puts("");
    for (int i = 0; o->events && i < o->events->count; i++) {
        SEEvent_t* v = (SEEvent_t*)o->events->events[i];
        if (v == 0) continue;
        printf("%*s  event %d:", deep * 2, "", v->id);
        for (unsigned int k = 0; k < v->actionCount; k++) { printf(" %x(", v->actions[k].actionType); SEAttributes_t* a = v->actions[k].attrs; for (unsigned int m = 0; a && m < a->count; m++) if (a->attributes[m]->type == 7 || a->attributes[m]->type == 8) printf("\"%s\",", (const char*)a->attributes[m]->value); else printf("%d:%zx,", a->attributes[m]->type, (size_t)a->attributes[m]->value); printf(")"); }
        puts("");
    }
    for (int i = 0; o->children && i < o->children->count; i++) dump_part((SEBaseElement_t*)o->children->entries[i], deep + 1);
}

struct LineDump { static float x(SEObject_t* o) { return (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP) && o->transform ? o->transform->translation.x : -1; } static float y(SEObject_t* o) { return (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP) && o->transform ? o->transform->translation.y : -1; } };
static void dump_scenes(SEScreen_t* s) {
    for (int i = 0; s->animScenes && i < s->animScenes->count; i++) {
        ScreenAnimScene* a = &s->animScenes->scenes[i];
        printf("movement %d, %d parts\n", i, a->m_elements->count);
        for (int t = 0; t < a->m_data->trackCount; t++) for (int k = 0; k < a->m_data->tracks[t].effects->count; k++) {
            ScreenAnimEffect* e = a->m_data->tracks[t].effects->effects[k];
            SEObject_t* o = (SEObject_t*)a->m_elements->entries[e->m_elementIndex];
            printf("  part %d (tag %x at %.0f %.0f)\n", e->m_elementIndex, o->typeTag, LineDump::x(o), LineDump::y(o));
            for (unsigned int c = 0; c < e->m_tracks->count; c++) {
                ScreenAnimControl* w = e->m_tracks->controls[c];
                printf("    kind %d:", w->type);
                for (unsigned int q = 0; q < w->m_keys->count; q++) { ScreenAnimKey* y = w->m_keys->keys[q]; printf(" %d(", y->m_time); for (int z = 0; z < (int)y->m_count; z++) printf("%.2f ", y->samples[z]); printf(")"); }
                puts("");
            }
        }
    }
}

#ifdef MKD_PS2
/* On the PS2's disc, L2 goes back from the fighters' select screen and triangle opens the handicap. Everywhere else, Puzzle and Chess Kombat's
   select screens too, triangle goes back, so here they trade places. The panels that only triangle closes stay as they are. */
static void usual_back(SEObject_t* o, bool settle) {
    enum { TRIANGLE = 0x3F3, L2 = 0x3F9, MARK = 0x100000 };     /* marked until all are done: objects may share their events */
    bool has = false;
    for (int turn = 0; turn < 2; turn++) for (int i = 0; o->events && i < o->events->count; i++) {
        SEEvent_t* e = (SEEvent_t*)o->events->events[i];
        if (e == 0) continue;
        if (settle) e->id &= ~(unsigned int)MARK;
        else if (turn == 0) has |= e->id == L2;
        else if (has && (e->id == L2 || e->id == TRIANGLE)) e->id = MARK | (e->id == L2 ? TRIANGLE : L2);
    }
    for (int i = 0; o->children && i < o->children->count; i++) {
        SEObject_t* c = (SEObject_t*)o->children->entries[i];
        if (c->typeTag == kScreenTagOBJ || c->typeTag == kScreenTagGROP) usual_back(c, settle);
    }
}
#endif

int ScreenInstancer::LoadSetData(ScreenSet* set, void* data, unsigned int size, void* unused) {
    unsigned char* file = (unsigned char*)data;
    unsigned int head[5];
    Screen blank;
    if (data == 0) return 0;
    memcpy(head, file, sizeof head);        /* 'SSET', version, where the screens' list is, texts, how many */
    if (head[0] != 'SSET') { fprintf(stderr, "%s is not a set of screens\n", set->GetName()); return 0; }
    int n = head[4];
    SEScreenSet_t* made = (SEScreenSet_t*)game_alloc(sizeof *made + n * sizeof(char*));
    made->magic = 'DONE'; made->numScreens = n;
    made->screens = (SEScreen_t**)game_alloc(n * sizeof(void*));
    set->m_numScreens = n;
    set->m_screens = (Screen*)ScreenUtil::Malloc(n * sizeof(Screen), 0, (char*)"SS-Screens");
    for (int i = 0; i < n; i++) {
        unsigned int name, at;
        Screen* screen = &set->m_screens[i];
        memcpy(&name, file + 20 + 4 * i, 4);
        memcpy(&at, file + head[2] + 4 * i, 4);
        memcpy((void*)screen, (void*)&blank, sizeof blank);
        made->names[i] = (char*)file + name;
        screen->SetName(made->names[i]);
        screen->m_set = set;
        if (at == 0) continue;
        Reader r = {file + at, 0, 0, 0, 0, head[1] == 0x20001};
        SEScreen_t** to = &made->screens[i];
        *to = r.screen();
        if (!strcmp(made->names[i], "op_options")) add_options(*to);
#ifdef MKD_PS2
        if (!strcmp(made->names[i], "p_select") || !strcmp(made->names[i], "p_arena") || !strcmp(made->names[i], "p_practice")) { usual_back((*to)->objects, false); usual_back((*to)->objects, true); }
#endif
        if (!strcmp(made->names[i], "pp_view_profile")) { ProfileScreens change(*to); change.view(); }
        if (!strcmp(made->names[i], "m_mode_select")) { ProfileScreens change(*to); change.menu(); }
        if (!strcmp(made->names[i], "pause_menu") || !strcmp(made->names[i], "k_pause_menu")) { PauseLine add(*to, made->names[i][0] == 'k'); if (made->names[i][0] == 'k') PauseLine more(*to, true, true); }
        if (!strcmp(made->names[i], "mc_main")) { ProfileScreens change(*to); change.first(); }
        Places::edges(*to, made->names[i]);
        if (getenv("MKD_DUMP_SCREEN") && !strcmp(made->names[i], getenv("MKD_DUMP_SCREEN"))) { dump_part((SEBaseElement_t*)(*to)->objects, 0); dump_scenes(*to); }
        if (!strcmp(made->names[i], "m_mode_select")) { KontentList::without_trailer(*to); QuitLine::show_online(*to); QuitLine::add(*to); ListMenus::make(*to, *native_menu_mode()); QuitLine::lead_online(*to); if (page_wanted) QuitLine::online_page(*to); required = 0; find_required((*to)->objects); }
        game_free(r.seen);
        screen->m_data = *to;
        CreateScreen(screen, *to);
    }
    set->m_inited = 1;
    set->m_setData = made;
    set->DoneLoadingScreens();
    return 1;
}

void setMovieHeap(struct _mwMemHeap* heap) {}
