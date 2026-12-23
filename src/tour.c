/* For tests: MKD_TOUR=1 plays Konquest's story by itself. Whenever Shujinko is free to walk, he is put at the green
   beam and talks to whoever is there; every other window is answered with the third attack button. Fights count as
   won with MKD_PASS; MKD_TOUR_END=n leaves the rest to --input after n ticks. What changes on the way is printed. */
#include "game/game_info.h"
#include "game/konquest.h"
#include "game/konquest_npc.h"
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
