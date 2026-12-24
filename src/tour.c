/* For tests: MKD_TOUR=1 plays Konquest's story by itself. Whenever Shujinko is free to walk, he is put at the green
   beam and talks to whoever is there; every other window is answered with the third attack button. Fights count as
   won with MKD_PASS; MKD_TOUR_END=n leaves the rest to --input after n ticks. What changes on the way is printed. */
#include "game/game_info.h"
#include "game/konquest.h"
#include "game/konquest_npc.h"
#include "game/konquest_objects.h"
#include "game/konquest_pdata.h"
#include "game/konquest_save.h"
#include "game/konquest_trigger.h"
#include "platform/io.h"
#include "runtime/outlive.h"
#include "runtime/cam.h"
#include "runtime/mk_obj.h"
#include "rw/rwcamera_internal.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern MkObj* konquest_hero(void);
extern void set_monk_position(float x, float y, float z, float angle);
extern int get_konquest_game_mode(void);
extern int exec_tick_ctr, mode_of_play;
extern RwMatrix* camera_mat;
extern RwCamera* Camera;

/* What to walk to next: the beam (0), or something near it that does a thing when walked into or used. What was
   tried often waits. */
static OUTLIVES unsigned short tried[2][4096];       /* by day, by night */
static OUTLIVES unsigned short beams[64][256];
extern int get_konq_profile_value(int, int);
/* Seido's jail, whose door only opens from outside */
static int jailed(void) { return konquest_pdata->region_index == 6 && get_konq_profile_value(0, 201) && !get_konq_profile_value(0, 214); }
static int out_of_jail(const Vec* at) { return jailed() && hypotf(at->x + 92, at->z) > 18; }
static int night(void) { return konquest_pdata->time_of_day < 7 || konquest_pdata->time_of_day > 18; }
/* The story of this realm: what each beam waits for, and whether that has happened. */
struct Row { int target_type; unsigned int npc, trigger; Vec offset; int kind, index; };
static void story(int region) {
    extern int get_konq_profile_value(int, int);
    extern unsigned int get_row_count_for_table_by_pointer(struct ScriptSlot*, void*);
    struct Row* row = (struct Row*)konquest_pdata->objective.table;
    if (!row) return;
    int n = get_row_count_for_table_by_pointer(konquest_pdata->script_owner, row);
    for (int i = 0; i < n; i++) {
        struct KonquestTriggerDefinition* t = row[i].trigger ? AT(*(REF(struct KonquestTriggerDefinition)*)&row[i].trigger) : 0;
        printf("  region %d beam %d: to type %d (%.0f %.0f), waits for %d.%d = %d\n", region, i, row[i].target_type,
            row[i].target_type == 1 && t ? t->position.x : 0, row[i].target_type == 1 && t ? t->position.z : 0, row[i].kind, row[i].index, row[i].kind == -1 ? -1 : get_konq_profile_value(row[i].kind, row[i].index));
    }
}

static int last_tries;
static OUTLIVES unsigned char was_off[16][2048];       /* what the story switched on since */
static struct KonquestTriggerStruct* next(const Vec* hero, const Vec* beam, unsigned short* beam_tries) {
    struct KonquestTriggerStruct* best = 0;
    int inside = hero->x > 900 && beam->x < 900;
    const Vec* near = inside ? hero : beam;
    float least = inside ? 1e9f : *beam_tries * 12.0f;
    MkPtr* lists[] = {konquest_pdata->temporary_triggers, konquest_pdata->triggers};
    for (int i = 0; i < 2; i++) for (MkPtr* p = lists[i]; p; p = p->next) {
        struct KonquestTriggerStruct* t = (struct KonquestTriggerStruct*)p->hdr;
        if (p->instance != t->hdr.instance) continue;
        unsigned char* off = t->id < 2048 ? &was_off[konquest_pdata->region_index & 15][t->id] : 0;
        if (!t->owned_data->state) { if (off) *off = 1; continue; }
        struct KonquestTriggerDefinition* def = t->owned_data;
        if (def->radius >= 100 || out_of_jail(&def->position)) continue;      /* the whole realm: its sounds by day and by night */
        unsigned short* tries = &tried[night()][(t->id + konquest_pdata->region_index * 499) & 4095];
        float d = 5 + hypotf(def->position.x - near->x, def->position.z - near->z) + *tries / 4 * 100.0f + *tries % 4 * 12.0f;
        if ((def->position.x > 900) != (hero->x > 900)) continue;      /* the insides of houses lie far away, and only their doors lead there */
        if (def->position.x > 900) {        /* a house: everything in it, then out */
            extern KonquestPuiDefinition* tour_item(struct KonquestTriggerDefinition*);
            KonquestPuiDefinition* item = def->type >= 2 ? tour_item(def) : 0;
            if (getenv("MKD_TOUR")[0] == '3') printf("    in house: %u type %d state %d at %.2f %.2f %.2f, item %d here %d\n", t->id, def->type, def->state, def->position.x, def->position.y, def->position.z, item ? get_pui_inventory_bit_index(item) : -1, item ? is_pui_in_current_interior(item) : -1);
            if (item && !is_pui_in_current_interior(item)) continue;
            d = def->type == 1 ? 45 : 5 + *tries % 6 * 12.0f + *tries / 6 * 1000;
        } else
        if (off && *off) d = 4 + *tries * 12.0f + d * 0.001f; else d += 60;
        /* what lies on the way there happens first */
        float wx = beam->x - hero->x, wz = beam->z - hero->z, l = wx * wx + wz * wz, along = l > 0 ? ((def->position.x - hero->x) * wx + (def->position.z - hero->z) * wz) / l : 0;
        if (getenv("MKD_TOUR")[0] == '3' && def->type < 2 && def->flags != 3) printf("    %u type %d flags %x r %.1f at %.1f %.1f tried %d along %.2f\n", t->id, def->type, def->flags, def->radius, def->position.x, def->position.z, *tries, along);
        if (*tries == 0 && def->type < 2 && def->radius >= 4 && along > 0 && along < 1 && hypotf(hero->x + along * wx - def->position.x, hero->z + along * wz - def->position.z) < def->radius + 12) d = along - 2;
        if (d < least) { least = d; best = t; }
    }
    if (best) last_tries = tried[night()][(best->id + konquest_pdata->region_index * 499) & 4095]++; else ++*beam_tries;
    return best;
}

/* Somebody near the beam to talk to; whom he talked to often waits. */
static OUTLIVES unsigned short talked[2][1024];
static KonquestNpc* somebody(const Vec* hero, const Vec* beam) {
    KonquestNpc* best = 0;
    unsigned short* of = 0;
    float least = 1e9f;
    const Vec* near = hero->x > 900 ? hero : beam;
    int i = 0;
    for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next, i++) {
        KonquestNpc* n = (KonquestNpc*)p->hdr;
        if (p->instance != n->hdr.instance || !n->animation || !n->animation->object || !n->events[3].enabled || n->flags & 0x810) continue;
        const Vec* at = &n->animation->object->pos.value;
        if ((at->x > 900) != (hero->x > 900) || out_of_jail(at)) continue;
        unsigned short* t = &talked[night()][(i + konquest_pdata->region_index * 131) & 1023];
        float d = hypotf(at->x - near->x, at->z - near->z) + *t * 60.0f;
        if (d < least) { least = d; best = n; of = t; }
    }
    if (of) ++*of;
    return best;
}

/* MKD_TOUR=c: leaves the story alone and goes for the chests, koins and keys of the realm, nearest first. */
static void collect(MkObj* hero) {
    extern KonquestPuiDefinition* tour_item(struct KonquestTriggerDefinition*);
    static OUTLIVES unsigned char tries[4096];
    struct KonquestTriggerDefinition* best = 0; KonquestPuiDefinition* what = 0; int id = 0;
    float least = 1e9f;
    static int turn; turn++;
    MkPtr* lists[] = {konquest_pdata->temporary_triggers, konquest_pdata->triggers};
    for (int i = 0; i < 2; i++) for (MkPtr* p = lists[i]; p; p = p->next) {
        struct KonquestTriggerStruct* t = (struct KonquestTriggerStruct*)p->hdr;
        if (p->instance != t->hdr.instance || !t->owned_data->state || t->owned_data->type != 2) continue;
        struct KonquestTriggerDefinition* d = t->owned_data; KonquestPuiDefinition* item = tour_item(d);
        if (!item || (d->position.x > 900) != (hero->pos.value.x > 900) || d->position.x > 900 && !is_pui_in_current_interior(item)) continue;
        float far = hypotf(d->position.x - hero->pos.value.x, d->position.z - hero->pos.value.z) + tries[t->id & 4095] * 1000;
        if (tries[t->id & 4095] < 4 && far < least) { least = far; best = d; what = item; id = t->id & 4095; }
    }
    if (!best) { if (turn % 20 == 0) konquest_pdata->time_of_day = fmodf(konquest_pdata->time_of_day + 5, 24); return; }
    float a = what->angle_y, away = best->radius * (0.85f - tries[id] * 0.15f);      /* before the lid, looking at it */
    tries[id]++;
    set_monk_position(best->position.x + sinf(a) * away, hero->pos.value.y, best->position.z + cosf(a) * away, a + 3.14159265f);
    printf("tour %d: goes for %s, type %d, %d times, at %.1f %.1f, angle %.2f, radius %.1f, %.1f h\n", exec_tick_ctr, (char*)AT(what->model_name), what->type, tries[id], best->position.x, best->position.z, a, best->radius, konquest_pdata->time_of_day);
}

/* MKD_FIGHT=n: proper fights are fought with random buttons, and only count as won after n losses. */
static OUTLIVES unsigned char lost[1024];
static int fighting_now;
int tour_fights(int mission, int proper) {
    const char* n = getenv("MKD_FIGHT");
    return fighting_now = n && proper && (mission & 1023) < 1024 && lost[mission & 1023] < atoi(n);
}
void tour_lost(int mission) {
    if (!getenv("MKD_TOUR")) return;
    lost[mission & 1023]++; fighting_now = 0;
    printf("tour %d: lost mission %d, %d times\n", exec_tick_ctr, mission, lost[mission & 1023]); fflush(stdout);
}
static unsigned int random_buttons(void) {
    static unsigned int seed = 12345, held;
    if (exec_tick_ctr % 7 == 0) {
        seed = seed * 1103515245u + 12345u;
        unsigned int r = seed >> 8;
        held = (r & 3 ? 0x1000u << (r >> 2 & 3) : 0) | (r >> 4 & 1 ? 1u << (r >> 5 & 7) : 0);
    }
    return held;
}

/* MKD_TOUR=w: walks about, beside one inhabitant after another. */
static unsigned int stroll(MkObj* hero) {
    static int t = -1, turn; static unsigned int seed = 99, held;
    if (++t % 900 == 0) {
        int n = 0, i = 0; KonquestNpc* to = 0;
        for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next) if (p->instance == p->hdr->instance && ((KonquestNpc*)p->hdr)->data->position.x < 900 && ((KonquestNpc*)p->hdr)->path && ((KonquestNpc*)p->hdr)->path->waypoint_count > 1) n++;
        for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next) if (p->instance == p->hdr->instance && ((KonquestNpc*)p->hdr)->data->position.x < 900 && ((KonquestNpc*)p->hdr)->path && ((KonquestNpc*)p->hdr)->path->waypoint_count > 1 && i++ == turn % n) to = (KonquestNpc*)p->hdr;
        turn += 7;
        if (to) { set_monk_position(to->data->position.x + 4, hero->pos.value.y, to->data->position.z + 4, 0); printf("stroll %d: beside %s at %.1f %.1f, %d walk\n", exec_tick_ctr, to->name, to->data->position.x, to->data->position.z, n); }
    }
    if (getenv("MKD_LOOK")) return t % 160 < 60 ? PAD_LOOK_LEFT : t % 160 >= 80 && t % 160 < 140 ? PAD_LOOK_RIGHT : 0;     /* stands and looks from side to side */
    if (t % 80 == 0) { seed = seed * 1103515245u + 12345u; held = (seed >> 16 & 3) == 0 ? PAD_LEFT : (seed >> 16 & 3) == 1 ? PAD_RIGHT : (seed >> 18 & 3) == 0 ? 0 : PAD_UP; }
    static int busy; busy = getenv("MKD_BUSY") != 0;      /* bumps into people, strikes and talks */
    return held | (seed >> 20 & 1 ? PAD_UP : 0) | (busy && t % 80 < 4 ? seed >> 22 & 1 ? PAD_3 : seed >> 23 & 1 ? PAD_1 : PAD_4 : 0) | (busy && seed >> 24 & 1 ? PAD_THROW : 0);
}

void tour_stiff(void* who, unsigned oid, const float* bones, int n, int drawn) {
    static struct { void* who; float sum; int still, tick; } was[4096];
    int i = 0; float sum = 0; while (i < 4095 && was[i].who && was[i].who != who) i++;
    if (was[i].tick == exec_tick_ctr) return;
    for (int k = 0; k < n; k++) sum += bones[k] * (k % 7 + 1);
    was[i].still = was[i].who == who && drawn && was[i].sum == sum ? was[i].still + 1 : 0;
    was[i].who = who; was[i].sum = sum; was[i].tick = exec_tick_ctr;
    if (was[i].still == 20) printf("figure %d: %p of kind %x does not stir, at %.1f %.1f, camera %.1f %.1f\n", exec_tick_ctr, who, oid, bones[12], bones[14], camera_mat->pos_row.value.x, camera_mat->pos_row.value.z);
}

/* MKD_PEOPLE=1: says when an inhabitant comes or goes at a blow within the picture, or stands there without belonging to anybody. */
void tour_person(MkObj* o, float seen, int listed) {
    static struct { MkObj* o; float seen, x, z; int stray, tick, in, still; float frame; } was[4096];
    KonquestNpc* mine = 0;
    for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next) {
        KonquestNpc* n = (KonquestNpc*)p->hdr;
        if (p->instance == n->hdr.instance && n->animation && n->animation->object == o) mine = n;
    }
    RwMatrix* m = camera_mat;
    float d[3] = {o->pos.value.x - m->pos_row.value.x, o->pos.value.y + 1 - m->pos_row.value.y, o->pos.value.z - m->pos_row.value.z};
    float z = d[0] * m->at.x + d[1] * m->at.y + d[2] * m->at.z, x = -(d[0] * m->right.x + d[1] * m->right.y + d[2] * m->right.z);
    x = z > 0.1f ? x / z / Camera->viewWindow.x * 0.75f : 9;      /* 1 is the edge of a 16:9 picture, 0.75 that of the original */
    static int checked; int in = fabsf(x) < 1; if (exec_tick_ctr / 60 != checked) {
        checked = exec_tick_ctr / 60;
        for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next) if (p->instance == p->hdr->instance) for (MkPtr* q = p->next; q; q = q->next) if (q->instance == q->hdr->instance && ((KonquestNpc*)p->hdr)->data == ((KonquestNpc*)q->hdr)->data) printf("people %d: %s is there twice\n", exec_tick_ctr, ((KonquestNpc*)p->hdr)->name);
    }
    if (mine && seen > 0 && in && hypotf(o->pos.value.x - mine->data->position.x, o->pos.value.z - mine->data->position.z) > 0.5f) printf("people %d: %s is %.1f from his own place\n", exec_tick_ctr, mine->name, hypotf(o->pos.value.x - mine->data->position.x, o->pos.value.z - mine->data->position.z));
    int i = 0; while (i < 4095 && was[i].o && was[i].o != o) i++;
    if (was[i].o != o) { was[i].o = o; was[i].seen = 0; was[i].stray = 0; was[i].tick = 0; was[i].in = 0; }
    const char* name = mine ? mine->name : "nobody";
    if (was[i].tick == exec_tick_ctr) return;
    if (was[i].tick && in) {
        if (seen > was[i].seen + 0.3f) printf("people %d: %p %s comes at a blow, %.2f to %.2f, x %.2f, %.1f away\n", exec_tick_ctr, (void*)o, name, was[i].seen, seen, x, z);
        if (was[i].in && seen < was[i].seen - 0.3f) printf("people %d: %p %s goes at a blow, %.2f to %.2f, x %.2f, %.1f away\n", exec_tick_ctr, (void*)o, name, was[i].seen, seen, x, z);
        if (seen > 0 && was[i].seen > 0 && hypotf(o->pos.value.x - was[i].x, o->pos.value.z - was[i].z) > 0.5f) printf("people %d: %p %s jumps by %.1f, x %.2f, %.1f away\n", exec_tick_ctr, (void*)o, name, hypotf(o->pos.value.x - was[i].x, o->pos.value.z - was[i].z), x, z);
    }
    AnimPdata* a = mine && mine->animation->proc && mine->animation->proc->instance ? (AnimPdata*)pdata_of_proc(mine->animation->proc) : 0;
    was[i].still = seen > 0 && in && (!a || a->frame == was[i].frame) ? was[i].still + 1 : 0; was[i].frame = a ? a->frame : 0;
    if (was[i].still && was[i].still % 60 == 0) printf("people %d: %s is stiff for %d, state %d, flags %x, frame %.1f of %.1f, step %.2f, wait %d, x %.2f, %.1f away\n", exec_tick_ctr, name, was[i].still, mine ? mine->state : -1, mine ? mine->flags : 0, a ? a->frame : -1, a ? a->high_frame : -1, a ? a->step : -1, mine ? (int)mine->wait_ticks : 0, x, z);
    if (mine && seen > 0 && in && !mine->model_visible) printf("people %d: %s is seen but not counted as visible\n", exec_tick_ctr, name);
    int stray = seen > 0 && in && (!mine || !listed) ? was[i].stray + 1 : 0;
    if (stray == 2 || stray && stray % 300 == 0) printf("people %d: %p %s stands there for %d, seen %.2f, listed %d, at %.1f %.1f, x %.2f, %.1f away\n", exec_tick_ctr, (void*)o, name, stray, seen, listed, o->pos.value.x, o->pos.value.z, x, z);
    was[i].stray = stray; was[i].seen = seen; was[i].x = o->pos.value.x; was[i].z = o->pos.value.z; was[i].tick = exec_tick_ctr; was[i].in = in;
}

unsigned int tour_buttons(void) {
    static int beat, stuck, last[6] = {-1, -1, -1, -1, -1, -1};
    static char script[64];
    static float beam[2];
    beat++;
    static int begun; if (!begun && getenv("MKD_AFTER") && mode_of_play != 7 && mode_of_play != 8) return ~0u; else begun = 1;     /* on the way through the menus */
    if (mode_of_play != 7) {
        if (last[0] != mode_of_play || strcmp(script, konquest_save_data.script_name)) {
            strlcpy(script, konquest_save_data.script_name, sizeof script);
            printf("tour %d: mode %d, mission %s\n", exec_tick_ctr, last[0] = mode_of_play, script); stuck = 0;
        }
        if (fighting_now && mode_of_play == 8) return random_buttons();
        return beat % 40 < 4 ? PAD_3 : 0;
    }
    struct KonquestPdata* k = konquest_pdata;
    MkObj* hero = k ? konquest_hero() : 0;
    if (!hero || !p1_profile_konquest) return beat % 40 < 4 ? PAD_3 : 0;
    struct KonquestObjectiveState* o = &k->objective;
    int now[6] = {mode_of_play, k->region_index, p1_profile_konquest->objective_index, get_konquest_game_mode(), o->visible, o->target_type};
    if (memcmp(now, last, sizeof now) || beam[0] != o->position.x || beam[1] != o->position.z) {
        if (now[1] != last[1] || now[2] != last[2]) stuck = 0;
        int moved = now[1] != last[1] || now[2] != last[2] || now[4] != last[4];
        memcpy(last, now, sizeof now); beam[0] = o->position.x; beam[1] = o->position.z;
        if (moved) printf("tour %d: region %d objective %d %s type %d at %.1f %.1f, day %d %.1f h, hero %.1f %.1f\n", exec_tick_ctr, now[1], now[2], now[4] ? "shown" : "hidden", now[5],
            beam[0], beam[1], k->current_time.day_of_month, k->time_of_day, hero->pos.value.x, hero->pos.value.z);
        static int told; if (getenv("MKD_TOUR")[0] >= '2' && moved && o->visible && told != now[1] * 100 + now[2]) { told = now[1] * 100 + now[2]; story(now[1]); }
        fflush(stdout);
    }
    static int free_for;
    extern MkProc* find_mkproc_pid(int);
    if (find_mkproc_pid(0x9002) || find_mkproc_pid(0xA028) || g_game_info.flag_bits.controllers_disabled || g_game_info.pads[0].flag_bits.disabled) now[3] = -1;      /* a question, a journey, a scene */
    static int waits; waits = free_for > 10 || now[3] > 0 ? 0 : waits + 1;
    if (waits > 1000) { if (waits > 1100) waits = 0; return PAD_DOWN; }      /* a text that comes again while he stands there: he walks away */
    { extern int get_game_state(void); static int in; int is = get_game_state() == 0x14; if (is != in) printf("house %d: %s\n", exec_tick_ctr, (in = is) ? "in" : "out"); }
    if (getenv("MKD_TOUR")[0] == 'v' && now[3] == 0) return 0;       /* stands still, for MKD_OBJECTS */
    if (getenv("MKD_TOUR")[0] == 'w' && now[3] == 0) return stroll(hero);
    if (now[3] != 0) free_for = 0;
    if (now[3] != 0) return beat % 24 < 4 ? PAD_3 : 0;     /* somebody speaks */
    static int without; without = o->visible ? 0 : without + 1;     /* sometimes he has to find out by himself */
    int step = free_for++ % 100;
    if (getenv("MKD_TOUR")[0] == 'c') { if (step == 10) collect(hero); return step >= 50 && step < 54 ? PAD_3 : 0; }
    if (step == 10 && (o->visible || without > 600)) {
        int person = o->target_type != 1, side = stuck++;
        float a = side * 0.8f, away = person ? 1.2f : side % 3 * 0.6f;
        int stay = (hero->pos.value.x > 900 && o->position.x < 900) || jailed();
        float was[2] = {hero->pos.value.x, hero->pos.value.z};
        if (!stay) set_monk_position(o->position.x + sinf(a) * away, hero->pos.value.y, o->position.z + cosf(a) * away, a + 3.14159265f);
        static OUTLIVES int turn; turn++;
        KonquestNpc* n = turn % 3 == 0 ? somebody(&(Vec){was[0], 0, was[1]}, &o->position) : 0;
        if (n) {
            const Vec* at = &n->animation->object->pos.value;
            float from = stuck * 2.4f;
            printf("tour %d: talks to %s at %.1f %.1f\n", exec_tick_ctr, n->name, at->x, at->z);
            set_monk_position(at->x + sinf(from) * 1.2f, hero->pos.value.y, at->z + cosf(from) * 1.2f, from + 3.14159265f);
        }
        struct KonquestTriggerStruct* t = n ? 0 : next(&(Vec){was[0], 0, was[1]}, &o->position, &beams[now[1] & 63][now[2] & 255]);
        if (t) {
            struct KonquestTriggerDefinition* d = t->owned_data;
            printf("tour %d: trigger %u type %d flags %x radius %.1f at %.1f %.1f %.1f\n", exec_tick_ctr, t->id, d->type, d->flags, d->radius, d->position.x, d->position.y, d->position.z);
            /* walked into from where he was; a door or a chest is stood before, facing it, from one side after another */
            float dx = was[0] - d->position.x, dz = was[1] - d->position.z, l = hypotf(dx, dz), in = d->radius * 0.85f;
            float from = d->type < 2 ? atan2f(dx, dz) : last_tries * 2.4f;
            if (d->type >= 2) in *= 1 - last_tries % 3 * 0.25f;
            if (l == 0) in = 0;
            set_monk_position(d->position.x + sinf(from) * in, hero->pos.value.y, d->position.z + cosf(from) * in, from + 3.14159265f);
        } else if (!n && getenv("MKD_TOUR")[0] >= '2' && o->target_type != 1 && o->npc_data) {
            KonquestNpc* npc = find_npc_by_data(o->npc_data);
            printf("tour %d: to %s at %.1f %.1f, state %d flags %x, %.1f h, hero was %.1f %.1f\n", exec_tick_ctr, (char*)AT(o->npc_data->name), o->npc_data->position.x, o->npc_data->position.z, npc ? npc->state : -1, npc ? npc->flags : 0, k->time_of_day, was[0], was[1]);
        }
        if (getenv("MKD_TOUR")[0] >= '2') for (MkPtr* p = k->npc_list; p; p = p->next) {
            KonquestNpc* n = (KonquestNpc*)p->hdr;
            if (p->instance != n->hdr.instance || hypotf(n->data->position.x - hero->pos.value.x, n->data->position.z - hero->pos.value.z) > 9) continue;
            printf("    near %s %s state %d flags %x events", (char*)AT(n->data->model_name), n->name, n->state, n->flags);
            for (int e = 0; e < 8; e++) if (n->events[e].enabled) printf(" %d:%u<%.1f", e, n->events[e].script_function, n->events[e].distance);
            puts("");
        }
        if (stuck % 40 == 0) {      /* another hour, when other people are about: morning and evening in turn */
            k->time_of_day = stuck % 160 == 120 ? 21 : 9;
        }
        if (stuck % 10 == 0) printf("tour %d: stuck %d times at region %d objective %d\n", exec_tick_ctr, stuck, now[1], now[2]);
    }
    return step >= 50 && step < 54 ? PAD_3 : 0;
}

/* MKD_OBJECTS=1: every thing that stands in the realm, its kind and where. MKD_OBJECTS=uid,uid..: Shujinko goes to one of each kind after another. */
void tour_objects(void) {
    static OUTLIVES unsigned int todo[512]; static int done, n, since; static OUTLIVES Vec at[512]; static OUTLIVES int many[512];
    if (mode_of_play != 7 || !konquest_pdata || !konquest_hero() || !konquest_pdata->tile_structs) return;
    if (!done) {
        done = 1;
        for (int t = 0; t < konquest_pdata->tile_width * konquest_pdata->tile_height; t++)
            for (MkPtr* p = konquest_pdata->tile_structs[t].objects; p; p = p->next) {
                struct KonquestObject* o = (struct KonquestObject*)p->hdr;
                if (p->instance != o->hdr.instance || !o->render_records) continue;
                KonquestChildObject* c = (KonquestChildObject*)o->render_records->hdr;
                printf("object region %d kind %d uid %d at %.1f %.1f %.1f turn %.2f tile %d hits %x\n", konquest_pdata->region_index, c->info->uid, o->uid, c->position.x, c->position.y, c->position.z, c->angles.y, t, o->collision_art_id);
                int i = 0; while (i < n && todo[i] != (unsigned)c->info->uid) i++;
                if (i == n && n < 511) { n++; todo[i] = c->info->uid; at[i] = c->position; }
            }
        const char* only = getenv("MKD_OBJECTS");
        if (strchr(only, ',')) { int k = 0; unsigned int was[512]; Vec w[512]; int m = n; memcpy(was, todo, sizeof was); memcpy(w, at, sizeof w);
            for (const char* c = only; c && *c; c = strchr(c, ',') ? strchr(c, ',') + 1 : 0) for (int i = 0; i < m; i++) if (was[i] == (unsigned)atoi(c)) { todo[k] = was[i]; at[k++] = w[i]; }
            n = k; }
        fflush(stdout); since = exec_tick_ctr;
    }
    if (!strchr(getenv("MKD_OBJECTS"), ',')) return;
    extern MkProc* find_mkproc_pid(int);
    static int free; if (get_konquest_game_mode() == 0 && !find_mkproc_pid(0x9002) && !g_game_info.flag_bits.controllers_disabled) free++; else since = 0;
    (void)since; int t = free - 240, i = t / 60;
    static int was; if (t == was) return; was = t;
    if (t >= 0 && t % 60 == 0 && i < n) { float d = getenv("MKD_FROM") ? atof(getenv("MKD_FROM")) : 5; static const float a = 0; (void)a;
        set_monk_position(at[i].x, at[i].y, at[i].z + d, 3.14159265f); printf("view %d: kind %d at %.1f %.1f %.1f\n", exec_tick_ctr, todo[i], at[i].x, at[i].y, at[i].z); }
}

/* MKD_SPOTS=x,z,x,z...: goes to each, and tells the nearest open places there for a waypoint: free on every side, off everybody's
   way and away from what is walked into or used. */
#include "game/collision.h"
#include "game/konquest_time.h"
static float line_away(float x, float z, float ax, float az, float bx, float bz) {
    float dx = bx - ax, dz = bz - az, l = dx * dx + dz * dz, t = l ? ((x - ax) * dx + (z - az) * dz) / l : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(x - ax - t * dx, z - az - t * dz);
}
static float people_away(float x, float z) {
    extern unsigned int get_row_count_for_table_by_pointer(struct ScriptSlot*, void*);
    float least = 99;
    for (MkPtr* p = konquest_pdata->npc_list; p; p = p->next) {
        KonquestNpc* n = (KonquestNpc*)p->hdr;
        if (p->instance != n->hdr.instance) continue;
        least = fminf(least, hypotf(x - n->initial_position.x, z - n->initial_position.z));
        least = fminf(least, hypotf(x - n->data->position.x, z - n->data->position.z));
        KonquestTimedEvent* e = AT(n->data->timed_events);
        int count = e ? get_row_count_for_table_by_pointer(konquest_pdata->script_owner, e) : 0;
        for (int i = 0; i < count; i++) {
            KonquestWaypoint* w = AT(e[i].path);
            int steps = w ? get_row_count_for_table_by_pointer(konquest_pdata->script_owner, w) : 0;
            for (int k = 0; k + 1 < steps; k++) least = fminf(least, line_away(x, z, w[k].position.x, w[k].position.z, w[k + 1].position.x, w[k + 1].position.z));
        }
    }
    return least;
}
static float triggers_away(float x, float z) {
    float least = 99;
    MkPtr* lists[] = {konquest_pdata->temporary_triggers, konquest_pdata->triggers};
    for (int i = 0; i < 2; i++) for (MkPtr* p = lists[i]; p; p = p->next) {
        struct KonquestTriggerStruct* t = (struct KonquestTriggerStruct*)p->hdr;
        if (p->instance != t->hdr.instance || t->owned_data->radius > 15) continue;
        least = fminf(least, hypotf(x - t->owned_data->position.x, z - t->owned_data->position.z) - t->owned_data->radius);
    }
    return least;
}
void tour_spots(void) {
    static int at = -1, wait; static float spot[64][2]; static int spots;
    if (at < 0) { at = 0; for (const char* c = getenv("MKD_SPOTS"); c && spots < 64 && sscanf(c, "%f,%f", &spot[spots][0], &spot[spots][1]) == 2; spots++) { c = strchr(c, ','); c = c ? strchr(c + 1, ',') : 0; if (c) c++; } }
    if (mode_of_play != 7 || !konquest_pdata || !konquest_hero() || at >= spots || get_konquest_game_mode()) return;
    if (g_game_info.flag_bits.controllers_disabled || ++wait < 60) return;
    if (wait == 60) { set_monk_position(spot[at][0], konquest_hero()->pos.value.y, spot[at][1], 0); return; }
    if (wait < 90) return;
    int told = 0;
    for (float r = 0; r < 14 && told < 4; r += 1) for (int a = 0; a < 16 && told < 4; a++) {
        float x = spot[at][0] + r * sinf(a * 0.3927f), z = spot[at][1] + r * cosf(a * 0.3927f);
        Vec hit, up = {x, 50, z}, down = {x, -50, z};
        float y = collide_segment_against_global_collision_list_quads(&up, &down, &hit) ? hit.y : 0;
        int free = 1; float rough = 0;
        for (int b = 0; b < 16 && free; b++) for (int h = 0; h < 3 && free; h++) {
            Vec from = {x, y + 0.6f + h * 1.6f, z}, to = {x + 2.8f * sinf(b * 0.3927f), from.y, z + 2.8f * cosf(b * 0.3927f)};
            if (collide_segment_against_global_collision_list(&from, &to, &hit, 0) || collide_segment_against_global_collision_list(&to, &from, &hit, 0)) free = 0;
            Vec u = {to.x, 50, to.z}, d = {to.x, -50, to.z};
            float g = collide_segment_against_global_collision_list_quads(&u, &d, &hit) ? hit.y : 0;
            rough = fmaxf(rough, fabsf(g - y));
        }
        float people = people_away(x, z), triggers = triggers_away(x, z);
        if (!free || rough > 0.6f || people < 2.2f || triggers < 3) continue;
        printf("spot %d (%.0f %.0f): %.1f %.2f %.1f, rough %.2f, people %.1f, triggers %.1f\n", at, spot[at][0], spot[at][1], x, y, z, rough, people, triggers); told++;
    }
    if (!told) printf("spot %d (%.0f %.0f): nothing\n", at, spot[at][0], spot[at][1]);
    fflush(stdout); at++; wait = 30;
}

/* MKD_VISIT=ticks: to each of the realm's waypoints in turn, from further off, then before it, where it is woken. */
#include "waypoints.h"
static int only(int i) { char n[8]; snprintf(n, sizeof n, ",%d,", i); return strstr(getenv("MKD_ONLY"), n) != 0; }
/* MKD_STAND=x,z,angle: puts him there once he may walk after tick 600 */
static void stand(void) {
    static int stood; float x, z, angle; const char* at = getenv("MKD_STAND");
    if (stood || !at || exec_tick_ctr < 600 || mode_of_play != 7 || !konquest_pdata || !konquest_hero() || get_konquest_game_mode() || g_game_info.flag_bits.controllers_disabled) return;
    stood = 1;
    if (sscanf(at, "%f,%f,%f", &x, &z, &angle) == 3) set_monk_position(x, konquest_hero()->pos.value.y, z, angle);
}
void tour_visit(void) {
    stand();
    if (!getenv("MKD_VISIT")) return;
    static int at, t, settled; float near = getenv("MKD_NEAR") ? atof(getenv("MKD_NEAR")) : 2.8f; int all = atoi(getenv("MKD_VISIT"));
    if (exec_tick_ctr < 600 && !settled) return;
    settled = 1;
    if (mode_of_play != 7 || !konquest_pdata || !konquest_hero() || (get_konquest_game_mode() && t == 0)) return;
    if (g_game_info.flag_bits.controllers_disabled && t == 0) return;
    while (at < waypoint_count && (waypoints[at].region != konquest_pdata->region_index || (getenv("MKD_ONLY") && !only(at)))) at++;
    if (at >= waypoint_count) return;
    const Waypoint* w = &waypoints[at];
    float s = sinf(w->angle), c = cosf(w->angle);
    extern void konquest_waypoint_arrive(float, float, float, float);
    if (t == 0) { konquest_waypoint_arrive(w->x + s * 8, konquest_hero()->pos.value.y, w->z + c * 8, w->angle + 3.14159265f); printf("visit %d: %d %s\n", exec_tick_ctr, at, w->name); }
    if (t == all / 3) konquest_waypoint_arrive(w->x + s * near, near < 1 ? w->y + 1 : konquest_hero()->pos.value.y, w->z + c * near, w->angle + 3.14159265f);
    if (t == all / 3 + 30) printf("at %.1f %.2f %.1f, ground %.2f\n", konquest_hero()->pos.value.x, konquest_hero()->pos.value.y, konquest_hero()->pos.value.z, konquest_hero()->ground_colls_y);
    if (t == all * 2 / 3) printf("woken: %d\n", waypoints_press());
    if (++t >= all) { t = 0; at++; }
}

/* MKD_WHERE=from-to: where the camera and Shujinko are, tick by tick. */
void tour_where(void) {
MkObj* cam = camera_item.obj; if (!cam) return;
    const float* eye = &cam->pos.value.x;
    static int from = -1, to; const char* w = getenv("MKD_WHERE");
    if (from < 0) { from = 0; if (w) sscanf(w, "%d-%d", &from, &to); }
    if (exec_tick_ctr < from || exec_tick_ctr >= to || mode_of_play != 7 || !konquest_pdata) return;
    MkObj* hero = konquest_hero(); KonquestNpc* n = (KonquestNpc*)konquest_pdata->movement_npc;
    MkObj* h = n && n->animation ? n->animation->object : 0;
    printf("where %d: camera %.2f %.2f %.2f, hero %.2f %.2f(%.2f) %.2f", exec_tick_ctr, eye[0], eye[1], eye[2], hero ? hero->pos.value.x : 0, hero ? hero->pos.value.y : 0, hero ? hero->ground_colls_y : 0, hero ? hero->pos.value.z : 0);
    if (h) printf(", npc %.2f %.2f(%.2f) %.2f", h->pos.value.x, h->pos.value.y, h->ground_colls_y, h->pos.value.z);
    AnimPdata* an = konquest_pdata->hero_anim;
    if (hero && an) printf(", state %d, mode %d, frame %.2f, weights %.2f %.2f, vel %.3f %.3f, still %d", konquest_pdata->hero_state, get_konquest_game_mode(), an->frame, an->obj_movement_weight, an->old_obj_movement_weight, hero->pos_vel.x, hero->pos_vel.z, hero->flags.still_move);
    printf("\n");
}

void tour_award(int type, const char* model, int value, int mode) {
    if (getenv("MKD_TOUR")) printf("tour %d: award type %d, %s, %d, mode %d\n", exec_tick_ctr, type, model ? model : "-", value, mode);
}
