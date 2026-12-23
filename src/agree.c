/* What two players' games must agree on after every tick, in a few numbers: online play compares them, and so does tools/same.py. */
#include "game/game_info.h"
#include "game/plyr.h"
#include "runtime/anim_pdata.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_pdata.h"
#include "runtime/plyr_pdata.h"
#include "rw/rwcore_types.h"
#include "agree.h"

extern unsigned int mt[]; extern int mti, exec_tick_ctr, mode_of_play;
extern RwMatrix* camera_mat;
static unsigned int mix(unsigned int h, const void* p, int n) { for (const unsigned char* c = p; n--; c++) h = (h ^ *c) * 16777619u; return h; }

void agree(unsigned int out[3]) {
    PlyrInfo* players[2] = {&g_game_info.plyr0, &g_game_info.plyr1};
    unsigned int h = mix(2166136261u, &exec_tick_ctr, 4);
    h = mix(h, &mode_of_play, 4);
    for (int i = 0; i < 2; i++) {
        PlyrInfo* p = players[i];
        h = mix(h, &p->player_index, 4); h = mix(h, &p->field_44, 4); h = mix(h, &p->life, 4);
        if (p->mirror_a == 0 || p->pdata == 0) continue;
        AnimPdata* a = (AnimPdata*)pdata_of_proc(p->pdata->anim_proc);
        h = mix(h, &p->pdata->state, 4); h = mix(h, &p->mirror_a->pos.value, 12); h = mix(h, &p->mirror_a->ang.y, 4);
        if (a) { h = mix(h, &a->frame, 4); h = mix(h, &a->step, 4); }
    }
    out[0] = h;
    out[1] = mix(mix(2166136261u, &mti, 4), mt, 624 * 4);       /* the dice */
    out[2] = camera_mat ? mix(2166136261u, &camera_mat->pos_row.value, 12) : 0;
}
