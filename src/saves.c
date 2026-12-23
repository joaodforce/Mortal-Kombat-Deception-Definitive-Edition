/* The console's memory cards (platform/gcmcard.c). There is one, always in the first slot, and it is a file (savefile.c);
   it is there from the start, so nobody is asked to format or create anything. The second slot is empty. */
#include "game/memcard.h"
#include "game/mcardmsg.h"
#include "platform/gcmcard.h"
#include "platform/gcmcardmsg.h"
#include "runtime/outlive.h"
#include "savefile.h"
#include "savesync.h"
#include "saves.h"
#include "game/plyrprofile.h"
#include <stddef.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#include <stdio.h>
#include <string.h>

int gc_seek_position, force_insertions, force_removals;
const int mcmasks[2] = {1, 2};
_Static_assert(sizeof(PlayerProfile) == PROFILE_SIZE && sizeof(GameSettings) + 4 + STORAGE_MAX_SLOTS * PROFILE_SIZE + 8 == STORAGE_LOAD_SIZE, "what is saved must be the same everywhere");
#define AT(place, field) (place == offsetof(PlayerProfile, field))
_Static_assert(PROFILE == PROFILE_SIZE && PROFILES == STORAGE_MAX_SLOTS && REGIONS_AT == STORAGE_LOAD_SIZE && PROFILES_AT == offsetof(StorageDevice, profiles) - offsetof(StorageDevice, settings)
    && AT(AT_NAME, common.name) && AT(AT_PIN, common.pin) && AT(AT_RECORD, common.arcade_wins) && AT(AT_RECORD + 4 * RECORDS, common.pad30) && AT(AT_KOINS, common.koins) && AT(AT_SPENT, common.spent_koins)
    && AT(AT_COFFINS, common.coffin_bits) && COFFINS == sizeof(p1_profile.common.coffin_bits) && AT(AT_UNLOCKED, common.unlock_cat1) && AT(AT_UNLOCKED + UNLOCKED, konquest)
    && AT(AT_KONQUEST, konquest) && AT(AT_KONQUEST + KONQUEST, chess_local_ai_wins) && AT(AT_KQ_SERIAL, konquest.profile_serial) && AT(AT_KQ_DIRTY, konquest.regions_dirty) && AT(AT_KQ_STATE, konquest.regions_loaded_mask)
    && AT(AT_CHESS, chess_local_ai_wins) && AT(AT_CHESS + 4 * CHESS, bg_team_valid) && AT(AT_PUZZLE, puzzle_stats) && AT(AT_CHAIN, puzzle_stats.best_chain) && AT(AT_DROP, puzzle_stats.best_counter_drop)
    && AT(AT_PRESENT, present) && AT(AT_ID, idChecksum), "savesync.h must find everything in a profile");
#undef AT

int init_gc_memcard(void) { return 1; }
int update_storage_status(int flag) { return update_storage_status_for_one_device(0); }
int update_storage_status_for_one_device(long device) {
    static OUTLIVES int there;
    if (device != 0) return 0;
    if (there) {
        for (int i = 0; i < STORAGE_MAX_SLOTS; i++) if (DEVICE_AT(0)->inUse[i]) return 0;
        if (!save_news(&DEVICE_AT(0)->settings, STORAGE_LOAD_SIZE)) return 0;
    } else save_news(&DEVICE_AT(0)->settings, STORAGE_LOAD_SIZE);
    there = 1;
    insert_mu(0, 0, 0);
    return 1;
}

/* The main menu begins. A profile stays in use there, so this is the time to bring it up to date. */
void saves_at_menu(void) {
    int* status[2] = {&p1_profile_status, &p2_profile_status}, *slot[2] = {&p1_profile_slot, &p2_profile_slot}, used[STORAGE_MAX_SLOTS];
    PlayerProfile* mine[2] = {&p1_profile, &p2_profile};
    memcpy(used, DEVICE_AT(0)->inUse, sizeof used); memset(DEVICE_AT(0)->inUse, 0, sizeof used);
    int news = update_storage_status_for_one_device(0);
    memcpy(DEVICE_AT(0)->inUse, used, sizeof used);
    for (int i = 0; news && i < 2; i++) {
        if (*status[i] != 1 || *slot[i] < 0) continue;
        PlayerProfile* p = &DEVICE_AT(0)->profiles[*slot[i]];
        if (p->present && p->idChecksum == mine[i]->idChecksum) memory_load_profile(i, p);
        else if (i == 0) unload_p1_player_profile(); else unload_p2_player_profile();       /* deleted on another device */
    }
    if (news) summarize_unlocked_items();
}

int load_from_memcard2(int device, int kind, unsigned int offset, const char* s, const char* file, void* to, int size, const char* name, int length,
                       unsigned int* blocks, int* bytes, int* bad) {
    *bad = 0; *blocks = 1000; *bytes = 1 << 23;
    if (device) return STORAGE_STATUS_ABSENT;
    save_read(offset, to, size);        /* a first start keeps the empty profiles that are in there */
    return STORAGE_STATUS_OK;
}
int save_to_memcard2(int device, int kind, unsigned int offset, int create, const char* s, const char* file, void* from, int size,
                     unsigned int* blocks, int* bytes, int plain, int a, int mode, int b) {
    *blocks = 1000; *bytes = 1 << 23;
    if (device) return STORAGE_STATUS_ABSENT;
    return save_write(offset, from, size) ? STORAGE_STATUS_OK : STORAGE_STATUS_ERROR_B;
}
int gc_delete_file(int device, const char* name) { return 0; }
int gc_format_procedure(int device) { return 0; }
int format_card_and_create_mkda_file(int device) { return 0; }

static int settle(int* result, int device) {
    DEVICE_AT(device)->status = *result;
    if (*result == STORAGE_STATUS_OK) storage_status_change_calculations(device);
    else if (device == 0) DEVICE_AT(device)->status = STORAGE_STATUS_OK;        /* the disk may be full now and not the next time */
    summarize_unlocked_items();
    return 1;
}
int check_save_profile_result(int* result, int device, int flag) { return settle(result, device); }
int check_load_profile_result(int* result, int device) { return settle(result, device); }
int check_save_region_data_result(int* result, int device, int mode) { return 1; }
int bad_save_region_data_result_resolution(int* result, int device) { return 1; }
int check_load_region_data_result(int* result, int device, int scratch, int flag) { return 1; }
int bad_load_region_data_result_resolution(int* result, int device) { return 1; }

#if defined(__APPLE__) && TARGET_OS_IOS
#define THIS "This device"
#else
#define THIS "This computer"
#endif
char* get_device_reference_name(int device) { return device == 0 ? THIS : ""; }
