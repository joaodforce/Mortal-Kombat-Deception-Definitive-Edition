#ifndef MKD_SCENE_H
#define MKD_SCENE_H
#include "native.h"
/* What the game side hands to the renderer: plain numbers, no engine types. */

typedef struct SceneMaterial {
    const unsigned char* pixels;    /* RGBA8, alpha is the gloss map */
    int width, height;
    float color[4];                 /* material colour times its diffuse strength */
    float ambient[4];               /* light that reaches it from everywhere */
    float boost;                    /* makes the light that reaches it stronger, up to full */
    float shine[4]; float shine_limit;     /* what scenery takes of it */                 /* highlight colour; w is the sharpness */
    int hidden, two_sided, blended, order;
    float nearer;               /* wins over what lies this much closer: a step in 1 / distance */
    int limb;                       /* which of a fighter's 15 limbs it belongs to, or -1 */
    int sampling;                   /* the engine's filter and wrap flags */
    const unsigned char* shadow;    /* scenery: a second picture whose alpha darkens the first */
    int shadow_width, shadow_height, shadow_sampling, shadow_covers;    /* 1: it lies over the first, where its alpha says; 2: it adds light there */
    const unsigned char* mirror;    /* a picture reflected instead of the round highlight, such as ice */
    int mirror_width, mirror_height, iced;     /* iced: all over, not only where the picture is glossy; 2: added to the colours */
    float slide[4];                 /* how far moving textures have scrolled */
    float glare;                    /* HDR: shines by itself, this many times as strong as added light does; flames, lava, weapon trails */
    float eyes[4], gaze[4], around[4];         /* HDR: the part of the picture that eyes are painted on (from u, v to u, v), their colour, how strong, and the part with the skin that they light up */
    int eye_kind;                   /* and how they are painted there, see give_eyes in assets.c */
    int unlit, full_at_255;         /* scenery: only the colours painted on it (2: and cut at the screen's edge as usual); those have 255 as full strength and not 128 */
} SceneMaterial;

typedef struct SceneLights {
    float dir[2][4], color[2][4];   /* dir points from the light */
    float eye_at[4];                /* direction the camera looks */
    float eye_from[4];              /* where it stands */
    float ambient[4];
    float shine_dir[4], shine_color[4];     /* the light the highlights come from */
    float scenery_shine_dir[4], scenery_shine_color[4];
    float scenery_dir[2][4], scenery_color[2][4];       /* most arenas have none: their light is painted on */
    float scenery_ambient[4], back[4], near_clip, far_clip;
    float point_at[2][4], point_color[2][4];    /* glows from hits and projectiles: w of the place is how far they reach, 0 for none */
    float lamp_at[4], lamp_color[4];        /* a lamp that hangs in the arena and shines on the scenery alone, kept as those are */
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
    int scenery, hidden, put_away, two_sided, order, over_sprites, no_depth_test, no_depth_write;
    int faces;                      /* it is turned to the camera, so once more for each share of the screen */
    int sky;                        /* the backdrop: neither fog nor the arena's light reaches it. 2: further than the camera sees, and still drawn. 3: the fog reaches it */
    float cutoff;                   /* scenery: dots fainter than this are left out */
    int blend_from, blend_to;       /* the engine's blend codes; 0 means the usual mix */
    float depth_bias;
    int copy_count;                 /* more than 0: drawn once at each of these places instead of at world */
    float (*copies)[4][4];
    float limb_worlds[15][4][4];    /* where the limbs that came off are */
    unsigned int limbs_off;         /* one bit for each */
    int flat_shadow;                /* not seen itself: one of Konquest's people pressed flat, to darken the ground */
    int casts_shadow;               /* on the floor, from around the model's own place */
    float opening[4], seen_from[4]; /* seen only through an opening in a wall: from x, to x, the wall's z, 1 if so; and the camera's place */
    int glowed_on;                  /* the scene's point lights reach it */
    SceneLights *lights, *usual_lights;     /* boned models with their own lamp; 0 means the scene's */
} SceneModel;


/* sprites.c: flat pictures, particles and text, in the order they were asked for */
typedef struct SpriteVertex { float pos[3], uv[2]; unsigned char color[4]; float box[4]; /* the part of the picture to stay in */ } SpriteVertex;
typedef struct SpriteBatch {
    int first, quads;
    const unsigned char* pixels;    /* 0 is plain white */
    int width, height, sampling, blend_from, blend_to;
} SpriteBatch;
typedef struct SpriteList { SpriteVertex* corners; int quad_count, quad_room; SpriteBatch* batches; int batch_count, batch_room; } SpriteList;
enum { SPRITE_LISTS = 5, SHARED_LISTS = SPRITE_LISTS, ALL_LISTS = SPRITE_LISTS + 3 };       /* from SHARED_LISTS on: list 0 for the second share of the screen and the others */
void sprites_share(int which);      /* what is asked for list 0 goes to this share's */
SpriteList* sprites(int which);    /* 0: in the scene, in its own space; 1: over the picture, 0 to 1 from the top left; the same for Puzzle Kombat: 2: its place, behind the scene, 3: its boards, 4: its pieces */
int boards_in_front(void);         /* 3 and 4 go over the scene and not behind it */
void sprites_clear(int which);
void sprite_pixels(int which, const unsigned char* pixels, int width, int height, int sampling, int from, int to, const SpriteVertex corners[4]);     /* from the bottom left round to the bottom right; pixels 0: plain */
void sprites_gather(void);
void sprites_behind(void);
void screen_shape(float wide_over_high);
enum { TOUCH_MENU, TOUCH_FIGHT, TOUCH_PUZZLE, TOUCH_KONQUEST, TOUCH_CHESS, TOUCH_TALK, TOUCH_WATCH };      /* the last two: somebody speaks, a finishing move is shown */
int konquest_display(void);                  /* fight.c: the compass and the calendar are shown */
int touch_layout(void);                     /* fight.c: what buttons there are to touch now */
int touch_skips(void);                      /* in a talk: the main button ends it now */
int weapon_near(void);                      /* player 1 stands by a weapon that can be picked up */
void screen_touch(int on);                  /* there are buttons to touch in the lower corners */
void menus_fill(int on);

/* cursor.c: the mouse pointer */
void cursor_part(const NativeMesh* mesh, const SceneMaterial* materials, int count);
void cursor_make(void);
void cursor_show(void);

/* game side (stage.c) */
void stage_pointer(const char* file);       /* the model of the mouse pointer; it stays in the game's memory */
int stage_start(const char* file, const char* stance, int palette);
void stage_step(float frames);      /* 60ths of a second */
void stage_pose(float animation_frame);
void stage_place(int which, const float world[4][4]);
void stage_look_at(const float at[3]);
void stage_play(int loops, float frame, float other);
int stage_dump(int which, const char* file);
#define STAGE_FIGHTERS 4
SceneModel* stage_model(int which);
void stage_head(int which, float at[3]);
SceneLights* stage_lights(void);

int engine_start(void);             /* assets.c; once, before anything is loaded */

/* fight.c: the game's own fighting code; look is 0 to 3: costume times two, plus one for the other colours */
enum { PAD_ITEM = 1, PAD_BLOCK = 2, PAD_STYLE = 4, PAD_THROW = 8, PAD_2 = 0x10, PAD_4 = 0x20, PAD_3 = 0x40, PAD_1 = 0x80,
       PAD_START = 0x800, PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000,
       PAD_LOOK_LEFT = 0x10000, PAD_LOOK_RIGHT = 0x20000, PAD_LOOK_UP = 0x40000, PAD_LOOK_DOWN = 0x80000 };      /* the last four for Konquest's camera, where there is no second stick */
void fight_sticks(int pad, const float left[2], const float right[2]);     /* -1 to 1, right and down */
void fight_prepare(unsigned int seed);           /* before the arena */
void fight_walls(void);
int fight_start(const char* first, const char* second, int first_look, int second_look, int practice, int computer);   /* computer: 1 for the first fighter, 2 for the second, 3 for both */
void fight_buttons(int pad, unsigned int buttons);
void fight_new_screen(void);
void fight_step(void);              /* a 60th of a second */
void fight_report(int tick);
void fight_middle(float at[3], float* apart);
void fight_look(void);
void fight_camera(float eye[4][4], float window[2]);

const char* fighter_name(int number);

/* flow.c: the game's screens */
void filter_turn(void);             /* the texture filter on or off */
void flow_start(int with);          /* 0 from the game's own beginning, 1 the main menu, 2 one player's select screen, 3 two players', 4 the credits */
int flow_together(void); float flow_shape(void);         /* a menu's width for its height; 0: it fills the window */
enum { PLACE_MENU, PLACE_TITLE, PLACE_KRYPT, PLACE_CHESS, PLACE_KONQUEST, PLACE_FIGHT };
int flow_place(void);
int flow_is_puzzle(void);           /* Puzzle Kombat is running */
int flow_changed(void);             /* true once after a new screen, or a rematch, began */
int match_again(void);
/* shortcut.c: straight to one part of the game */
int shortcut_take(const char* name);         /* "chess" or "mkdeception://chess"; 0: there is no such part */
int shortcut_step(int place, int at_menu);
unsigned int shortcut_buttons(void);
int menu_running(void);             /* one of the game's flat screens and not a fight or the tower */
enum { SECOND_NONE, SECOND_MAY, SECOND_WAITS, SECOND_HERE };
int flow_second(void);              /* the second player: cannot join, may by pressing Start, is waited for, or plays */
/* Motor Kombat's players, on its select screen and in the race (motormenu.cpp). */
int motor_second(void);              /* as flow_second, or -1 elsewhere */
int motor_seats(void);               /* the third and the fourth: bits 2 and 3 */
int motor_seat_open(void);           /* which of these may join now by pressing Start, or -1 */
void motor_seats_draw(void);
int motor_paused_by(void);           /* whose presses its pause menu gets as well */
int flow_signs_for(void);           /* whose buttons the screen shows */
int fight_paused(void);             /* the pause menu is open */
int fight_person(void);             /* the first side that a person plays, or -1 */

/* pointer.cpp: the mouse and the Apple TV's remote in the menus */
typedef struct Pointer {
    float x, y;             /* in the picture, 0 to 1 from the top left */
    int moved;              /* since the last step */
    int choose, back;       /* its buttons: 1 held, 2 pressed since the last step, however briefly */
    int wheel;              /* notches up since the last step */
} Pointer;
typedef struct Remote { float x, y; int click, back, start; unsigned int ring; } Remote;     /* the finger's place, -1 to 1 with down positive */
unsigned int remote_step(const Remote* r);      /* the same for the Apple TV's remote, in the menus */
unsigned int pointer_back(void);
unsigned int pointer_usual_back(void);          /* the same on most screens; it differs by the disc */
unsigned int pointer_main(void);                /* the button that goes on from here: Start where nothing else does */
unsigned int pointer_step(const Pointer* p);     /* before each fight_step: what to press on the controller of the person in the menus */
void pointer_ticks_online(void);     /* before each tick of an online match, where pointer_step comes once a picture */
int pointer_pad(void);              /* whose controller that is */
int pointer_wanted(void);           /* there is something to point at now */
int pointer_page(float* x, float* y, int* click, int* back);     /* for a page of our own, in the menus' 640 by 480: whether it moved, and a click or a step back since this was last asked */
int pointer_at(float* x, float* y); /* its place in the picture; whether it moved or was clicked since this was last asked */
void native_asks(int how);          /* each step by a part of the game that waits for a button: 0 any click is the main button, 1 walking in the Krypt, 2 only its signs, 3 as 0, and going back means nothing */
int pointer_no_back(void);          /* that 3 */
void native_button(int x, int y, int w, int h, int id);     /* and where its signs are, from the bottom of the screen, with the button's number */
void native_board_place(int place); /* by the same, before that: where the click would go, as a number for online_point, or -1 */
void native_board(int button);      /* by the chess board, which moves its own cursor: the button a click there is, or 0 */
int view_point(const float at[3], float* x, float* y);      /* where a place in the arena is in the picture, 0 to 1; 0 if it is behind */
int pointer_wraps(int direction);   /* a step that way (PAD_UP, PAD_DOWN...) would go round to the list's other end */

/* arena.c */
int arena_load(const char* file, SceneLights* lights);
void arena_none(SceneLights* lights, float light);      /* for menus */
void arena_konquest(SceneLights* lights);
void arena_camera(const float eye[4][4]);
void arena_faces(const float at[3]);     /* flames and particles turn to somebody who looks that way */
void arena_update(const float eye[4][4]);
void arena_state(void);
SceneModel* arena_parts(int* count);

/* renderer.c */
/* Several players' views on one screen: each its own part of the picture (from the left and the top, 0 to 1), its own eye and the particles that turn to
   that. Everything else is the same models. With no shares, renderer_draw draws one view on all of it. */
enum { SHARES = 4 };
typedef struct Share { float x, y, w, h, view_projection[4][4], eye_at[4], eye_from[4]; } Share;
void renderer_shares(const Share* shares, int count);      /* until the next call */
int renderer_start(int width, int height, int show_window);
/* motorgame.c */
int motor_shares(void);                             /* how many players share the screen now; 0: one has all of it */
const float* motor_place_of(int view);              /* which part of it is whose: from the left and the top, width and height, 0 to 1 */
void motor_look_from(int view);                     /* the game's camera is that player's */

/* a list of models: fighters and scenery */
void renderer_draw(SceneModel** models, int count, SceneLights* lights, const float view_projection[4][4]);
void renderer_forget(void);          /* every picture and model is sent again when it is next drawn */
void renderer_went_back(void);       /* after rewind_back(): what may be another picture or model now is sent again */
void renderer_changed(const unsigned char* pixels);     /* a picture that was drawn before is not as it was */
int renderer_save(const char* path);
void renderer_filter(int on);           /* the textures twice as fine, or as they are; at any time */
void renderer_say(const char* words);
int renderer_knows_room(void);      /* whether the screen says how much brighter than white it gets; hdr_room() is what the player says */
int renderer_bright(void);          /* HDR is on, and the screen has it */
void renderer_hdr_square(float level);      /* the setup's square of this brightness in the brightest white; 0: none */
float hdr_room(void), hdr_glow(void);       /* hdrsetup.c */
void hdr_setup_open(void), hdr_setup_draw(void), native_menu_layer(int on);
unsigned int hdr_setup(unsigned int held);
void controls_open(int in_game), controls_gone(void), controls_draw(void);      /* controls.c: the page that says what each button does */
int controls_shown(void), controls_hides(const char* picture);
unsigned int controls_step(unsigned int held);
void page_sign(const unsigned char* picture, float x, float y, float size);      /* its middle, in the 640 by 480 of the menus */
float page_words(const char* text, float x, float y, float size, int side, int shade);    /* side: 0 begins at x, 1 around x, 2 ends at x; gives the width */
unsigned int pointer_outfit_button(void);       /* changes the outfit on the character select */
int pointer_on_fighters(int user);              /* this player's cursor is on the fighters there */
void pause_options(unsigned int held[2]), pause_options_draw(void);         /* pauseoptions.c */
int pause_options_up(void);
unsigned int pause_options_point(const Pointer* p);
void quests_step(unsigned int held[2]), quests_draw(void);     /* quests.c */
int quests_up(void);
unsigned int quests_point(const Pointer* p);
void renderer_hdr(float strength);     /* light brighter than white where the screen has room for it; 0: none */
void renderer_deep_blacks(int on);     /* leave out the PS2's slightly lighter picture */
void renderer_crt(float strength);     /* the shades, colours and glow of a television with a tube: 0 for none, 1 for all of it */
double renderer_gpu_ms(int frames, SceneModel** models, int count, SceneLights* lights, const float view_projection[4][4]);
int renderer_width(void);
void renderer_narrow(float widest, int exact);     /* exact: a narrower window shows it with bars above and below; a wider window shows the picture in its middle, this wide for its height; 0: all of it */
float renderer_shape(void);
void renderer_resize(float shape);                       /* width over height */
void renderer_follow_window(void);
float screen_laid_for(void);                            /* sprites.c: the shape the game placed its flat things for */
void renderer_point(float* x, float* y);     /* from a place in the window to one in the picture, both 0 to 1 */
int renderer_height(void);
void renderer_stop(void);
#endif
