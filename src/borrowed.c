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

/* mk_chess.c, but every fight's flying blood uses it */
MkObj* mk_chess_launch_fx_at_pos_with_obj_emit_based(unsigned int effect, float x, float y, float z) {
    MkPfx* particle;
    MkObj* object;
    if (effect == 0) return 0;
    fx_reset_emit(effect);
    particle = pfx_from_emitter(effect);
    if (particle == 0) return 0;
    object = pfx_bind_emitter_num_to_new_obj(particle, 0x8227, emitter_id_from_handle(effect));
    if (object == 0) return 0;
    object->flags.airborne = 1;
    object->pos.value.x = x; object->pos.value.y = y; object->pos.value.z = z;
    update_mkobj(object);
    fx_resume_emit(effect);
    return object;
}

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

/* mk_chess.c */
extern void fx_reset(unsigned int handle);
extern MkPfx* pfx_from_handle(unsigned int handle);
extern MkObj* pfx_bind_to_new_obj(MkPfx* pfx, int type);
MkObj* launch_fx_at_pos_with_obj(unsigned int effect, float x, float y, float z) {
    MkPfx* particle = pfx_from_handle(effect);
    MkObj* object;
    fx_reset(effect);
    if (particle == 0) return 0;
    object = (MkObj*)pfx_get_emitter_obj(particle, 0);
    if (object == 0) object = pfx_bind_to_new_obj(particle, 0x8227);
    if (object == 0) return 0;
    object->flags.airborne = 1;
    object->pos.value.x = x; object->pos.value.y = y; object->pos.value.z = z;
    update_mkobj(object);
    fx_resume_emit(effect);
    return object;
}
void mk_chess_load_chess_table(void* table) {}                          /* arenas offer it, only chess uses it */
void set_texture_mipmap_KL_manual(void* texture, int k, float l) {}     /* how a console picks smaller pictures; the renderer does it its own way */
