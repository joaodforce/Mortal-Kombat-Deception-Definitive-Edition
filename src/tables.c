/* Script tables that the game's compiled code reads through structures with addresses in them. The tables hold
   32-bit addresses, so each is copied once into the shape the 64-bit program expects. */
#include <stddef.h>
#include "runtime/wide.h"
#include "runtime/mk_cmdscript.h"
#include "runtime/plyr_pdata.h"
#include "game/weapon_types.h"
#include "game/blood_asset.h"
#include "tables.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Copies words, giving the listed ones the full width of an address. The list is in rising order and ends in -1.
   From one word to another the table is pairs of a number and an address, each pair a structure of its own. */
static void* widen(const uint32_t* from, int words, const int* addresses, size_t size, int pairs, int pairs_end) {
    unsigned char* to = game_alloc(size);
    size_t at = 0;
    for (int i = 0; i < words; i++) {
        if (*addresses == i) {
            void* wide = WIDE(from[i]);
            at = (at + 7) & ~(size_t)7;
            memcpy(to + at, &wide, 8); at += 8; addresses++;
        } else {
            if (i >= pairs && i < pairs_end) at = (at + 7) & ~(size_t)7;
            memcpy(to + at, &from[i], 4); at += 4; }
    }
    return to;
}

static void* widen_list(const void* list, int n) {      /* n addresses, or up to an empty one if n is 0 */
    const uint32_t* from = list;
    void** to;
    if (from == 0) return 0;
    if (n == 0) while (from[n++]) {}
    to = game_alloc(n * sizeof *to);
    for (int i = 0; i < n; i++) to[i] = WIDE(from[i]);
    return to;
}

static WeaponDefinition* weapon(const void* from) {
    static const int a[] = {0, 1, 12, 13, 15, 16, 17, 27, -1};
    _Static_assert(offsetof(WeaponDefinition, impale_data) == 144 && sizeof(WeaponDefinition) == 152, "weapon");
    return from ? widen(from, 28, a, sizeof(WeaponDefinition), 0, 0) : 0;
}

WeaponDefinition* native_weapon(void* from) { return weapon(from); }

/* The copies live as long as the program; a script loaded again at the same place is read afresh. */
PlyrStyleDefinition* native_style(void* from) {
    int a[64], n = 0;
    PlyrStyleDefinition* d;
    static const int head[] = {1, 2, 3, 5, 6};
    if (from == 0) return 0;
    for (int i = 0; i < 5; i++) a[n++] = head[i];
    for (int i = 0; i < 14; i++) a[n++] = 32 + 2 * i + 1;
    for (int i = 0; i < 25; i++) a[n++] = 60 + 2 * i + 1;     /* a script function's number or an address */
    a[n] = -1;
    d = widen(from, 110, a, sizeof *d, 32, 110);
    d->primary_weapon = weapon(d->primary_weapon);
    d->secondary_weapon = weapon(d->secondary_weapon);
    return d;
}

FighterRuntimeData* native_fighter(void* from) {
    static const int a[] = {1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14, 15, 19, 20, 21, 22, 23, 32, 33, 38, 39, 40, 41, 43, 44, 45, 46,
                            48, 50, 52, 54, 56, 58, 60, 62, 64, 66, 68, 70, 72, 74, -1};
    static const int fatality[] = {0, 6, -1}, map[] = {1, -1};
    FighterRuntimeData* d;
    if (from == 0) return 0;
    d = widen(from, 81, a, sizeof *d, 47, 75);
    d->style_scripts = widen_list(d->style_scripts, 3);
    d->effect_banks = widen_list(d->effect_banks, 0);
    d->alternate_effect_banks = widen_list(d->alternate_effect_banks, 0);
    if (d->fatality_definition) d->fatality_definition = widen((void*)d->fatality_definition, 15, fatality, sizeof(FatalityDefinition), 0, 0);
    if (d->primary_mirror_bone_map) d->primary_mirror_bone_map = widen(d->primary_mirror_bone_map, 2, map, sizeof(PlyrMirrorBoneMap), 0, 0);
    if (d->alternate_mirror_bone_map) d->alternate_mirror_bone_map = widen(d->alternate_mirror_bone_map, 2, map, sizeof(PlyrMirrorBoneMap), 0, 0);
    return d;
}

/* What a particle effect is made of (pfxscript.c); both hold the emitter's table, which has no addresses. */
struct PfxParametricEffectDescription* native_parametric_effect(void* from) {
    static const int a[] = {0, 2, 3, 4, 5, 6, -1};
    return widen(from, 19, a, 112, 0, 0);
}
struct PfxStepEffectDescription* native_step_effect(void* from) {
    static const int a[] = {0, 2, 3, 4, -1}, texture[] = {0, -1};
    void** d = widen(from, 10, a, 64, 0, 0);
    if (d[2]) d[2] = widen(d[2], 4, texture, 24, 0, 0);
    return (void*)d;
}

/* Where blood can run on a fighter: a rough skin and ten paths over it. The file holds offsets from its own start. */
BloodSurface* native_blood_file(const void* file, BloodPath** paths) {
    const uint32_t* f = file;
    BloodSurface* s;
    if (f == 0) return 0;
    s = game_alloc(sizeof *s + 10 * sizeof(BloodPath));
    s->vertex_count = f[0]; s->vertices = (void*)((char*)file + f[1]); s->record_count = f[2]; s->triangles = (void*)((char*)file + f[3]);
    for (int i = 0; i < 10; i++) {
        const uint32_t* p = (void*)((char*)file + f[6 + i]);
        BloodPath* to = paths[i] = (BloodPath*)(s + 1) + i;
        to->point_count = p[1]; to->record_indices = (void*)((char*)file + p[2]); to->corner_indices = (void*)((char*)file + p[3]);
        memcpy(&to->interpolation_bias, p + 4, 12);
    }
    return s;
}

/* Puzzle Kombat's orders of pieces: pairs of a list's address and a number, up to an empty one. */
struct PuzzleNetworkArrayEntry* native_piece_sequences(const void* table) {
    const uint32_t* from = table;
    struct { void* sequence; int64_t number; }* to;
    int n = 1;
    while (from[2 * n - 2]) n++;
    to = game_alloc(n * sizeof *to);
    for (int i = 0; i < n; i++) { to[i].sequence = WIDE(from[2 * i]); to[i].number = from[2 * i + 1]; }
    return (void*)to;
}

/* Checks that the lists above agree with the structures. */
int native_tables_agree(void) {
    uint32_t t[110];
    for (int i = 0; i < 110; i++) t[i] = 0;
    t[73] = 7; t[75] = 1; t[80] = 9; t[27] = 5;
    t[4] = 0;
    FighterRuntimeData* f = native_fighter(t);
    int ok = f->tables[13].usable_row_count == 7 && f->getup_script_12C == 1 && f->pain_voice == 9 && f->win_sound_id == 5;
    for (int i = 0; i < 110; i++) t[i] = 0;
    t[31] = 3; t[58] = 4; t[108] = 6; t[109] = 8;
    PlyrStyleDefinition* s = native_style(t);
    ok = ok && *(int*)&s->camera_distance_offset == 3 && s->ai_tables[13].usable_row_count == 4 && s->attacks[24].opcode == 6 && s->attacks[24].argument == 8;
    if (!ok) fprintf(stderr, "fighter %d %u %u %d; style %d %d %d %d\n", f->tables[13].usable_row_count, f->getup_script_12C, f->pain_voice, f->win_sound_id,
                     *(int*)&s->camera_distance_offset, s->ai_tables[13].usable_row_count, s->attacks[24].opcode, s->attacks[24].argument);
    return ok;
}
