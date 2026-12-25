/* Deadly Alliance's outfits for the six fighters who are in both games, and Scorpion's Monster skin, which is on Deception's own disc.
   tools/deadly_outfits.py brings the outfits into data/outfits.ssf. One is loaded over the fighter's first outfit, so whatever it lacks, such as the weapons, is still his own;
   how its loose cloth hangs, and the lightning, fire and mist about three of them, are done here as Deadly Alliance does them. */
#include "game/plyr.h"
#include "game/fx.h"
#include "game/game_info.h"
#include "game/weapon_types.h"
#include "runtime/plyr_pdata.h"
#include "runtime/plyr_info.h"
#include "runtime/mk_fileinfo.h"
#include "runtime/mk_particle.h"
#include "libmkparticle/texture_anim.h"
#include "runtime/mk_proc.h"
#include "runtime/mk_pdata.h"
#include "runtime/section.h"
#include "runtime/asset.h"
#include "runtime/image.h"
#include "platform/main.h"
#include "game/cloth.h"
#include "runtime/anim_api_ext.h"
#include "game/settings.h"
#include "rw/rphanim.h"
#include "rw/rpskin.h"
#include "rw/rwengine.h"
#include "assets.h"
#include "files.h"
#include "outfits.h"
#include "input.h"
#include "scene.h"
#include "runtime/outlive.h"
#include "game/pselect.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern PlyrPdata* plyr_pdata;
extern MkObj* plyr_obj;
extern int limb_meat_chunk_list[];
extern void hide_material(RpMaterial* material);
extern void mks_cloth_bones_init_by_tbl(struct ClothInitEntry* table, int count), mks_mat_id_set_zbias(int id, float bias), mks_cb1_eq_cloth_bone(int id), mks_cb2_eq_cloth_bone(int id),
    mks_insert_cloth_force_bones(float length, float stiffness), mks_cb1_set_ground_y(float y), mks_cb1_add_coll_pt(float x, float y, float z), mks_cb1_set_coll_offset(float x, float y, float z),
    mks_set_cb1_target_bone_cb2(void), mks_cc1_eq_insert_cloth_coll(int bone, float radius), mks_ccp1_eq_insert_cloth_coll_plane(int bone, float distance, float x, float y, float z),
    mks_cc1_insert_cb1(void), mks_cc1_expand_cyl(float top, float bottom), mks_ccp1_insert_cb1(void), mks_cc1_set_coll_fnc_eq_cloth_coll_point_cyl_inside(void),
    mks_cc1_set_coll_fnc_eq_cloth_coll_point_cyl_abs(void);

/* ---- how the cloth hangs: what start_rayden_bones and its like set up in Deadly Alliance ---- */

/* DEPTH: a material, and how much nearer to the eye it counts. The next are about one piece of cloth: the FLOOR under it, a further POINT of it and the OFFSET at which it touches things, the piece it hangs
   TOWARDS, and how far it stays from another (BETWEEN: length, strength). Then what it cannot go through: a PLANE at a bone (direction, distance), or a cylinder round one
   (radius, how much longer above and below), which two kinds of measure differently and one keeps it WITHIN, or a plane that SPANs hips and knees; and which pieces that is for, as HANGS. */
enum { DEPTH = 1, FLOOR, POINT, OFFSET, TOWARDS, BETWEEN, PLANE, ROUND, ROUND_ABS, WITHIN, SPAN, HANGS };
typedef struct Step { unsigned char what, a, b; float v[4]; } Step;

static const Step raiden_1[] = {
    {DEPTH, 1, 0, {0.05f}}, {DEPTH, 2, 0, {-0.06f}}, {DEPTH, 3, 0, {-0.1f}}, {DEPTH, 4, 0, {-0.1f}}, {POINT, 16, 0, {0.04f, 0, 0}}, {POINT, 16, 0, {-0.04f, 0, 0}}, {OFFSET, 16, 0, {0, 0.01f, 0.04f}},
    {POINT, 17, 0, {0.04f, 0, 0}}, {POINT, 17, 0, {-0.04f, 0, 0}}, {OFFSET, 17, 0, {0, 0.01f, 0.04f}}, {POINT, 18, 0, {0.04f, 0, 0}}, {POINT, 18, 0, {-0.04f, 0, 0}}, {OFFSET, 18, 0, {0, 0.01f, 0.04f}},
    {OFFSET, 12, 0, {-0.03f, 0, -0.06f}}, {FLOOR, 13, 0, {0.1f}}, {OFFSET, 13, 0, {-0.03f, 0, -0.06f}}, {FLOOR, 14, 0, {0.1f}}, {OFFSET, 14, 0, {-0.03f, 0, -0.06f}}, {FLOOR, 15, 0, {0.1f}}, {OFFSET, 7, 0, {0, 0, -0.06f}},
    {FLOOR, 8, 0, {0.1f}}, {OFFSET, 8, 0, {0, 0, -0.06f}}, {FLOOR, 9, 0, {0.1f}}, {OFFSET, 9, 0, {0, 0, -0.06f}}, {FLOOR, 10, 0, {0.1f}}, {OFFSET, 2, 0, {0.03f, 0, -0.06f}}, {FLOOR, 3, 0, {0.1f}},
    {OFFSET, 3, 0, {0.03f, 0, -0.06f}}, {FLOOR, 4, 0, {0.1f}}, {OFFSET, 4, 0, {0.03f, 0, -0.06f}}, {FLOOR, 5, 0, {0.1f}}, {PLANE, 0, 0, {0, 0.0995f, -0.995f, 0.1493f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 4}, {HANGS, 12},
    {HANGS, 13}, {HANGS, 14}, {PLANE, 0, 0, {0, 0.0995f, -0.995f, 0.209f}}, {HANGS, 7}, {HANGS, 8}, {HANGS, 9}, {PLANE, 0, 0, {0, -0.7682f, 0.6402f, 0.1152f}}, {HANGS, 16}, {HANGS, 17}, {HANGS, 18},
    {PLANE, 4, 0, {-0.9578f, 0, 0.2873f, 0.0958f}}, {HANGS, 16}, {HANGS, 17}, {HANGS, 18}, {PLANE, 5, 0, {0.9578f, 0, 0.2873f, 0.0958f}}, {HANGS, 16}, {HANGS, 17}, {HANGS, 18}, {ROUND, 4, 0, {0.16f, 0, 0}},
    {HANGS, 17}, {HANGS, 18}, {ROUND, 5, 0, {0.16f, 0, 0}}, {HANGS, 17}, {HANGS, 18}, {0}};
static const Step raiden_2[] = {
    {DEPTH, 3, 0, {-0.06f}}, {DEPTH, 4, 0, {-0.06f}}, {DEPTH, 5, 0, {0.18f}}, {PLANE, 4, 0, {0, 0, 1, 0.12f}}, {HANGS, 11}, {PLANE, 4, 0, {0, 0, -1, 0.12f}}, {HANGS, 13}, {PLANE, 5, 0, {0, 0, 1, 0.12f}}, {HANGS, 17},
    {PLANE, 5, 0, {0, 0, -1, 0.12f}}, {HANGS, 15}, {PLANE, 4, 0, {0, 0, 1, 0.2f}}, {HANGS, 12}, {PLANE, 4, 0, {0, 0, -1, 0.2f}}, {HANGS, 14}, {PLANE, 5, 0, {0, 0, 1, 0.2f}}, {HANGS, 18},
    {PLANE, 5, 0, {0, 0, -1, 0.2f}}, {HANGS, 16}, {PLANE, 0, 0, {0, 0.545f, 0.8384f, 0.218f}}, {HANGS, 21}, {HANGS, 22}, {HANGS, 23}, {HANGS, 24}, {HANGS, 25}, {HANGS, 26}, {0}};
static const Step scorpion[] = {
    {DEPTH, 1, 0, {-0.15f}}, {DEPTH, 2, 0, {-0.15f}}, {FLOOR, 1, 0, {0.05f}}, {FLOOR, 2, 0, {0.05f}}, {POINT, 2, 0, {0.08f, 0, 0}}, {POINT, 2, 0, {-0.08f, 0, 0}}, {OFFSET, 2, 0, {0, 0, 0.1f}}, {FLOOR, 3, 0, {0.05f}},
    {POINT, 3, 0, {0.12f, 0, 0}}, {POINT, 3, 0, {-0.12f, 0, 0}}, {OFFSET, 3, 0, {0, 0, 0.1f}}, {ROUND, 1, 0, {0.1f, 0, 0}}, {HANGS, 2}, {HANGS, 3}, {ROUND, 2, 0, {0.1f, 0, 0}}, {HANGS, 2}, {HANGS, 3},
    {ROUND, 4, 0, {0.1f, 0, 0}}, {HANGS, 2}, {HANGS, 3}, {ROUND, 5, 0, {0.1f, 0, 0}}, {HANGS, 2}, {HANGS, 3}, {0}};
static const Step subzero[] = {
    {DEPTH, 1, 0, {-0.05f}}, {DEPTH, 2, 0, {0.05f}}, {TOWARDS, 6, 7}, {TOWARDS, 1, 2}, {TOWARDS, 2, 3}, {TOWARDS, 3, 4}, {TOWARDS, 4, 5}, {TOWARDS, 5, 10}, {TOWARDS, 7, 8}, {TOWARDS, 8, 9}, {TOWARDS, 9, 10},
    {TOWARDS, 10, 5}, {BETWEEN, 3, 8, {0.18f, 0.15f}}, {BETWEEN, 4, 9, {0.18f, 0.15f}}, {BETWEEN, 5, 10, {0.18f, 0.15f}}, {PLANE, 1, 0, {-0.8944f, 0, 0.4472f, 0.0894f}}, {HANGS, 7}, {HANGS, 8}, {HANGS, 9},
    {HANGS, 10}, {PLANE, 1, 0, {-0.9806f, 0, 0.1961f, 0.1667f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 4}, {HANGS, 5}, {PLANE, 2, 0, {0.8944f, 0, 0.4472f, 0.0894f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 4}, {HANGS, 5},
    {PLANE, 2, 0, {0.9806f, 0, 0.1961f, 0.1667f}}, {HANGS, 7}, {HANGS, 8}, {HANGS, 9}, {HANGS, 10}, {PLANE, 0, 0, {0, -0.0499f, 0.9988f, 0.1199f}}, {HANGS, 1}, {HANGS, 2}, {HANGS, 3}, {HANGS, 6}, {HANGS, 7},
    {HANGS, 8}, {0}};
static const Step limei_1[] = {
    {DEPTH, 1, 0, {-0.07f}}, {DEPTH, 2, 0, {0.02f}}, {DEPTH, 3, 0, {-0.04f}}, {DEPTH, 4, 0, {0.02f}}, {DEPTH, 5, 0, {0.04f}}, {FLOOR, 1, 0, {0.13f}}, {FLOOR, 4, 0, {0.13f}}, {FLOOR, 7, 0, {0.13f}}, {FLOOR, 8, 0, {0.13f}},
    {FLOOR, 9, 0, {0.13f}}, {FLOOR, 5, 0, {0.13f}}, {FLOOR, 6, 0, {0.13f}}, {FLOOR, 2, 0, {0.13f}}, {FLOOR, 3, 0, {0.13f}}, {FLOOR, 11, 0, {0.05f}}, {FLOOR, 12, 0, {0.05f}}, {FLOOR, 13, 0, {0.05f}}, {FLOOR, 14, 0, {0.05f}},
    {FLOOR, 15, 0, {0.05f}}, {PLANE, 9, 0, {0.7809f, 0, -0.6247f, -0.0078f}}, {HANGS, 11}, {HANGS, 12}, {HANGS, 13}, {HANGS, 14}, {HANGS, 15}, {PLANE, 9, 0, {-0.7809f, 0, -0.6247f, -0.0078f}}, {HANGS, 11},
    {HANGS, 12}, {HANGS, 13}, {HANGS, 14}, {HANGS, 15}, {PLANE, 9, 0, {0, 0.2425f, -0.9701f, 0.1261f}}, {HANGS, 11}, {HANGS, 12}, {PLANE, 9, 0, {0, 0.0499f, -0.9988f, 0.0799f}}, {HANGS, 13}, {HANGS, 14},
    {HANGS, 15}, {0}};
static const Step limei_2[] = {
    {DEPTH, 1, 0, {0.03f}}, {DEPTH, 2, 0, {-0.07f}}, {DEPTH, 3, 0, {-0.04f}}, {DEPTH, 4, 0, {0.01f}}, {DEPTH, 5, 0, {0.04f}}, {OFFSET, 21, 0, {-0.05f, 0, -0.035f}}, {OFFSET, 22, 0, {-0.05f, 0, -0.035f}},
    {OFFSET, 23, 0, {-0.05f, 0, -0.035f}}, {OFFSET, 24, 0, {-0.05f, 0, -0.035f}}, {OFFSET, 15, 0, {0.05f, 0, -0.035f}}, {OFFSET, 16, 0, {0.05f, 0, -0.035f}}, {OFFSET, 17, 0, {0.05f, 0, -0.035f}},
    {OFFSET, 18, 0, {0.05f, 0, -0.035f}}, {OFFSET, 30, 0, {0, 0, -0.02f}}, {OFFSET, 28, 0, {0, 0, -0.02f}}, {OFFSET, 29, 0, {0, 0, -0.02f}}, {OFFSET, 9, 0, {0, 0, 0.02f}}, {OFFSET, 10, 0, {0, 0, 0.02f}},
    {OFFSET, 11, 0, {0, 0, 0.02f}}, {OFFSET, 12, 0, {0, 0, 0.02f}}, {OFFSET, 13, 0, {0, 0, 0.02f}}, {FLOOR, 1, 0, {0.05f}}, {FLOOR, 2, 0, {0.05f}}, {FLOOR, 3, 0, {0.05f}}, {FLOOR, 4, 0, {0.05f}}, {FLOOR, 5, 0, {0.05f}},
    {PLANE, 9, 0, {0.7809f, 0, -0.6247f, -0.0078f}}, {HANGS, 1}, {HANGS, 2}, {HANGS, 3}, {HANGS, 4}, {HANGS, 5}, {PLANE, 9, 0, {-0.7809f, 0, -0.6247f, -0.0078f}}, {HANGS, 1}, {HANGS, 2}, {HANGS, 3}, {HANGS, 4},
    {HANGS, 5}, {PLANE, 9, 0, {0, 0.2425f, -0.9701f, 0.1261f}}, {HANGS, 1}, {HANGS, 2}, {PLANE, 9, 0, {0, 0.0499f, -0.9988f, 0.0799f}}, {HANGS, 3}, {HANGS, 4}, {HANGS, 5}, {ROUND, 4, 0, {0.11f, 0, 0}},
    {HANGS, 15}, {HANGS, 16}, {HANGS, 17}, {HANGS, 18}, {ROUND, 5, 0, {0.11f, 0, 0}}, {HANGS, 21}, {HANGS, 22}, {HANGS, 23}, {HANGS, 24}, {ROUND, 3, 0, {0.1f, 1, 1}}, {HANGS, 9}, {HANGS, 10}, {HANGS, 11},
    {HANGS, 12}, {HANGS, 13}, {ROUND, 3, 0, {0.06f, 1, 1}}, {HANGS, 28}, {HANGS, 29}, {HANGS, 30}, {0}};
static const Step kenshi_1[] = {
    {DEPTH, 1, 0, {-0.05f}}, {DEPTH, 2, 0, {0.05f}}, {FLOOR, 1, 0, {0.03f}}, {OFFSET, 1, 0, {0, 0, -0.02f}}, {FLOOR, 7, 0, {0.03f}}, {OFFSET, 7, 0, {0, 0, -0.02f}}, {FLOOR, 8, 0, {0.03f}}, {OFFSET, 8, 0, {0, 0, -0.02f}},
    {FLOOR, 9, 0, {0.03f}}, {OFFSET, 9, 0, {0, 0, -0.02f}}, {FLOOR, 10, 0, {0.03f}}, {POINT, 10, 0, {-0.03f, 0, 0}}, {POINT, 10, 0, {0.03f, 0, 0}}, {OFFSET, 10, 0, {0, 0, -0.02f}}, {FLOOR, 11, 0, {0.03f}},
    {POINT, 11, 0, {-0.03f, 0, 0}}, {POINT, 11, 0, {0.03f, 0, 0}}, {OFFSET, 11, 0, {0, 0, -0.02f}}, {FLOOR, 2, 0, {0.03f}}, {OFFSET, 2, 0, {0, 0, -0.02f}}, {FLOOR, 3, 0, {0.03f}}, {OFFSET, 3, 0, {0, 0, -0.02f}},
    {FLOOR, 4, 0, {0.03f}}, {POINT, 4, 0, {-0.03f, 0, 0}}, {POINT, 4, 0, {0.03f, 0, 0}}, {OFFSET, 4, 0, {0, 0, -0.02f}}, {FLOOR, 5, 0, {0.03f}}, {POINT, 5, 0, {-0.03f, 0, 0}}, {POINT, 5, 0, {0.03f, 0, 0}},
    {OFFSET, 5, 0, {0, 0, -0.02f}}, {FLOOR, 6, 0, {0.03f}}, {POINT, 6, 0, {-0.03f, 0, 0}}, {POINT, 6, 0, {0.03f, 0, 0}}, {OFFSET, 6, 0, {0, 0, -0.02f}}, {PLANE, 9, 0, {0, 0, -1, 0.05f}}, {HANGS, 4}, {HANGS, 5},
    {HANGS, 6}, {HANGS, 10}, {HANGS, 11}, {PLANE, 9, 0, {0, 0.7433f, -0.669f, 0.1598f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 8}, {HANGS, 9}, {ROUND, 9, 0, {0.16f, 1, 1}}, {HANGS, 4}, {HANGS, 10}, {HANGS, 6},
    {ROUND, 9, 0, {0.18f, 1, 1}}, {HANGS, 5}, {HANGS, 11}, {0}};
static const Step kenshi_2[] = {
    {DEPTH, 1, 0, {-0.05f}}, {DEPTH, 2, 0, {-0.05f}}, {DEPTH, 3, 0, {-0.05f}}, {DEPTH, 4, 0, {-0.05f}}, {DEPTH, 5, 0, {-0.05f}}, {FLOOR, 23, 0, {0.05f}}, {FLOOR, 27, 0, {0.05f}}, {FLOOR, 17, 0, {0.08f}},
    {FLOOR, 24, 0, {0.05f}}, {FLOOR, 25, 0, {0.05f}}, {FLOOR, 26, 0, {0.05f}}, {OFFSET, 26, 0, {0, 0, 0.02f}}, {FLOOR, 19, 0, {0.05f}}, {FLOOR, 20, 0, {0.05f}}, {FLOOR, 21, 0, {0.05f}}, {OFFSET, 21, 0, {0, 0, 0.02f}},
    {FLOOR, 22, 0, {0.05f}}, {OFFSET, 22, 0, {0, 0, 0.02f}}, {FLOOR, 9, 0, {0.05f}}, {FLOOR, 10, 0, {0.05f}}, {OFFSET, 10, 0, {0, -0.02f, 0}}, {FLOOR, 11, 0, {0.05f}}, {OFFSET, 11, 0, {0, -0.02f, 0}},
    {FLOOR, 12, 0, {0.05f}}, {OFFSET, 12, 0, {0, -0.02f, 0}}, {FLOOR, 13, 0, {0.05f}}, {FLOOR, 14, 0, {0.05f}}, {OFFSET, 14, 0, {0, -0.02f, 0}}, {FLOOR, 15, 0, {0.05f}}, {OFFSET, 15, 0, {0, -0.02f, 0}},
    {FLOOR, 1, 0, {0.05f}}, {FLOOR, 8, 0, {0.05f}}, {OFFSET, 8, 0, {0, 0.02f, -0.02f}}, {FLOOR, 5, 0, {0.05f}}, {OFFSET, 5, 0, {0, 0, -0.02f}}, {FLOOR, 6, 0, {0.05f}}, {OFFSET, 6, 0, {0, 0, -0.02f}}, {FLOOR, 2, 0, {0.05f}},
    {OFFSET, 2, 0, {0, 0, 0.02f}}, {FLOOR, 3, 0, {0.05f}}, {OFFSET, 3, 0, {0, 0, 0.02f}}, {PLANE, 9, 0, {-0.9759f, -0.1952f, 0.0976f, 0.1561f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 5}, {HANGS, 6},
    {ROUND, 19, 0, {0.11f, 0.5f, 0.5f}}, {HANGS, 2}, {HANGS, 3}, {HANGS, 5}, {HANGS, 6}, {ROUND, 17, 0, {0.12f, 0, 0}}, {HANGS, 8}, {ROUND, 18, 0, {0.1f, 1.5f, 1.5f}}, {HANGS, 10}, {HANGS, 11}, {HANGS, 12},
    {HANGS, 14}, {HANGS, 15}, {PLANE, 0, 0, {0, 0.1772f, 0.9842f, 0.1181f}}, {HANGS, 19}, {HANGS, 20}, {HANGS, 24}, {HANGS, 25}, {ROUND, 5, 0, {0.13f, 0, 0}}, {HANGS, 20}, {HANGS, 21}, {HANGS, 22}, {HANGS, 25},
    {HANGS, 26}, {ROUND, 4, 0, {0.13f, 0, 0}}, {HANGS, 20}, {HANGS, 21}, {HANGS, 22}, {HANGS, 25}, {HANGS, 26}, {PLANE, 2, 0, {-1, 0, 0, 0.16f}}, {HANGS, 17}, {BETWEEN, 12, 15, {0.02f, 1}},
    {PLANE, 0, 0, {0, -0.6247f, -0.7809f, 0.1171f}}, {HANGS, 28}, {HANGS, 29}, {HANGS, 30}, {0}};
static const Step boraicho_1[] = {
    {DEPTH, 1, 0, {0.05f}}, {DEPTH, 2, 0, {-0.09f}}, {DEPTH, 3, 0, {0.05f}}, {DEPTH, 4, 0, {-0.15f}}, {DEPTH, 7, 0, {-0.1f}}, {POINT, 20, 0, {-0.04f, 0, -0.01f}}, {OFFSET, 20, 0, {0.005f, 0.012f, 0.035f}},
    {OFFSET, 18, 0, {-0.015f, 0.012f, 0.025f}}, {POINT, 16, 0, {0.04f, 0, 0.02f}}, {OFFSET, 16, 0, {-0.03f, 0.012f, 0.005f}}, {OFFSET, 14, 0, {-0.01f, 0.012f, -0.02f}}, {OFFSET, 12, 0, {0.01f, 0.012f, -0.02f}},
    {POINT, 10, 0, {-0.04f, 0, 0.02f}}, {OFFSET, 10, 0, {0.03f, 0.012f, 0.005f}}, {OFFSET, 8, 0, {0.015f, 0.012f, 0.025f}}, {POINT, 6, 0, {0.04f, 0, -0.01f}}, {OFFSET, 6, 0, {0.005f, 0.012f, 0.035f}},
    {OFFSET, 33, 0, {0, 0, -0.03f}}, {OFFSET, 34, 0, {0, 0, -0.03f}}, {OFFSET, 35, 0, {0, 0, -0.03f}}, {WITHIN, 7, 0, {0.09f, 0, -0.19f}}, {HANGS, 1}, {WITHIN, 8, 0, {0.09f, 0, -0.19f}}, {HANGS, 3},
    {WITHIN, 7, 0, {0.11f, 0, -0.31f}}, {HANGS, 2}, {WITHIN, 8, 0, {0.11f, 0, -0.31f}}, {HANGS, 4}, {BETWEEN, 6, 8, {0.1f, 0.08f}}, {BETWEEN, 8, 10, {0.1f, 0.08f}}, {BETWEEN, 10, 12, {0.2f, 0.03f}},
    {BETWEEN, 20, 18, {0.1f, 0.08f}}, {BETWEEN, 18, 16, {0.1f, 0.08f}}, {BETWEEN, 16, 14, {0.2f, 0.03f}}, {BETWEEN, 12, 14, {0, 0.03f}}, {ROUND_ABS, 16, 0, {0.15f, 0.2f, 0.2f}}, {HANGS, 33}, {HANGS, 34}, {HANGS, 35},
    {ROUND_ABS, 9, 0, {0.22f, -0.1f, -0.1f}}, {HANGS, 34}, {HANGS, 35}, {ROUND_ABS, 3, 0, {0.2f, 1, 1}}, {HANGS, 6}, {HANGS, 8}, {HANGS, 10}, {HANGS, 12}, {HANGS, 14}, {HANGS, 16}, {HANGS, 18}, {HANGS, 20},
    {ROUND_ABS, 4, 0, {0.18f, 1, -0.13f}}, {HANGS, 6}, {HANGS, 8}, {HANGS, 10}, {HANGS, 12}, {ROUND_ABS, 5, 0, {0.18f, 1, -0.13f}}, {HANGS, 20}, {HANGS, 18}, {HANGS, 16}, {HANGS, 14}, {0}};
static const Step boraicho_2[] = {
    {DEPTH, 1, 0, {-0.09f}}, {DEPTH, 3, 0, {-0.15f}}, {OFFSET, 5, 0, {-0.02f, 0, 0.03f}}, {OFFSET, 6, 0, {-0.02f, 0, 0.03f}}, {OFFSET, 2, 0, {0.02f, 0, 0.03f}}, {OFFSET, 3, 0, {0.02f, 0, 0}},
    {OFFSET, 9, 0, {0, 0, -0.03f}}, {OFFSET, 10, 0, {0, 0, -0.03f}}, {OFFSET, 11, 0, {0, 0, -0.03f}}, {ROUND_ABS, 16, 0, {0.15f, 0.2f, 0.2f}}, {HANGS, 9}, {HANGS, 10}, {HANGS, 11},
    {ROUND_ABS, 9, 0, {0.22f, -0.1f, -0.1f}}, {HANGS, 10}, {HANGS, 11}, {ROUND_ABS, 3, 0, {0.27f, 0.3f, 0.3f}}, {HANGS, 5}, {HANGS, 6}, {ROUND, 5, 0, {0.27f, 1, -0.22f}}, {HANGS, 5}, {HANGS, 6}, {0}};

/* ---- which there are ---- */

enum { RAIDEN = 23, SCORPION = 0, SUBZERO = 3, LIMEI = 9, KENSHI = 12, BORAICHO = 10, MONSTER = 28, PICTURES = OUTFIT_NUMBERS + 24 };
/* face: which of the ten bones of the face it has */
/* The Monster is Deception's own, from freak.ssf and the start of freak.mko: a fighter by himself there, who fights just as Scorpion does. */
static const Step monster[] = {
    {DEPTH, 141, 0, {-0.05f}}, {SPAN, 0, 0, {0.09f, 0.09f, 0.11f, 0.11f}}, {HANGS, 1}, {POINT, 2, 0, {0.1f, 0, 0}}, {POINT, 2, 0, {-0.1f, 0, 0}}, {OFFSET, 2, 0, {0, 0, 0.2f}},
    {POINT, 3, 0, {0.12f, 0, 0}}, {POINT, 3, 0, {-0.12f, 0, 0}}, {OFFSET, 3, 0, {0, 0, 0.2f}}, {ROUND, 1, 0, {0.1f, 0.2f, 0.2f}}, {HANGS, 2}, {HANGS, 3}, {ROUND, 2, 0, {0.1f, 0.2f, 0.2f}}, {HANGS, 2}, {HANGS, 3},
    {ROUND, 4, 0, {0.1f, 0, 0}}, {HANGS, 3}, {ROUND, 5, 0, {0.1f, 0, 0}}, {HANGS, 3}, {0}};
static ClothInitEntry monster_cloth[3] = {{1, 0.7f, 0.03f, 0.3f, 0, 0.3f}, {2, 0.56f, 0.045f, 0.6f, 0.01f, 0.3f}, {3, 0.56f, 0.045f, 0.6f, 0.02f, 0.3f}};

static const struct { int fighter, face; const Step* steps; const char* picture; } deadly[13] = {
    {RAIDEN, 0x3FF, raiden_1, "RAIDEN_1"}, {RAIDEN, 0x3FF, raiden_2, "RAIDEN_2"}, {SCORPION, 0x3E1, scorpion, "SCORPION_1"}, {SCORPION, 0xC1, scorpion, "SCORPION_2"},
    {SUBZERO, 0x3FF, subzero, "SUBZERO_1"}, {SUBZERO, 0x3E0, subzero, "SUBZERO_2"}, {LIMEI, 0xFF, limei_1, "LIMEI_1"}, {LIMEI, 0xFF, limei_2, "LIMEI_2"},
    {KENSHI, 0x7F, kenshi_1, "KENSHI_1"}, {KENSHI, 0x3FF, kenshi_2, "KENSHI_2"}, {BORAICHO, 0xFF, boraicho_1, "BORAICHO_1"}, {BORAICHO, 0xFF, boraicho_2, "BORAICHO_2"}, {SCORPION, 0, monster, "MONSTER"}};

static int there(int monster) {      /* the files; Deadly Alliance's are made from its disc, which not everyone has */
    static int found[2];                /* 1: yes, 2: no */
    if (found[monster] == 0) found[monster] = disc_file(monster ? "freak.ssf" : "outfits.ssf") ? 1 : 2;
    return found[monster] == 1;
}
static int number(int fighter, int look) {      /* in the list above, or -1 */
    if (look == LOOK_MONSTER) return fighter == SCORPION && there(1) ? 12 : -1;
    if (look != LOOK_DEADLY_1 && look != LOOK_DEADLY_2 || !there(0)) return -1;
    for (int i = 0; i < 12; i += 2) if (deadly[i].fighter == fighter) return i + look - LOOK_DEADLY_1;
    return -1;
}
static int number_of(const PlyrInfo* p) { return number(p->player_index, outfit_look(p)); }
/* In his own two outfits of this game Raiden is dark: his lightning is red. */
int outfit_dark_raiden(int player) { const PlyrInfo* p = &g_game_info.players[player]; return p->player_index == RAIDEN && outfit_look(p) <= LOOK_SECOND; }
enum { TOWER_SLOT = 0x7E0000, ON_TOWER = 9 };        /* as in ladder.c */
static PlyrInfo on_tower[ON_TOWER];
PlyrInfo* outfit_on_tower(int place) { return &on_tower[place]; }
static int tower_place(const PlyrInfo* p) { return p >= on_tower && p < on_tower + ON_TOWER ? (int)(p - on_tower) : -1; }
static int slot_of(const PlyrInfo* p) { return tower_place(p) >= 0 ? TOWER_SLOT + tower_place(p) : p->plyr_num == 0 ? 0x3000A : 0x4000A; }
static PlyrInfo* who(int slot) { return slot >= TOWER_SLOT && slot < TOWER_SLOT + ON_TOWER ? &on_tower[slot - TOWER_SLOT] : slot == 0x3000A ? &g_game_info.plyr0 : slot == 0x4000A ? &g_game_info.plyr1 : 0; }

int outfit_look(const PlyrInfo* p) { return p->flags_14_bits.outfit ? LOOK_DEADLY_1 - 1 + p->flags_14_bits.outfit : p->flags_14_bits.alternate_costume; }
void outfit_put_on(PlyrInfo* p, int look) {
    p->flags_14_bits.alternate_costume = look == LOOK_SECOND;
    p->flags_14_bits.outfit = look >= LOOK_DEADLY_1 ? look - LOOK_DEADLY_1 + 1 : 0;
}
int outfit_open(int fighter, int look) {
    extern int is_char_locked(int character, int alternate);
    if (look <= LOOK_SECOND) return !is_char_locked(fighter, look);
    return number(fighter, look) >= 0;
}
const char* outfit_name(int fighter, int look) {
    if (look <= LOOK_SECOND && number(fighter, LOOK_DEADLY_1) < 0 && number(fighter, LOOK_MONSTER) < 0) return look ? "OUTFIT 2" : "OUTFIT 1";
    static const char* names[] = {"DECEPTION 1", "DECEPTION 2", "DEADLY ALLIANCE 1", "DEADLY ALLIANCE 2", "MONSTER"};
    return names[look];
}

/* ---- loading ---- */

/* The outfit goes in the fighter's slot after his own pictures, where whatever is looked for by its name is found first. -1: none belongs there. */
int outfit_section(int slot) {
    const PlyrInfo* p = who(slot);
    int n = p ? number_of(p) : -1;
    return n < 0 ? -1 : 2 * n + p->flags_14_bits.alternate_palette;
}

/* What the game knows about the fighter, with what is different in the outfit. */
FighterRuntimeData* outfit_data(FighterRuntimeData* d, const PlyrInfo* p) {
    static int tags[13][60];
    static const struct { const char *face, *other; } faces[13] = {{"rd_bruise", "rd_bruise"}, {"rd_bruise", "rd_bruise"}, {"sc_face", "sc_face"}, {"alt_face", "alt_face"}, {"SZ_HEAD", "SZ_HEAD"},
        {"altSZ_face", "altSZ_face"}, {"lm_face", "APLM_face"}, {"lmface_256", "APALTLM_face"}, {"HI-FACE", "HI-FACE"}, {"blindALT_face", "blindALT_face"}, {"BRC_head", "APBRC_head"}, {"AltBRC_head", "APAltBRC_head"}, {"altsc_head", "altsc_head"}};
    int n = d ? number_of(p) : -1, *t;
    if (n < 0) return d;
    t = tags[n];
    for (int i = 0; i <= 0x2D; i++) *t++ = 0x1000 + i;
    *t++ = 0x1036; *t++ = 0x1037;
    for (int i = 0; i < 10; i++) *t++ = deadly[n].face >> i & 1 ? i + 1 : -1;
    *t++ = 0x2001; *t = 0;
    d->primary_bone_tags = tags[n];
    d->primary_face_texture = faces[n].face; d->palette_face_texture = faces[n].other;
    return d;
}

static RpAtomic* first_atomic(RpAtomic* atomic, void* out) { if (*(RpAtomic**)out == 0) *(RpAtomic**)out = atomic; return atomic; }
static RwFrame* find_skeleton(RwFrame* frame, void* found) {
    RpHAnimHierarchy** out = found;
    if (*out == 0) *out = RpHAnimFrameGetHierarchy(frame);
    if (*out == 0) RwFrameForAllChildren(frame, find_skeleton, found);
    return *out ? 0 : frame;
}
static int wound(const RpMaterial* m) {
    int id = MK_MATERIAL_PLUGIN(m)->flags & 0xFFF;
    for (int i = 0; limb_meat_chunk_list[i] > -1; i++) if (limb_meat_chunk_list[i] == id) return 1;
    return 0;
}
static void place(const RwMatrix* m, const float* v, float w, float out[3]) {
    out[0] = v[0] * m->right.x + v[1] * m->up.x + v[2] * m->at.x + w * m->pos.x;
    out[1] = v[0] * m->right.y + v[1] * m->up.y + v[2] * m->at.y + w * m->pos.y;
    out[2] = v[0] * m->right.z + v[1] * m->up.z + v[2] * m->at.z + w * m->pos.z;
}
static void place_back(const RwMatrix* m, const float* v, float w, float out[3]) {      /* these matrices only turn and move */
    float d[3] = {v[0] - w * m->pos.x, v[1] - w * m->pos.y, v[2] - w * m->pos.z};
    out[0] = d[0] * m->right.x + d[1] * m->right.y + d[2] * m->right.z;
    out[1] = d[0] * m->up.x + d[1] * m->up.y + d[2] * m->up.z;
    out[2] = d[0] * m->at.x + d[1] * m->at.y + d[2] * m->at.z;
}

/* In Deadly Alliance nobody loses a limb, so its outfits have nothing to show where one was. Those pieces come from the fighter's own first outfit, moved with the bones they are on. */
void outfit_wounds(RpClump* clump, RpClump* own) {
    RpAtomic *a = 0, *from = 0;
    RpHAnimHierarchy *bones = 0, *old = 0;
    RpClumpForAllAtomics(clump, first_atomic, &a); RpClumpForAllAtomics(own, first_atomic, &from);
    find_skeleton(clump->object.parent, &bones); find_skeleton(own->object.parent, &old);
    if (a == 0 || from == 0 || bones == 0 || old == 0) return;
    RpGeometry *g = a->geometry, *h = from->geometry;
    const RpSkin *to_skin = RpSkinGeometryGetSkin(g), *skin = RpSkinGeometryGetSkin(h);
    NativeMesh *mesh = native_mesh(g), *source = native_mesh(h);
    int map[256], more = 0, count = g->matList.numMaterials;
    unsigned int triangles = 0;
    for (int i = 0; i < old->numNodes && i < 256; i++) {
        map[i] = 0;
        for (int k = bones->numNodes - 1, same = 0; k >= 0; k--) {        /* each part that comes off has copies of its bones */
            int differs = old->pNodeInfo[i].nodeID ^ bones->pNodeInfo[k].nodeID;
            if ((differs & 0x7FFF) == 0 && (!same || (differs & 0xF0000) == 0)) { map[i] = k; same = (differs & 0xF0000) == 0; }
        }
    }
    for (int i = 0; i < count; i++) if (wound(g->matList.materials[i])) return;     /* the Monster has his own */
    for (int s = 0; s < source->sub_count; s++) if (wound(h->matList.materials[source->subs[s].material])) { more++; triangles += source->subs[s].index_count; }
    if (more == 0) return;
    RpMaterial** list = rwEngineRecord()->unk134.unk00.unk00((count + more) * sizeof *list, 0x3050d);
    memcpy(list, g->matList.materials, count * sizeof *list);
    rwEngineRecord()->unk134.unk00.unk04(g->matList.materials);
    g->matList.materials = list; g->matList.space = count + more;
    mesh->subs = realloc(mesh->subs, (mesh->sub_count + more) * sizeof *mesh->subs);
    mesh->indices = realloc(mesh->indices, (mesh->index_count + triangles) * sizeof *mesh->indices);
    mesh->vertices = realloc(mesh->vertices, (mesh->vertex_count + triangles) * sizeof *mesh->vertices);
    for (int s = 0; s < source->sub_count; s++) {
        const NativeSubMesh* piece = &source->subs[s];
        RpMaterial* m = h->matList.materials[piece->material];
        if (!wound(m)) continue;
        m->refCount++; list[count] = m;
        mesh->subs[mesh->sub_count++] = (NativeSubMesh){mesh->index_count, piece->index_count, count++};
        for (unsigned int i = 0; i < piece->index_count; i++) {
            const NativeVertex* v = &source->vertices[source->indices[piece->first_index + i]];
            NativeVertex w = *v;
            memset(w.pos, 0, sizeof w.pos); memset(w.normal, 0, sizeof w.normal);
            for (int k = 0; k < 3; k++) {
                float near[3], there[3];
                w.bone[k] = map[v->bone[k]];
                if (v->weight[k] == 0) continue;
                const RwMatrix *was = &skin->skinToBoneMatrices[v->bone[k]], *is = &to_skin->skinToBoneMatrices[w.bone[k]];
                place(was, v->pos, 1, near); place_back(is, near, 1, there); for (int c = 0; c < 3; c++) w.pos[c] += there[c] * v->weight[k];
                place(was, v->normal, 0, near); place_back(is, near, 0, there); for (int c = 0; c < 3; c++) w.normal[c] += there[c] * v->weight[k];
            }
            mesh->indices[mesh->index_count++] = mesh->vertex_count;
            mesh->vertices[mesh->vertex_count++] = w;
        }
    }
    g->matList.numMaterials = count;
}

/* ---- dressing ---- */

static int dressing;
/* Whether the fighter whose turn it is has other cloth than the game's scripts set up. */
int outfit_other_cloth(void) {
    return !dressing && plyr_obj && plyr_pdata && plyr_pdata->plyr_info && plyr_obj == plyr_pdata->plyr_info->mirror_a && number_of(plyr_pdata->plyr_info) >= 0;
}

static void near(int piece, float bias) {
    RpAtomic* a = 0;
    RpClumpForAllAtomics(plyr_obj->clumps[0], first_atomic, &a);
    if (a && piece < a->geometry->matList.numMaterials) material_set_zbias(a->geometry->matList.materials[piece], bias);
}
static void start_lightning(int slot, int bareheaded), start_fire(int side, int slot), start_mist(int side, int slot);

/* The head's own movements in place of the fighter's: the burning skull's jaw hangs open with those. */
void outfit_faces(PlyrPdata* p) {
    int slot = p->plyr_info->plyr_num == 0 ? 0x3000A : 0x4000A, n = outfit_section(slot), size = 0;
    char name[16];
    if (n < 0 || n >= 24) return;
    for (int i = 0; i < 6; i++) {
        snprintf(name, sizeof name, "FACE_ANI_%d", i);
        AnimScript* a = load_named_binary_block(slot, name, &size);
        if (a == 0) return;
        if (p->face_animations[i]) a->palette_index = p->face_animations[i]->palette_index;
        p->face_animations[i] = a;
    }
}

/* After the fighter's own script has started him. */
void outfit_dress(void) {
    PlyrInfo* p = plyr_pdata->plyr_info;
    if (p && tower_place(p) < 0 && outfit_dark_raiden(p->plyr_num) && there(0)) {
        int slot = outfit_lightning_slot(p->plyr_num);
        if (slot >= 0) start_lightning(slot, p->flags_14_bits.alternate_costume);
    }
    if (!outfit_other_cloth()) return;
    int slot = slot_of(p), side = tower_place(p) >= 0 ? 2 : p->plyr_num, n = outfit_section(slot) / 2, size = 0, round = 0;
    dressing = 1;
    ClothInitEntry* table;
    if (n == 12) mks_cloth_bones_init_by_tbl(monster_cloth, 3);
    else if ((table = load_named_binary_block(slot, "CLOTH", &size))) mks_cloth_bones_init_by_tbl(table, size / 40);
    const int* depth = load_named_binary_block(slot, "DEPTH", &size);
    for (const Step* s = deadly[n].steps; s->what; s++) {
        const float* v = s->v;
        if (s->what == FLOOR || s->what == POINT || s->what == OFFSET || s->what == TOWARDS || s->what == BETWEEN || s->what == HANGS) mks_cb1_eq_cloth_bone(s->a);
        if (s->what == TOWARDS || s->what == BETWEEN) mks_cb2_eq_cloth_bone(s->b);
        switch (s->what) {
        case DEPTH: if (n == 12) mks_mat_id_set_zbias(s->a, v[0]); else for (int i = 0; depth && i < size / 8; i++) if (depth[2 * i + 1] == s->a) near(depth[2 * i], v[0]); break;
        case FLOOR: mks_cb1_set_ground_y(v[0]); break;
        case POINT: mks_cb1_add_coll_pt(v[0], v[1], v[2]); break;
        case OFFSET: mks_cb1_set_coll_offset(v[0], v[1], v[2]); break;
        case TOWARDS: mks_set_cb1_target_bone_cb2(); break;
        case BETWEEN: mks_insert_cloth_force_bones(v[0], v[1]); break;
        case SPAN: round = 0; mks_ccp1_eq_insert_cloth_coll_plane_4_pts_ave(4, v[0], 5, v[1], 1, v[2], 2, v[3]); break;
        case PLANE: round = 0; mks_ccp1_eq_insert_cloth_coll_plane(s->a, v[3], v[0], v[1], v[2]); break;
        case ROUND: case ROUND_ABS: case WITHIN:
            round = 1; mks_cc1_eq_insert_cloth_coll(s->a, v[0]); mks_cc1_expand_cyl(v[1], v[2]);
            if (s->what == ROUND_ABS) mks_cc1_set_coll_fnc_eq_cloth_coll_point_cyl_abs();
            if (s->what == WITHIN) mks_cc1_set_coll_fnc_eq_cloth_coll_point_cyl_inside();
            break;
        case HANGS: if (round) mks_cc1_insert_cb1(); else mks_ccp1_insert_cb1(); break;
        }
    }
    dressing = 0;
    if (deadly[n].fighter == RAIDEN) start_lightning(slot, 0);
    if (deadly[n].fighter == SUBZERO) start_mist(side, slot);
    if (n == 3) start_fire(side, slot);
}

/* ---- Raiden's lightning: a second skin that moves with him, whose pieces flicker each in its own time ---- */

enum { PIECES = 8 };
typedef struct Lightning {
    MkHdr hdr;
    MkObj *skin, *body; unsigned int skin_life, body_life;
    void* bank;
    unsigned int first;                             /* the picture its flip book starts with */
    int slot, frames, pieces, crackle;
    struct { float frame, step, wait; } at[PIECES];
} Lightning;

/* apart from the game's own chance, which others count on */
static unsigned int dice = 1;
static float part(float most) { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / 16777216.0f * most; }
static int lost_a_limb(const MkObj* body, int first, int last) {      /* numbered as the game does: the head, then hand, forearm and arm of either side... */
    MkSobj* shape = (MkSobj*)first_mkhdr((MkPtr**)&body->sobj_list);
    const LimbSet* limbs = shape ? (LimbSet*)shape->matrices : 0;
    return limbs && limbs->moved_bones >> first & ((1u << (last - first + 1)) - 1);
}

/* arena.c asks for its bones when it draws: they are the wearer's. */
static struct { MkObj *skin, *body; unsigned int life; } worn[4];
MkObj* outfit_lightning_on(const MkObj* skin) {
    for (int i = 0; i < 4; i++) if (worn[i].skin == skin && worn[i].life == skin->hdr.instance) return worn[i].body;
    return 0;
}

static float p_lightning(void) {
    Lightning* l = (Lightning*)apdata;
    MkObj *skin = MK_HDR_LIVE(l->skin, l->skin_life), *body = MK_HDR_LIVE(l->body, l->body_life);
    if (skin == 0 || body == 0) return -1.0f;
    skin->flags.hidden = body->flags.hidden || lost_a_limb(body, 0, 14);
    if (--l->crackle <= 0 && !skin->flags.hidden) {
        extern void sound_of_setting(int which, float share);
        extern unsigned int mslBankPlayVolPanPitch(void* bank, int id, int track, int priority, float volume, float pan, float pitch, unsigned int flags);
        l->crackle = 0x32 + (int)part(0x4B);
        sound_of_setting(2, 1);
        if (l->bank) mslBankPlayVolPanPitch(l->bank, (int)part(4), -1, 0x40, game_settings.volume[2], 0, 1, 0);
    }
    RpAtomic* a = 0;
    RpClumpForAllAtomics(skin->clumps[0], first_atomic, &a);
    for (int i = 0; a && i < l->pieces && i < a->geometry->matList.numMaterials; i++) {
        float *f = &l->at[i].frame, *s = &l->at[i].step, *w = &l->at[i].wait;
        if (*s == 0) {
            if ((*w -= game_speed) <= 0) {
                *w = part(30);
                if (*w > 15) { *f = l->frames - 1; *s = -(0.25f + part(0.25f)); } else { *f = 0; *s = 0.25f + part(0.25f); }
            }
        } else {
            *f += *s * game_speed;
            if (*f >= l->frames || *f < 0) *f = *s = 0;
        }
        RwTexture* now = load_tga(l->slot, l->first + (int)*f);
        if (now) RpMaterialSetTexture(a->geometry->matList.materials[i], now);
    }
    return 1.0f;
}

static void start_lightning(int slot, int bareheaded) {
    static const int bones[] = {0x1000, 0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1006, 0x1007, 0x1008, 0x1009, -1, -1, 0x100C, 0x100D, 0x100E, 0x100F, 0x1010, 0x1011, 0x1012, 0x1013, 0x1014, 0x1015, 0x1016,
        0x1017, 0x1018, 0x1019, 0};
    static struct { void (*callback)(void*); int status; void* result; } response;
    extern void mslBankLoadAsync(void* system, unsigned int flags, char* file, void* r);
    const int* book = load_named_binary_block(slot, "ENERGY_BOOK", 0);
    char name[24];
    Lightning* l = 0;
    if (book == 0) return;
    MkObj* skin = load_named_model_from_slot(slot, "ENERGY", 0x500D, 0);
    if (skin == 0 || !build_bones_tbl(skin, bones)) return;
    skin->light_flags = 0x10;
    obj_create_sobjs(skin);
    MkSobj* sobj = (MkSobj*)first_mkhdr(&skin->sobj_list);
    if (sobj) sobj->render_flags = 0x20002;     /* added to the picture */
    insert_fgnd_mkobj(skin);
    mk_insert(&skin->hdr, &plyr_obj->child_list);
    if (_create_mkproc_generic_nostack(0x5025, 0x24, p_lightning, sizeof *l, &l) == 0) return;
    memset(&l->hdr + 1, 0, sizeof *l - sizeof l->hdr);
    snprintf(name, sizeof name, "TEXTURE_%d", book[1]);
    static int next;
    next = (next + 1) & 3; worn[next].skin = skin; worn[next].life = skin->hdr.instance; worn[next].body = plyr_obj;
    l->skin = skin; l->skin_life = skin->hdr.instance; l->body = plyr_obj; l->body_life = plyr_obj->hdr.instance; l->slot = slot; l->frames = book[0]; l->crackle = 50;
    l->first = get_artid_of_named_item_in_slot(slot, name, 0);
    RpAtomic* a = 0;
    RpClumpForAllAtomics(skin->clumps[0], first_atomic, &a);
    l->pieces = a ? a->geometry->matList.numMaterials : 0; if (l->pieces > PIECES) l->pieces = PIECES;
    for (int i = 0; i < l->pieces; i++) l->at[i].wait = part(30);
    if (bareheaded && a) hide_material(a->geometry->matList.materials[0]);        /* the piece about the hat */
    response.callback = 0;
    mslBankLoadAsync(0, 0, "lightning.msb", &response); l->bank = response.status ? 0 : response.result;
}

/* ---- the fire on Scorpion's skull and the mist off Sub-Zero's arms ---- */

enum { MOTES = 220 };
typedef struct Mote { Vec at, by; float age, size, alpha, height; int fading; } Mote;
static struct { int count; Mote all[MOTES]; } fire[3], mist[3];         /* the third for the tower, where nobody is twice */
static const struct FxPfxDefinition fire_look = {4, 0x232, 3, {0, 0, 0}, 0.5f, 255, 255, 255, 255, 5, MOTES}, mist_look = {4, 0x32, 3, {0, 0, 0}, 0.1f, 200, 200, 200, 255, 10, MOTES};

static void show(const Mote* m, int count) {
    PfxVm* vm = &apfx->vm;
    Vec *at = pfx_get_field(vm, -2, 0x100), *by = pfx_get_field(vm, -2, 0x300);
    PfxColor* color = pfx_get_field(vm, -2, 0x101);
    float *size = pfx_get_field(vm, -2, 0x102), *age = pfx_get_field(vm, -2, 0x301);
    int field = vm->transforms[0].particle_field_stride, vector = vm->particles.stride;
    for (int i = 0; i < count; i++, m++) {
        *at = m->at; *by = m->by; *size = m->size; *age = m->age;
        color->r = color->g = color->b = 255; color->a = (unsigned char)m->alpha;
        at = PFX_FIELD_AT(at, field); color = PFX_FIELD_AT(color, field); size = PFX_FIELD_AT(size, field); by = PFX_FIELD_AT(by, vector); age = PFX_FIELD_AT(age, vector);
    }
    vm->particles.cursor = count;
}
static PlyrPdata* wearer(MkObj** body) {
    static PlyrPdata nobody;
    *body = (MkObj*)MK_LIVE((MkHdr*)apfx->tracked_object, apfx->tracked_object_instance);
    if (apfx->effect_state == 2) return *body ? &nobody : 0;
    PlyrInfo* p = &g_game_info.players[apfx->effect_state];
    return *body && *body == p->mirror_a ? p->pdata : 0;
}

static float p_fire(void) {
    MkObj* body;
    PlyrPdata* p = wearer(&body);
    int side = apfx->effect_state, n = 0;
    Mote* all = fire[side].all;
    if (p == 0) return -1.0f;
    for (int i = 0; i < fire[side].count; i++) {
        Mote m = all[i];
        if (m.fading) m.alpha -= 20 * game_speed;
        if (m.age > 120 || m.fading && m.alpha < 30) continue;
        if (!m.fading) { m.alpha += 5 * game_speed; if (m.alpha >= 250) { m.alpha = 250; m.fading = 1; } }
        m.age += game_speed;
        m.height += m.by.y * game_speed;
        if (m.height > 0.2f) {
            if (m.size > 0.05f) m.size = fmaxf(0.05f, m.size - 0.01f * game_speed);
            m.at.x += m.by.x * game_speed; m.at.z += m.by.z * game_speed;
        }
        m.at.y += m.by.y * game_speed;
        all[n++] = m;
    }
    if (!body->flags.hidden && !lost_a_limb(body, 0, 0)) {
        Vec head;
        get_bone_world_pos(body, 0x10, &head);
        for (int i = 0; i < 5 && n < MOTES; i++) {
            Mote* m = &all[n++];
            memset(m, 0, sizeof *m);
            m->height = part(0.2f);
            m->at.x = head.x + part(0.2f) - 0.1f; m->at.y = head.y + m->height; m->at.z = head.z + part(0.2f) - 0.1f;
            float x = head.x - m->at.x, y = head.y - m->at.y, z = head.z - m->at.z, far = sqrtf(x * x + y * y + z * z) + 1e-6f;
            m->by.x = x / far * 0.00053f; m->by.z = z / far * 0.00053f; m->by.y = 0.005f + part(0.005f);
            m->alpha = 95; m->size = 0.1125f;
        }
    }
    show(all, fire[side].count = n);
    return 1.0f;
}

static float p_mist(void) {
    MkObj* body;
    PlyrPdata* p = wearer(&body);
    int side = apfx->effect_state, n = 0;
    Mote* all = mist[side].all;
    if (p == 0) return -1.0f;
    for (int i = 0; i < mist[side].count; i++) {
        Mote m = all[i];
        if ((m.age += game_speed) >= 31) continue;
        m.at.x += m.by.x * game_speed; m.at.y += m.by.y * game_speed; m.at.z += m.by.z * game_speed;
        m.by.y -= 0.0002f * game_speed;
        m.size = 0.1f * (1 - m.age / 31);
        m.alpha = m.age < 5 ? 100 * m.age / 6 : 100 * (1 - (m.age - 5) / 26);
        all[n++] = m;
    }
    for (int arm = 0; arm < 2 && !body->flags.hidden; arm++) {
        const MkBone* bone = body->bones[0x14 + arm];
        if (bone == 0 || lost_a_limb(body, arm ? 4 : 1, arm ? 6 : 3)) continue;
        const RwMatrix* m = &bone->matrix;
        for (int i = 0; i < 5 && n < MOTES; i++) {
            float x = (arm ? -1 : 1) * (0.03f + part(0.3f)), turn = part(6.2831853f), y = 0.003f * cosf(turn), z = 0.003f * sinf(turn);
            Mote* k = &all[n++];
            memset(k, 0, sizeof *k);
            k->at.x = x * m->right.x + 0.01f * m->up.x + m->pos.x; k->at.y = x * m->right.y + 0.01f * m->up.y + m->pos.y; k->at.z = x * m->right.z + 0.01f * m->up.z + m->pos.z;
            k->by.x = y * m->up.x + z * m->at.x; k->by.y = y * m->up.y + z * m->at.y; k->by.z = y * m->up.z + z * m->at.z;
            k->size = 0.1f;
        }
    }
    show(all, mist[side].count = n);
    return 1.0f;
}

static MkPfx* start_motes(int side, int slot, MkProcEntryFn run, const struct FxPfxDefinition* look, const char* picture) {
    MkPfx* e = 0;
    unsigned int id = get_artid_of_named_item_in_slot(slot, picture, 0);
    if (id == 0) return 0;
    create_pfx(0xA00C, 0xA015, run, &e, look, picture);
    if (e == 0) return 0;
    set_pfx_texture(&e->vm, slot, id);
    e->depth_bias = -1000;
    e->effect_state = side; e->tracked_object = plyr_obj; e->tracked_object_instance = plyr_obj->hdr.instance;
    return e;
}
static void start_fire(int side, int slot) {
    MkPfx* e = start_motes(side, slot, p_fire, &fire_look, "HEAD_FIRE");
    fire[side].count = 0;
    if (e == 0) return;
    pfx_texture_animate(&e->vm, 0x40, 0x10, 0x10, 0x10, 2);
    e->vm.texture_anim.mode = 0;
}
static void start_mist(int side, int slot) { mist[side].count = 0; start_motes(side, slot, p_mist, &mist_look, "ARM_MIST"); }

/* ---- the character select ---- */

extern unsigned char* picture_file(const char* name, int* width, int* height);
extern void *picture_room(size_t size), picture_room_back(void* p);
extern int native_outfit_shown(int player);
extern void native_next_outfit(int player);
extern int menu_player, screen_width;
enum { SIDE = 376, ACROSS = 60, DOWN = 36, SOFT = 28 };    /* Deadly Alliance's pictures are 256 by 384 and more of the fighter; so they stand in a larger square */

static void paste(unsigned char* to, const RwTexture* t, int top) {
    const RwRaster* r = t ? t->raster : 0;
    if (r == 0 || r->unk04 == 0) return;
    int wide = r->unk0C;
    for (int y = 0; y < r->unk10 && y + top < SIDE; y++) for (int x = 0; x < wide; x++) {
        unsigned char* d = to + ((y + top) * SIDE + ACROSS + x) * 4;
        int edge = x < wide - 1 - x ? x : wide - 1 - x;         /* what glows goes on to the edge of these pictures, where that game's screen ended */
        memcpy(d, (unsigned char*)r->unk04 + (y * wide + x) * 4, 4);
        if (edge < SOFT) d[3] = (unsigned char)(d[3] * edge / SOFT);
    }
}
/* The Monster has no picture on the disc. tools/stage_pictures.py takes one before black and one before white, and what differs between them is what one sees through. */
static unsigned char* monster_picture(int* w, int* h) {
    int w2 = 0, h2 = 0;
    unsigned char *p = picture_file("outfit_monster.png", w, h), *white = picture_file("outfit_monster_white.png", &w2, &h2);
    if (p == 0 || white == 0 || *w != w2 || *h != h2) { picture_room_back(p); picture_room_back(white); return 0; }
    for (int i = 0; i < *w * *h * 4; i += 4) {
        int through = (white[i] + white[i + 1] + white[i + 2] - p[i] - p[i + 1] - p[i + 2]) / 3, a = 255 - (through < 0 ? 0 : through);
        for (int c = 0; c < 3 && a; c++) { int v = p[i + c] * 330 / a; p[i + c] = (unsigned char)(v > 255 ? 255 : v); }       /* and lighter, as the drawn ones are */
        p[i + 3] = (unsigned char)a;
    }
    picture_room_back(white);
    return p;
}
RwTexture* outfit_picture(int fighter, int look) {
    enum { SLOT = 0x170075 };
    static OUTLIVES unsigned char* pixels[13];
    static OUTLIVES int w[13], h[13];
    static RwTexture* made[sizeof pixels / sizeof *pixels];         /* once each: nothing lets go of a picture here, and one may change outfits for as long as one likes */
    int n = number(fighter, look);
    if (n < 0) return 0;
    if (made[n]) return made[n];
    if (pixels[n] == 0 && n == 12) pixels[n] = monster_picture(&w[n], &h[n]);
    else if (pixels[n] == 0) {
        char top[40];
        snprintf(top, sizeof top, "%s_TOP", deadly[n].picture);
        outfit_load_pictures(SLOT);
        pixels[n] = picture_room(SIDE * SIDE * 4); w[n] = h[n] = SIDE;
        paste(pixels[n], load_named_tga_from_slot(SLOT, top), DOWN);
        paste(pixels[n], load_named_tga_from_slot(SLOT, deadly[n].picture), DOWN + 128);
        unload_section_slot(SLOT);
    }
    if (pixels[n] == 0) return 0;
    RwRaster* r = RwRasterCreate(w[n], h[n], 32, 0x504 | 0x80);
    r->unk04 = pixels[n]; r->unk18 = w[n] * 4; r->unk28 = w[n]; r->unk2C = h[n];
    RwTexture* t = RwTextureCreate(r);
    t->filter_flags = 0x1102;
    return made[n] = t;
}

/* Whose outfit a button changes: in practice one player chooses for both, first the own fighter. -1: nobody's now */
static int choosing(int user) {
    int i = user - 1;
    if (i < 0 || i > 1) return -1;
    if (mode_of_play == 4 && g_game_info.players[i].player_state != 1) i = !i;
    return g_game_info.players[i].player_state == 1 && native_outfit_shown(i) >= 0 ? i : -1;
}
void outfits_switches(unsigned int pressed, int user) {
    if ((pressed & pointer_outfit_button()) == 0 || !pointer_on_fighters(user)) return;
    int i = choosing(user);
    if (i >= 0) native_next_outfit(i);
}

/* The line above the fighter's name: the button, and which outfit is shown. Only for fighters who have more than one to choose from. */
static const float NAME_END[2] = {291, 348}, LINE = 250;
static int several(int fighter) {
    int n = 0;
    for (int look = 0; look < LOOKS; look++) n += fighter >= 0 && fighter != 0x20 && outfit_open(fighter, look);
    return n > 1;
}
static float line_words(const char* says, float x, int side, int shade) {
    x += (screen_width - 640) / 2;
    page_words(says, x + 1.2f, LINE + 1.2f, 0.66f, side, 0);
    return page_words(says, x, LINE, 0.66f, side, shade);
}
void outfits_draw(void) {
    for (int i = 0; i < 2; i++) {
        const PlyrInfo* p = &g_game_info.players[i];
        int user = mode_of_play == 4 && choosing(menu_player + 1) == i ? menu_player + 1 : i + 1;
        if (p->player_state != 1 && p->player_state != 2 || !pointer_on_fighters(1) && !pointer_on_fighters(2)) continue;
        int fighter = native_outfit_shown(i), mine = choosing(user) == i && pointer_on_fighters(user);
        if (!several(fighter) || mode_of_play == 4 && !mine) continue;        /* in practice, the other side shows the fighting styles */
        const char* says = outfit_name(fighter, outfit_look(p));
        const unsigned char* sign = mine ? input_sign(p->pad_index, pointer_outfit_button(), 0) : 0;
        if (i == 0) {
            float wide = line_words(says, NAME_END[0], 2, mine ? 235 : 160);
            page_sign(sign, NAME_END[0] - wide - 13, LINE, 20);
        } else {
            page_sign(sign, NAME_END[1] + 9, LINE, 20);
            line_words(says, NAME_END[1] + (sign ? 22 : 0), 0, mine ? 235 : 160);
        }
    }
}
int outfits_under(float x, float y) {
    int i = choosing(pointer_pad() + 1);
    return i >= 0 && several(native_outfit_shown(i)) && y > 40 && y < 262 && (i ? x > 336 && x < 560 : x > 80 && x < 304);      /* the large picture and its line */
}
