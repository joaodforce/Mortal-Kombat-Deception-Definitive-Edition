#ifndef MKD_ASSETS_H
#define MKD_ASSETS_H
/* Reading the game's section files, shared by the fighter and the arena. */
#include "runtime/mk_obj.h"
#include "runtime/mk_plugins.h"
#include "runtime/anim_types.h"
#include "rw/rwframe.h"
#include "scene.h"
#include <stddef.h>

typedef struct Member { unsigned int type, offset, size, name; } Member;

extern unsigned char* asset_file;       /* the file being read from */

extern int asset_palette;               /* 1 takes a fighter's second colours */

int start_engine(void);
unsigned char* read_file(const char* path, size_t* size);
unsigned char* asset_section(int index, unsigned int* size, Member** members, unsigned int* count);
const char* member_name(unsigned char* data, Member* members, unsigned int count, unsigned int i);
void* find_member(const char* name, unsigned char** owner, Member** list, unsigned int* list_count, unsigned int* size);
void load_scripts(unsigned char* data, Member* m, unsigned int count, const char* prefix, AnimScript** table, int room);
RpClump* load_model(const char* name);
RpClump* load_model_from(unsigned char* data, Member* m, unsigned int count, int which);
RwTexture* read_texture(unsigned char* data, Member* m, int i);
#define RED_LIGHTNING "red lightning"
void lightning_red(int place, const unsigned char* section);     /* the lightning in this file is to be red: 0 and 1 for either player, 2 and 3 for what surrounds them */
void lightning_gone(const unsigned char* section);
RwTexture* read_texture_and_alpha(unsigned char* data, Member* m, int i, int with_alpha);
MkObj* add_scene_object(RpClump* clump, int type);      /* arena.c: a model the game asked for, drawn while it lives */
MkObj* load_arena_model(const char* name, int type);
SceneMaterial* read_materials(RpGeometry* geometry, int* count);
struct MkObj; SceneLights* own_lights(struct MkObj* object, SceneLights* usual);      /* arena.c */
void refresh_material(SceneMaterial* s, RpMaterial* m);
void to_columns(float out[4][4], const RwMatrix* m);
extern NativeMesh* native_mesh(RpGeometry* geometry);
#endif
