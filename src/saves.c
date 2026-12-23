/* The console's memory cards (platform/gcmcard.c). There is one, always in the first slot, and it is a file (savefile.c);
   it is there from the start, so nobody is asked to format or create anything. The second slot is empty. */
#include "game/memcard.h"
#include "game/mcardmsg.h"
#include "platform/gcmcard.h"
#include "platform/gcmcardmsg.h"
#include "runtime/outlive.h"
#include "savefile.h"
#include <stdio.h>

int gc_seek_position, force_insertions, force_removals;
const int mcmasks[2] = {1, 2};
_Static_assert(sizeof(PlayerProfile) == PROFILE_SIZE && sizeof(GameSettings) + 4 + STORAGE_MAX_SLOTS * PROFILE_SIZE + 8 == STORAGE_LOAD_SIZE, "what is saved must be the same everywhere");

int init_gc_memcard(void) { return 1; }
int update_storage_status(int flag) { return update_storage_status_for_one_device(0); }
int update_storage_status_for_one_device(long device) {
    static OUTLIVES int there;
    if (device != 0 || there) return 0;
    there = 1;
    insert_mu(0, 0, 0);
    return 1;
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

char* get_device_reference_name(int device) { return device == 0 ? "This computer" : ""; }
