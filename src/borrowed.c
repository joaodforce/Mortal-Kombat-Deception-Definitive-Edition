/* Single functions the fights need from files that are otherwise not part of the port yet. */
#include "game/fx.h"
#include "game/game_info.h"
#include "runtime/plyr_pdata.h"
#include "game/pfxscript.h"
#include "runtime/mk_obj.h"
#include "runtime/mk_particle.h"
#include "runtime/mk_plugins.h"
#include "rw/rwengine.h"
#include <string.h>

extern MkPfx* pfx_from_emitter(unsigned int handle);
extern int emitter_id_from_handle(unsigned int handle);
extern MkObj* pfx_bind_emitter_num_to_new_obj(MkPfx* pfx, int type, int emitter);
extern void fx_reset_emit(unsigned int handle), fx_resume_emit(unsigned int handle);

/* display.c and shadow.c: the renderer draws what is in the arena's list and drops what is destroyed, and takes the
   floor's height from the level. */
void pull_clump_from_world(struct RpClump* clump) {}
void shadow_set_new_ground_plane(struct PlyrPdata* owner, MkObj* ground, float y) {}

/* specular.c: every body gets room for the places of its limbs, in case they come off */
extern RpClump* RpClumpForAllAtomics(RpClump* clump, RpAtomic* (*each)(RpAtomic*, void*), void* data);
static RpAtomic* make_limb_places(RpAtomic* atomic, void* unused) {
    MkSobj* s = MK_ATOMIC_PLUGIN(atomic)->sobj;
    if (s && s->matrices == 0) {
        LimbSet* limbs = rwEngineRecord()->unk134.unk00.unk00(sizeof *limbs, 0x30000);
        memset(limbs, 0, sizeof *limbs);
        for (int i = 0; i < 30; i++) { RwMatrix* m = &limbs->matrices[i]; m->right.x = m->up.y = m->at.z = 1; m->flags = 0x20003; }
        s->matrices = (RwMatrix*)limbs;
    }
    return atomic;
}
void specskin_initialize_clump(RpClump* clump) { RpClumpForAllAtomics(clump, make_limb_places, 0); }
void specskin_force_clipping_clump(RpClump* clump, int value) {}    /* the PC clips everything */

void set_texture_mipmap_KL_manual(void* texture, int k, float l) {}     /* how a console picks smaller pictures; the renderer does it its own way */

/* konquest_npc.c and konquest.c: the simple bodies of Konquest, which also walk through the Krypt */
int konquest_human_bones[17] = {16, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0};
static int konquest_bones_mirrored[16] = {0, 2, 1, 3, 5, 4, 6, 8, 7, 11, 10, 9, 13, 12, 15, 14};
MkFlippedBoneMap flipped_konquest_human_bones = {16, konquest_bones_mirrored};
struct GroundCollisionEntry monk_ground_colls[3] = {{7, {0, 0, 0}, 0.1f}, {8, {0, 0, 0}, 0.1f}, {-1, {0, 0, 0}, 0}};
