#ifndef MKD_TABLES_H
#define MKD_TABLES_H
#include "runtime/plyr_pdata.h"
struct WeaponDefinition* native_weapon(void* from);
PlyrStyleDefinition* native_style(void* table);
FighterRuntimeData* native_fighter(void* table);
struct PfxParametricEffectDescription* native_parametric_effect(void* from);
struct PfxStepEffectDescription* native_step_effect(void* from);
struct BloodSurface* native_blood_file(const void* file, struct BloodPath** paths);
int native_tables_agree(void);
#endif
