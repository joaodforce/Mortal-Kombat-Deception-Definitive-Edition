#ifndef MKD_OUTFITS_H
#define MKD_OUTFITS_H
/* A fighter's outfits: Deception's two, Deadly Alliance's two, and for Scorpion the Monster. */
#ifdef __cplusplus
extern "C" {
#endif
struct PlyrInfo; struct FighterRuntimeData; struct RpClump;
enum { LOOK_FIRST, LOOK_SECOND, LOOK_DEADLY_1, LOOK_DEADLY_2, LOOK_MONSTER, LOOKS };
enum { OUTFIT_NUMBERS = 0x7D00 };                        /* the sections of data/outfits.ssf are numbered from here */
int outfit_look(const struct PlyrInfo* p);
void outfit_put_on(struct PlyrInfo* p, int look);
int outfit_open(int fighter, int look);                 /* whether it is there and not locked */
const char* outfit_name(int fighter, int look);
struct FighterRuntimeData* outfit_data(struct FighterRuntimeData* data, const struct PlyrInfo* p);
struct PlyrInfo* outfit_on_tower(int place);            /* who stands there on the arcade tower, 0 to 8 (ladder.c) */
int outfit_section(int slot);                           /* what goes in this slot over the fighter's own file: of data/outfits.ssf, from 24 on of data/freak.ssf, or -1 */
void outfit_wounds(struct RpClump* clump, struct RpClump* own);
int outfit_other_cloth(void);
int outfit_dark_raiden(int player);
int outfit_lightning_slot(int player);
void outfit_dress(void);
void outfit_faces(struct PlyrPdata* p);
struct RwTexture; struct RwTexture* outfit_picture(int fighter, int look);       /* for the character select, as large as the disc's own */
void outfit_load_pictures(int slot);
void outfits_draw(void);
int outfits_under(float x, float y);                    /* a click here changes the outfit */
void outfits_switches(unsigned int pressed, int user);
struct MkObj; struct MkObj* outfit_lightning_on(const struct MkObj* skin);
#ifdef __cplusplus
}
#endif
#endif
