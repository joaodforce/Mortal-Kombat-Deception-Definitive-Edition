#ifndef MKD_SCENE_H
#define MKD_SCENE_H
#include "native.h"
/* What the game side hands to the renderer: plain numbers, no engine types. */

typedef struct SceneMaterial {
    const unsigned char* pixels;    /* RGBA8, alpha is the gloss map */
    int width, height;
    float color[4];                 /* material colour times its diffuse strength */
    float ambient[4];               /* light that reaches it from everywhere */
    float shine[4];                 /* highlight colour; w is the sharpness */
    int hidden, two_sided, blended, order;
    int limb;                       /* which of a fighter's 15 limbs it belongs to, or -1 */
    int sampling;                   /* the engine's filter and wrap flags */
    const unsigned char* shadow;    /* scenery: a second picture whose alpha darkens the first */
    int shadow_width, shadow_height, shadow_sampling;
    const unsigned char* mirror;    /* a picture reflected instead of the round highlight, such as ice */
    int mirror_width, mirror_height, iced;     /* iced: all over, not only where the picture is glossy */
    float slide[4];                 /* how far moving textures have scrolled */
} SceneMaterial;

typedef struct SceneLights {
    float dir[2][4], color[2][4];   /* dir points from the light */
    float eye_at[4];                /* direction the camera looks */
    float ambient[4];
    float shine_dir[4], shine_color[4];     /* the light the highlights come from */
    float scenery_shine_dir[4], scenery_shine_color[4];
    float scenery_ambient[4], back[4], near_clip, far_clip;
    float point_at[2][4], point_color[2][4];    /* glows from hits and projectiles: w of the place is how far they reach, 0 for none */
    float fog[4], fog_from, fog_to;         /* scenery fades to this colour with distance; w is 1 when it does */
    /* the fighters' shadows: the lamp's right, up and forward, how dark, and the floor they fall on */
    float shadow_axes[3][4], shadow_strength, shadow_floor;
} SceneLights;

typedef struct SceneModel {
    NativeMesh* mesh;
    SceneMaterial* materials;
    int material_count;
    float (*bones)[4][4];           /* model space, column vectors */
    int bone_count;
    float world[4][4];
    /* scenery only: how the game asked for it to be drawn */
    int scenery, hidden, two_sided, order, no_depth_test, no_depth_write;
    int blend_from, blend_to;       /* the engine's blend codes; 0 means the usual mix */
    float depth_bias;
    int copy_count;                 /* more than 0: drawn once at each of these places instead of at world */
    float (*copies)[4][4];
    float limb_worlds[15][4][4];    /* where the limbs that came off are */
    unsigned int limbs_off;         /* one bit for each */
    int casts_shadow;               /* on the floor, from around the model's own place */
    float opening[4], seen_from[4]; /* seen only through an opening in a wall: from x, to x, the wall's z, 1 if so; and the camera's place */
    int glowed_on;                  /* the scene's point lights reach it */
    SceneLights *lights, *usual_lights;     /* boned models with their own lamp; 0 means the scene's */
} SceneModel;


/* sprites.c: flat pictures, particles and text, in the order they were asked for */
typedef struct SpriteVertex { float pos[3], uv[2]; unsigned char color[4]; } SpriteVertex;
typedef struct SpriteBatch {
    int first, quads;
    const unsigned char* pixels;    /* 0 is plain white */
    int width, height, sampling, blend_from, blend_to;
} SpriteBatch;
typedef struct SpriteList { SpriteVertex* corners; int quad_count, quad_room; SpriteBatch* batches; int batch_count, batch_room; } SpriteList;
SpriteList* sprites(int on_top);    /* 0: in the scene, in its own space; 1: over the picture, 0 to 1 from the top left */
void sprites_clear(int on_top);
void sprites_gather(void);
void screen_shape(float wide_over_high);

/* game side (stage.c) */
int stage_start(const char* file, const char* stance, int palette);
void stage_step(float frames);      /* 60ths of a second */
void stage_pose(float animation_frame);
void stage_place(int which, const float world[4][4]);
void stage_look_at(const float at[3]);
void stage_play(int loops, float frame, float other);
int stage_dump(int which, const char* file);
SceneModel* stage_model(int which);
SceneLights* stage_lights(void);

int engine_start(void);             /* assets.c; once, before anything is loaded */

/* fight.c: the game's own fighting code; look is 0 to 3: costume times two, plus one for the other colours */
enum { PAD_ITEM = 1, PAD_BLOCK = 2, PAD_STYLE = 4, PAD_THROW = 8, PAD_2 = 0x10, PAD_4 = 0x20, PAD_3 = 0x40, PAD_1 = 0x80,
       PAD_START_ = 0x800, PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000 };
void fight_prepare(unsigned int seed);           /* before the arena */
void fight_walls(void);
int fight_start(const char* first, const char* second, int first_look, int second_look, int practice);
void fight_buttons(int pad, unsigned int buttons);
void fight_step(void);              /* a 60th of a second */
int fight_restarted(void);          /* true once after a rematch began */
void fight_report(int tick);
void fight_middle(float at[3], float* apart);
void fight_camera(float eye[4][4], float window[2]);

/* arena.c */
int arena_load(const char* file, SceneLights* lights);
void arena_camera(const float eye[4][4]);
void arena_update(const float eye[4][4]);
void arena_state(void);
SceneModel* arena_parts(int* count);

/* renderer.c */
int renderer_start(int width, int height, int show_window);
/* a list of models: fighters and scenery */
void renderer_draw(SceneModel** models, int count, SceneLights* lights, const float view_projection[4][4]);
void renderer_forget(void);          /* every picture and model is sent again when it is next drawn */
int renderer_save(const char* path);
void renderer_deep_blacks(void);       /* leave out the PS2's slightly lighter picture */
double renderer_gpu_ms(int frames, SceneModel** models, int count, SceneLights* lights, const float view_projection[4][4]);
int renderer_width(void);
int renderer_height(void);
void renderer_stop(void);
#endif
