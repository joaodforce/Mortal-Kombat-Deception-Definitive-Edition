#ifndef MKD_TABLES_H
#define MKD_TABLES_H
#include "runtime/plyr_pdata.h"
struct WeaponDefinition* native_weapon(void* from);
PlyrStyleDefinition* native_style(void* table);
FighterRuntimeData* native_fighter(void* table);
struct PfxParametricEffectDescription* native_parametric_effect(void* from);
struct PfxStepEffectDescription* native_step_effect(void* from);
struct BloodSurface* native_blood_file(const void* file, struct BloodPath** paths);
void native_place_without_scenery(void);
struct PuzzleNetworkArrayEntry* native_piece_sequences(const void* table);
int native_puzzle_arena(void), native_puzzle_super(void), native_puzzle_winner(int tick);      /* for tests, or -1 */
void native_wide_screen(int on);     /* within a menu: whether it fills a wide window */
int native_tables_agree(void);
#endif
