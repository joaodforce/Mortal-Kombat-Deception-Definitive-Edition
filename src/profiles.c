/* Which profile player one goes on with. The console asks for a profile's kode each time; here the profiles are a list to choose
   from, and the one chosen stays until the player puts it away or takes another. One can be the default: it is there from the start.
   That is a setting of this device, so a family's devices can each have another. */
#include "profiles.h"
#include "game/memcard.h"
#include "game/nbc.h"
#include "game/profile_unlock.h"
#include "platform/gcmcard.h"
#include "platform/main.h"
#include "runtime/outlive.h"
#include "savefile.h"
#include <stddef.h>
#include <string.h>

extern int p1_rumble_on;
extern void reset_sg_status(StorageDevice* device, int slot);
extern void move_player_name(char* src, char* dest);
_Static_assert(offsetof(StorageDevice, profiles) - offsetof(StorageDevice, settings_padA4) == 4, "four bytes the console leaves unused");

static OUTLIVES unsigned int wanted;     /* the one to go on with; 0: none */
static OUTLIVES int begun;
static OUTLIVES int put_away;
static OUTLIVES unsigned int before;     /* the one that was put away to look at the list in the menu */
extern int mode_of_play;

/* A profile is known by its number and its kode, as in savesync.c. */
static unsigned int mark_of(const PlayerProfile* p) {
    unsigned int h = 2166136261u, id = p->idChecksum;
    for (int i = 0; i < 4; i++) h = (h ^ (id >> 8 * i & 255)) * 16777619u;
    for (int i = 0; i < 6; i++) h = (h ^ p->common.pin[i]) * 16777619u;
    return h ? h : 1;
}
static unsigned int the_default(void) { unsigned int m; memcpy(&m, DEVICE_AT(0)->settings_padA4, 4); return m; }
static void set_default(unsigned int m) {
    memcpy(DEVICE_AT(0)->settings_padA4, &m, 4);
    save_write(offsetof(StorageDevice, settings_padA4) - offsetof(StorageDevice, settings), &m, 4);
}
static int slot_of(unsigned int m) {
    for (int i = 0; m && i < STORAGE_MAX_SLOTS; i++) if (DEVICE_AT(0)->profiles[i].present && mark_of(&DEVICE_AT(0)->profiles[i]) == m) return i;
    return -1;
}

void profiles_chosen(void) { put_away = 0; before = 0; wanted = mark_of(&p1_profile); begun = 1; }
void profiles_none(void) { before = mode_of_play == 0xD ? wanted : 0; wanted = 0; begun = 1; put_away = 1; }
/* A list of one is not shown, as that one is loaded at once, but for the player who has just put it away. */
int profiles_list_one(void) { int one = put_away; put_away = 0; return one; }

void profiles_at_menu(void) {
    if (p1_profile_status == 1) { profiles_chosen(); return; }
    if (!begun) wanted = the_default();
    begun = 1;
    if (wanted == 0) return;
    int slot = slot_of(wanted);
    if (slot < 0) slot = slot_of(wanted = the_default());        /* it was deleted */
    if (slot < 0 || DEVICE_AT(0)->inUse[slot]) return;
    p1_profile_status = 1; p1_profile_device = 0; p1_profile_slot = slot;
    memory_load_profile(0, &DEVICE_AT(0)->profiles[slot]);
    mark_profile_as_in_use(0, slot);
    p1_rumble_on = p1_profile.common.rumble;
    profile_code_state[0] = 7;      /* loaded */
}

/* The player left the list without choosing: 1 if the profile from before is back. */
int profiles_go_back(void) {
    if (before == 0) return 0;
    wanted = before; before = 0;
    profiles_at_menu();
    return p1_profile_status == 1;
}

int profile_is_default(int slot) { return slot >= 0 && slot < STORAGE_MAX_SLOTS && slot_of(the_default()) == slot; }
void profile_set_default(int slot, int on) {
    if (slot < 0 || slot >= STORAGE_MAX_SLOTS || !DEVICE_AT(0)->profiles[slot].present) return;
    unsigned int m = mark_of(&DEVICE_AT(0)->profiles[slot]);
    set_default(on ? m : 0);
    if (on && p1_profile_status != 1) wanted = m;       /* and it is there on the way back to the menu */
}

int profile_new(const char* name, int icon) {
    StorageDevice* d = DEVICE_AT(0);
    int slot = 0, first = count_all_profiles() == 0;
    unsigned int id;
    while (slot < STORAGE_MAX_SLOTS && d->profiles[slot].present) slot++;
    if (slot == STORAGE_MAX_SLOTS) return 0;
    PlayerProfile* p = &d->profiles[slot];
    reset_sg_status(d, slot);
    p->common.icon = icon;
    move_player_name((char*)name, p->common.name);
    memset(p->common.pin, 1, sizeof p->common.pin);      /* the first button six times, for a version of the game that still asks */
    p->present = 1;
    do id = save_new_number(); while (id == 0);
    p->idChecksum = id;          /* the profiles of several devices come together, so it must be a new one everywhere */
    if (!save_to_memcard_w_error(0, 6, nbc_find_text(0x30, 1), &d->settings, 0, &d->freeBlocks, &d->freeBytes)) return 0;
    wanted = mark_of(p); begun = 1;
    if (first) set_default(wanted);
    return 1;
}
