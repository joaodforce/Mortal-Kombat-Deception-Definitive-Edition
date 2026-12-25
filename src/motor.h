/* Motor Kombat, the kart racing of Mortal Kombat: Armageddon, written anew from how the PlayStation 2 disc's program behaves.
   This part is the race itself: it draws nothing, plays nothing and reads no controller. A whole race is one struct without addresses into
   itself, stepped 60 times a second from the players' controls alone, so a copy of it is a complete snapshot: split screen for four and
   rollback for eight players need nothing more from here.
   The numbers in comments are where the original keeps the same thing; armageddon/rig uses them to compare the two, number by number. */
#ifndef MOTOR_H
#define MOTOR_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { MOTOR_KARTS = 8, MOTOR_VIEWS = 4, MOTOR_PARTS = 32, MOTOR_WALLS = 4, MOTOR_ROADS = 5, MOTOR_SPECIALS = 0x35 };
enum { MOTOR_SHOTS = 48, MOTOR_PUDDLES = 18, MOTOR_COLUMNS = 6 };
enum { TRACK_LINKUEI = 0x2B, TRACK_VOLCANO, TRACK_JUNGLE, TRACK_DESERT, TRACK_MOTORTOWN };

/* ---- What a track is made of (tools/armageddon.py writes it) ---- */
typedef struct V3 { float x, y, z; } V3;
typedef struct MotorPlane { V3 n; float d; } MotorPlane;
typedef struct MotorFace { uint32_t square; V3 middle; MotorPlane plane, edge[4]; } MotorFace;        /* a triangle leaves the last edge empty */
typedef struct MotorFaces { const MotorFace* at; int count; } MotorFaces;
typedef struct MotorGate { uint32_t head[5]; V3 at, way; float d; V3 on; float d2; uint32_t rest[8]; } MotorGate;     /* one after another along the lap */
typedef struct MotorBounds { float x0, z0, x1, z1; } MotorBounds;
typedef struct MotorFall { float weight, jump, bounce; } MotorFall;
#define FALL_LEAP 4
typedef struct MotorDanger { int surfaces[4], kind, more; } MotorDanger;
/* What the track tells whoever comes to a gate, by the numbers of the original's script functions. The first of what is said is mostly which driver it is for, -1 for all. */
enum { MOTOR_PITS = 10 };
enum { POSTS_PILLARS, POSTS_TEMPLE, POSTS_HEAVY, POSTS_BACK, POSTS_BACK_TOO, POSTS_ROLLER, POSTS_RAILS, POSTS_ICICLES, POSTS_CLUSTERS, POSTS_GONG, POSTS_SWINGS, POSTS_SAND, MOTOR_POSTS };     /* gate pillars, sand pillars and statues; what comes down; where a kart gets back on; a way of the roller is five; a swing of the gong is a direction, a speed and an angle */
enum { MOTOR_WAYS = 3, TELL_FIRE = 0x0E, TELL_FIRE_LAST = 0x1D, TELL_SLOW = 0x1E, TELL_RIGHT, TELL_LEFT, TELL_WAY = 0x21, TELL_OTHER_WAY = 0x22, TELL_SWERVE, TELL_STRAIGHT, TELL_BESIDE, TELL_CAMERA = 0x28 };
typedef struct MotorTell { int way, gate, what; union { int i; float f; } a[5]; } MotorTell;
/* What lies about to be taken: a speed up, the driver's own weapon, or koins. */
enum { PICK_BOLT, PICK_STAR, PICK_KOIN };
/* Armageddon has one kind of koin; here they are Deception's six, by its own numbers. */
enum { KOIN_PLATINUM, KOIN_ONYX, KOIN_SAPPHIRE, KOIN_JADE, KOIN_RUBY, KOIN_GOLD, KOIN_KINDS };
enum { MOTOR_KOINS = 16, KOIN_GROWS = 20 };
typedef struct MotorPickup { int kind; float reach, keeps_height; int u0C, bone; V3 at; int worth; } MotorPickup;
/* Columns of lava that rise out of the lake, one after another at places of a list. Times are in ticks but for the waits, which are in seconds. */
typedef struct MotorSpot { int id; V3 at; int u10; } MotorSpot;
/* A chasm to leap over, by the part of the track, 99 any: its ground is of one kind before it, then of another where one is across, of a third where it does not matter, and of a last one that is the bottom. */
typedef struct MotorLeap { int part; float up; int from, across, open, bottom, kind; float more_up; int u20, more, u28; } MotorLeap;
typedef struct MotorView { int part; float rate; } MotorView;      /* the part from 1 */
typedef struct MotorLava { float from, reach, rise, sink, warns, rises, stands, sinks, ends, first_wait, wait, wait_more; int step; float u34[23]; int hums_every; float loud[14], u_cc, u_d0, rumble, rumble_more; } MotorLava;
/* Where the camera goes by to film somebody who falls into the ground of this kind: first towards the nearest place on the first stretch of points, then on to the next one. In steps: how long either takes, and how much of that they share. */
typedef struct MotorRail { int stretches, ground, time1, time2, both, first, count; } MotorRail;
typedef struct MotorTrack {
    int id, parts, gates, dangers, laps;         /* how many laps make a race, 0 where there are none */
    MotorBounds bounds[MOTOR_PARTS];
    MotorFaces walls[MOTOR_PARTS][MOTOR_WALLS], roads[MOTOR_PARTS][MOTOR_ROADS], specials[MOTOR_SPECIALS], pit[MOTOR_PITS]; int pits;
    const MotorGate *gate, *way[MOTOR_WAYS];        /* the gates; and the computer's drivers have three ways through them to choose from */
    const MotorDanger* danger;
    const MotorTell* tell; int tells;
    const MotorPickup* pickup; int pickups;
    const MotorLava* lava; const MotorSpot* spot; int spots;
    const MotorLeap* leap; int leaps; float hurry;   /* the most speed that a leap gives, by the drivers' mean */
    const float* own;               /* the track's own numbers, each has its own list of them */
    const MotorSpot* post[MOTOR_POSTS]; int posts[MOTOR_POSTS];     /* and what stands about in it */
    const MotorRail* rail; int rails; const V3* rail_at;
    const MotorView* view[2];       /* where the camera leans with the car: whole screen, and shared; ends with part -1 */
    MotorFall fall[4];
    MotorPlane line;            /* start and finish */
} MotorTrack;

/* ---- The game's own tables, as they lie on the disc: only what is used has a name ---- */
/* How the computer's drivers keep near the best player, for each of the five difficulties: how fast, and from how many gates behind or ahead they hurry or wait. */
typedef struct MotorChase { float top; int behind, ahead; float step, u10; } MotorChase;
typedef struct MotorRules {
    uint32_t tables[6]; float u18, u1C; int u20, flags; float u28, aim_most, u30, hands_step, u38, look_aside, camera_push, side_wall_reach, u48[3], jump_cos, u58[2], camera_follow, steer_step, u68[34];
    float u_f0[16], by_place[8], graze_speed, wall_turn, fall_time, u15C, pushed_keeps, push_keeps, push_keeps_spun, u16C, second_stick, ram_holds, ram_holds_online, pushed_time, pushed_free, knock, knock_ahead, u18C, u190, u194, slow_down, knock_reach,
        wrong_way_time, near, u1A8[15], rev_race_end, rev_top, rev_idle, rev_back, rev_fall, rev_rise_fast, rev_air; uint32_t rev_up, rev_down; float loud_from, loud_least, loud_down, loud_up, u218[77]; MotorChase chase[5]; float u3B0[20];
} MotorRules;
typedef struct MotorRev { float to, step; } MotorRev;
typedef struct MotorKind {      /* one of the ten drivers with his kart */
    uint32_t flags, u04; int engine_sound, voice, name_sound; uint32_t u14;
    float seat_up, seat_along; V3 seat_ang; float u2C[13], height, swing, half_width, back, front, shake_high, shake_step, shake_high_fast, shake_step_fast, shake_side, shake_side_step, shake_side_fast, shake_side_step_fast, u94[3], bounce,
        wheel_turn, steer_step, uAC, squash, front_wheel, body_roll, rock_ahead, rock_back, rock_step, uC8, lean_step, uD0, head_step; V3 smoke[2], uF0, flame, spark[2], hit[2], u138;
    float top, top_back, gain, brake, wait, coast, wall_push, u160, u164, dip_step, steer, u170, steer_fast, u178, turn_most, u180, turn_step, slide_most, slide_step, slide_less, ram, ram_out, ram_in, ram_cost, ram_near, ram_time,
        rammed_side, rammed_push, wall_push_hit, spin, pushed_tilt, pushed_tilt_up, pushed_tilt_down, u1C8, u1CC, u1D0;
} MotorKind;

/* The weapons. Each driver's own is number 17 and his kind; those before are what they leave behind them. */
enum { WEAPON_SHIELD = 1, WEAPON_BOOST, WEAPON_BLADE_BACK = 12, WEAPON_PUDDLE, WEAPON_BLAST, WEAPON_QUAKE, WEAPON_PULL, WEAPON_BLADE, WEAPON_VOMIT, WEAPON_GOO, WEAPON_BOMB, WEAPON_LEAP, WEAPON_FANS, WEAPON_SHADOWS, WEAPON_LIGHTNING, WEAPON_SPEAR, WEAPON_ICE, MOTOR_WEAPONS };
enum { STAYS, FLIES, POURS };
typedef struct MotorWeapon {
    int number, type, sound, clip, model; float scale; int flags, effect[2], text; float text_time; int kill_text; float kill_time; int u34; float life, reach, hurts, pause, more, pace, turn; int times, each, every, does, u64;
} MotorWeapon;
/* What it does to whoever is hit. */
enum { HIT_AGAIN, HIT_SPIN = 2, HIT_BLADE = 11, HIT_VOMIT, HIT_PUDDLE, HIT_BLAST, HIT_SHOCK, HIT_SPEAR, HIT_ICE, HIT_FANS };
/* How a car tumbles through the air when it is blown up: three pieces, one after another, and how far it goes with each frame, along its own sides, up and ahead. */
enum { MOTOR_TUMBLES = 3 };
typedef struct MotorTumble { int frames; const V3* goes; } MotorTumble;

/* ---- The race ---- */
enum { PAD_GAS = 1, PAD_BRAKE = 2, PAD_SLIDE = 4, PAD_RAM_LEFT = 8, PAD_RAM_RIGHT = 16, PAD_LOOK_BACK = 32, PAD_FIRE = 64 };
typedef struct MotorPad { float steer; uint32_t held; } MotorPad;

typedef enum { DOES_DRIVE, DOES_FALL, DOES_SINK, DOES_SLIDE, DOES_SPIN, DOES_WADE, DOES_TUMBLE, DOES_SHOCK, DOES_BURN, DOES_LEAP, DOES_GONG, DOES_FLAT, DOES_FENCE, DOES_SPLAT } MotorDoes;
/* slides: somebody has pushed it away; spins, or is frozen; wades through what somebody has thrown up; tumbles through the air; lightning has struck; stands in a column of lava; leaps over a chasm; rides round the gong; lies flat under something; breaks through a fence, or sticks to a wall */

/* A thing that stands in the world: where it is, how it is turned, and the axes that follow from that. */
typedef struct MotorBody { V3 pos, vel, ang, size; float right[3], up[3], ahead[3], ground, weight; } MotorBody;

typedef struct Kart {
    uint8_t here;               /*@8:2*/        /* driven by a player on this machine */
    uint8_t finished;           /*@8:1*/
    uint8_t reversing;          /*@8:4*/
    uint8_t sliding;            /*@8:5*/
    uint8_t ramming;            /*@8:6*/
    uint8_t rammed;             /*@8:7*/        /* and has hit somebody with it */
    uint8_t ram_going_out;      /*@9:0*/
    uint8_t spins_left;         /*@9:1*/
    uint8_t rock_ahead;         /*@9:2*/        /* which way the body rocks next */
    uint8_t rock_hard;          /*@9:3*/
    uint8_t shake_down;         /*@9:4*/
    uint8_t shake_x_back;       /*@9:5*/
    uint8_t shake_z_back;       /*@9:6*/
    uint8_t flies;              /*@9:7*/        /* leaps over a chasm */
    uint8_t over_pit, near_pit, in_pit;         /*@E:0 E:1 E:2*/        /* the desert has pits with walls of their own */
    uint8_t given_up;           /*@A:0*/        /* and will not make it */
    uint8_t landed;             /*@A:1*/
    uint8_t in_danger;          /*@A:2*/
    uint8_t breaks;             /*@A:4*/        /* through a fence */
    uint8_t half_shield;        /*@A:6*/        /* the next shield lasts half as long */
    uint8_t looks_back;         /*@A:7*/
    uint8_t wrong_way;          /*@B:1*/
    uint8_t no_wall;            /*@C:0*/
    uint8_t scraped;            /*@C:1*/
    uint8_t scrape_right;       /*@C:2*/
    uint8_t quiet;              /*@C:4*/        /* its wheels throw nothing up */
    uint8_t blocked;            /*@C:3*/        /* something heavy stands in the way */
    uint8_t scraping;           /* along a wall, and sparks fly */
    uint8_t no_ground;          /*@C:6*/
    uint8_t on_special;         /*@C:7*/
    uint8_t dropping;           /*@D:0*/
    uint8_t held_down;          /*@D:1*/        /* sticks to the ground */
    uint8_t hems;               /*@D:5.2*/      /* 1: the fourth list of walls counts as well; otherwise it only tells the camera something */
    uint8_t sunk, driver_sunk;
    uint8_t lost_ground;        /*@D:4*/        /* the springs let go */
    uint8_t sways;              /*@D:2.2*/      /* the body on its springs: 0 still, 1 up, 2 down */
    uint8_t slips;              /*@D:7*/
    uint8_t spin_on;            /*@10:0*/
    uint8_t pushed;             /*@10:1*/
    uint8_t spin_a;             /*@10:2*/
    uint8_t blown_up;           /*@10:3*/
    uint8_t spin_b;             /*@10:4*/
    uint8_t wades, wades_left;  /*@11:5 11:6*/
    uint8_t shocked, jolts_down, jolts_left;    /*@11:2 11:3 11:4*/
    uint8_t rides;              /*@11:7*/       /* round the gong */
    uint8_t flattened;          /*@12:0*/
    uint8_t off_rails;          /*@12:5*/
    uint8_t burns;              /*@12:1*/
    uint8_t burns_left;         /*@12:6*/       /* the side the camera goes to look */
    uint8_t line_crossed;       /*@14:6*/
    uint8_t wants_to_fire;      /*@15:1*/
    uint8_t armed;              /* has its own weapon ready */
    uint8_t stops_boost;        /*@18:0*/
    uint8_t shielded;           /*@18:1*/       /* for a moment nobody can harm it */
    uint8_t boosting;           /*@18:2*/
    uint8_t levels_camera;      /*@18:3*/
    uint8_t vomits;             /* the driver may still be sitting down again */
    uint8_t carried;            /*@18:5*/       /* leaps */
    uint8_t fans;               /*@18:6*/
    uint8_t strikes;            /*@18:7*/       /* something of its own does harm all around */
    uint8_t no_steer;           /*@19:0*/
    int kind;                   /*@1C*/
    int index;                  /*@20*/
    int part, part_next;        /*@44 48*/
    int wall_list, wall_at;     /*@50 54*/
    float wall_far;             /*@58*/
    int road_list, road_at;     /*@5C 60*/
    V3 safe;                    /*@64*/
    int safe_face;              /* + 1 of the road face the kart last stood on; where in the lists: part * 5 + layer << 16 | number */
    float lean_x, lean_y, lean_z;       /*@70 74 78*/
    uint32_t ram_until;         /*@80*/
    uint32_t ram_hit_until;     /*@84*/
    uint32_t held_until;        /*@88*/         /* pushed along by another */
    uint32_t spin_until;        /*@8C*/
    uint32_t slide_free;        /*@90*/         /* until then it slides as it was pushed */
    int held_by;                /*@94*/
    int ram_at;                 /*@98*/
    V3 held_off;                /*@9C*/
    MotorDoes does;
    int danger_more;            /*@AC*/
    uint32_t does_until;        /*@B0*/
    int surface;                /*@B4*/
    int lap, lap_next;          /*@B8 BC*/
    uint32_t laps_seen;         /*@C0*/
    float to_gate;              /*@C4*/
    uint32_t lap_start, lap_best;       /*@C8 CC*/
    int place;                  /*@14C*/
    uint32_t wrong_way_at;      /*@158*/
    uint32_t fire_from, star_from, bolt_from;   /*@188 1A0 1A4*/        /* not before then again */
    int won[KOIN_KINDS];        /* how much of each kind of koin */
    float boost_more, boost_gain;       /*@1AC 1B0*/
    int fall;                   /* which of the track's four ways of falling; FALL_LEAP: a leap's; -1: none yet */
    float speed;                /*@270*/
    float wait;                 /*@274*/
    float push_side;            /*@278*/
    float glide;                /*@27C*/
    float push;                 /*@280*/
    float ram;                  /*@284*/
    float ram_kick;             /*@288*/
    float ram_part;             /*@28C*/
    float shake_x, shake_y, shake_z;    /*@290 294 298*/
    float steer;                /*@29C*/
    float ang_x, heading, ang_z;        /*@2A0 2A4 2A8*/
    float along_wall;           /*@2AC*/
    float rock;                 /*@2B0*/
    float turned;               /*@2B4*/        /* how far the body turns ahead of where it goes */
    float rise;                 /*@2C0*/
    uint32_t air_until;         /*@2C4*/
    float air;                  /*@2C8*/
    float over, over_last;      /*@2CC 2D0*/
    float squash;               /*@2D4*/
    float dip;                  /*@2D8*/
    float tilt;                 /*@2DC*/
    float wheel;                /*@314*/
    float wheels_steer;         /*@318*/
    float body_up;              /*@31C*/
    float roll;                 /*@320*/
    float head;                 /*@350*/
    int looks_at;               /*@354*/
    uint32_t look_until;        /*@358*/
    float look_side, wall_share;        /*@3E4 3E8*/
    float top;                  /*@3F0*/
    int gate, gate_most;        /*@3F4 3F8*/
    int way, told;              /*@3FC 400*/    /* for the computer's drivers, down to slot: which of the ways it takes, and the last gate that told it something */
    float hands;                /*@410*/
    float slow_to;              /*@414*/        /* of its top speed */
    uint32_t slow_until;        /*@418*/
    float fixed_turn;           /*@41C*/
    uint32_t fixed_until;       /*@420*/
    uint32_t swerves, swerve_most, swerve_each;     /*@424 428 42C*/
    V3 beside;                  /*@448*/        /* aims this far beside the way, ahead of its spot */
    int aims_ahead;             /*@458*/        /* at the gate after the next */
    int slot;                   /*@45C*/        /* so many gates from the player is where it wants to be */
    uint32_t stuck_until;       /*@404*/
    float rev, loud;            /*@4A4 4A8*/    /* of the engine; while it sinks it only idles */
    uint32_t no_crash_until;    /*@4AC*/
    uint32_t no_bump_until;     /*@4B0*/
    uint32_t no_scrape_until;   /*@4B4*/
    uint32_t no_start_until;    /*@4B8*/
    uint32_t no_land_until;     /*@4BC*/
    float skid;                 /*@4CC*/        /* 0 to 1, for the sounds */
    float squeal;
    float rolling;
    float scrape;
    float stick;                /* what its driver does with it */
    float turn;                 /* what the last step turned */
    float tilts; int tilting;   /* 1 up, 2 down again */
    uint8_t hidden;             /* blinks, as long as it is shielded */
    uint8_t pressed;            /* the button to fire, in the last step */
    int tumble; float tumbled;  /* which piece, and how far into it; -1 when it begins with the next step */
    uint8_t retires;            /* the race is over for it as soon as it stands again */
    V3 was;                     /* where the step began */
    MotorBody body, driver, car;     /* where the kart is; the figure on it; and the car with its wheels */
    V3 shadow_pos, shadow_ang, shadow_size;
} Kart;

/* own: where it stands and looks from the kart, as the game's table has it until something moves it; follows: how much of the way it goes in a step, 1: all; far: the greater the wider it sees */
typedef struct MotorFilm { int rail, left1, left2, both, stretch; float step1, step2, done1, done2; V3 from, to, next, at; } MotorFilm;      /* rail: which one it goes by, 1 the first; 0: it is behind the kart as always */
typedef struct MotorEye { MotorFilm film; int kart, row, was_back;      /* row: of the table of cameras, see motor_camera */
    float own[6], follows, far; int nears; V3 comes;      /* before the start: steps until it has come near, and by how much each */
    V3 pos, ang; float right[3], up[3], ahead[3], seen_x, seen_y; int shake_on, shake_now, shake_left, shake_every, shake_wait; V3 shake; } MotorEye;

enum { SAY_CRASH, SAY_BUMP, SAY_SCRAPE, SAY_RAM, SAY_LAND, SAY_LAND_HARD, SAY_START, SAY_SCREAM, SAY_LAVA, SAY_LAP, SAY_LAST_LAP, SAY_FINISH, SAY_WRONG_WAY, SAY_AGAIN, SAY_KNOCK, SAY_BESIDE, SAY_PUSHED, SAY_GO, SAY_PLACE, SAY_WALL,
    SAY_PICK, SAY_FIRE, SAY_HIT, SAY_BURST, SAY_BOUNCE, SAY_LANDS, SAY_RETURNS, SAY_ENDS, SAY_WARNS, SAY_ERUPTS, SAY_RUMBLE,
    SAY_LEAPS, SAY_FENCE, SAY_SPLAT, SAY_GONG, SAY_ICICLES, SAY_SHATTERS, SAY_FLAT, SAY_POUNDS, SAY_ROLLER, SAY_SWINGS, SAY_BIRDS, SAY_DIES /* how: which of the track's texts tells of it */ };
typedef struct MotorSaid { uint8_t kart, what, other; float how; } MotorSaid;      /* SAY_PICK of a koin: how is its worth times KOIN_KINDS, and its kind */

/* Something that is under way: a thing that flies, one that does harm where it is, a shield or a speed up. They stand in the order they were made in. */
typedef struct MotorShot {
    int number, serial, owner, target;          /* number 0: gone; target -1: none */
    uint8_t hit, spent, falling, flying, homing, returning, ending, pulls, aimed;
    uint32_t until, next;
    float radius;
    int part, part_next, wall_list, wall_at, road_list, road_at;
    V3 way, ang;                /* where it flies; and how it is turned */
    float pace, high, ground, cone, range, most_turn, grows, size, far, quick;
    int gate, times, count, phase, alpha;
    V3 shadow_ang;
    MotorBody frame, model;     /* where it is, and what is seen of it */
} MotorShot;
typedef struct MotorPuddle { V3 at, to; float size, most; } MotorPuddle;        /* of what a driver throws up, from where he did */
typedef struct MotorKoin { int kind, worth; uint32_t since, until; } MotorKoin;       /* one of the spots for them, in the track's order. kind -1: none lies there; until: then one goes or comes */
typedef struct MotorColumn { int spot; float timer, high; } MotorColumn;        /* spot -1: none now */

enum { MOTOR_HEAVY = 4, MOTOR_ICICLES = 24 };
enum { HEAVY_UP, HEAVY_SHAKES, HEAVY_DROPS, HEAVY_POUNDS, HEAVY_LIES, HEAVY_RISES, HEAVY_IS_UP };
enum { STONE_RESTS = -1, STONE_IN, STONE_FALLS, STONE_ON, STONE_GONE };
typedef struct MotorHeavy { int state, spot; float high, wait; uint32_t until; } MotorHeavy;
typedef struct MotorRoller { int state, path, wanted; V3 at; float speed, turns, turned; uint32_t until; } MotorRoller;
typedef struct MotorSwing { int step; float at, pace; } MotorSwing;
typedef struct MotorIcicle { int state; uint32_t until; V3 at; float fall; } MotorIcicle;       /* 1 falls, 2 lies in pieces */

typedef struct Race {
    uint32_t tick, seed;
    int wide;                   /* the picture is wide, for which the shared screens have cameras of their own */
    int count, views, laps, going, over, last_lap, winner, level;       /* level: the difficulty, 0 to 4 */
    uint32_t start;
    int slot_next, place_wait;
    int order[MOTOR_KARTS];
    float reach;                /* how far a speed of 1 carries in a tick */
    float mean_top;             /* the yardstick for speed ups */
    MotorPad pad[MOTOR_KARTS];
    Kart kart[MOTOR_KARTS];
    MotorEye eye[MOTOR_VIEWS];
    MotorShot shot[MOTOR_SHOTS]; int shots, serial, speared;
    MotorPuddle puddle[MOTOR_KARTS][MOTOR_PUDDLES];
    float picks_turn, picks_high, picks_step;   /* the pickups go round and up and down */
    MotorKoin koin[MOTOR_KOINS]; int koins; uint32_t koin_seed;        /* with a chance of their own, so that the race goes as it would without them */
    uint32_t broken;            /* which parts of the fences are gone */
    int gong; MotorSwing swing; MotorIcicle icicle[MOTOR_ICICLES];     /* it rings, and what that shakes loose */
    MotorHeavy heavy[MOTOR_HEAVY]; int next_heavy; MotorRoller roller;  /* of the jungle and the desert */
    uint32_t birds_at;
    MotorColumn column[MOTOR_COLUMNS]; int next_spot; uint32_t rumbles_at;
    MotorSaid said[64]; int said_count;         /* since the last step: for sounds and sparks */
} Race;

/* What never changes while a race runs. */
/* The table of cameras: a row for the whole screen, two for halves, two each for three and four shares, and the same again for a wide picture. */
enum { CAMERA_ROW = 10, CAMERAS_WIDE = 7 };
typedef struct MotorWorld { const MotorTrack* track; const MotorRules* rules; const MotorKind* kinds[MOTOR_KARTS]; const MotorRev *rev_up, *rev_down; const float* camera; const MotorWeapon* weapons; const float* leap; MotorTumble tumble[MOTOR_TUMBLES]; float tumble_from[3]; } MotorWorld;

void motor_place(const MotorWorld* w, Race* race, int kart, V3 at, float heading);     /* on the grid */
void motor_step(const MotorWorld* w, Race* race);
void motor_go(const MotorWorld* w, Race* race);                                         /* until then they stand at the line */
void motor_drive(const MotorWorld* w, Race* race, Kart* k);                            /* one kart's own part of a step: a player's, */
void motor_think(const MotorWorld* w, Race* race, Kart* k);                            /* or the computer's */
void motor_meet(const MotorWorld* w, Race* race);                                      /* who is where, and who bumps into whom */
void motor_tumbles(MotorWorld* w, const void* from);
void motor_start(const MotorWorld* w, Race* race);                                      /* once all are on the grid */
void motor_near(const MotorWorld* w, Race* race);                                       /* the players' cameras begin far behind and come near */
void motor_look(const MotorWorld* w, Race* race, MotorEye* eye);
static inline const float* motor_camera(const MotorWorld* w, const MotorEye* e) { return w->camera + CAMERA_ROW * e->row; }
void motor_axes(MotorBody* b);
extern float motor_sin(float a), motor_cos(float a), motor_atan(float y, float x);
#ifdef __cplusplus
}
#endif
#endif
