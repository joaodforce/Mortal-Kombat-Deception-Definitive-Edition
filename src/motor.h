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
enum { TRACK_VOLCANO = 0x2C, TRACK_MOTORTOWN = 0x2E };

/* ---- What a track is made of (tools/armageddon.py writes it) ---- */
typedef struct V3 { float x, y, z; } V3;
typedef struct MotorPlane { V3 n; float d; } MotorPlane;
typedef struct MotorFace { uint32_t square; V3 middle; MotorPlane plane, edge[4]; } MotorFace;        /* a triangle leaves the last edge empty */
typedef struct MotorFaces { const MotorFace* at; int count; } MotorFaces;
typedef struct MotorGate { uint32_t head[5]; V3 at, way; float d; V3 on; float d2; uint32_t rest[8]; } MotorGate;     /* one after another along the lap */
typedef struct MotorBounds { float x0, z0, x1, z1; } MotorBounds;
typedef struct MotorFall { float weight, jump, bounce; } MotorFall;
typedef struct MotorDanger { int surfaces[4], kind, more; } MotorDanger;
/* What the track tells whoever comes to a gate, by the numbers of the original's script functions. The first of what is said is mostly which driver it is for, -1 for all. */
enum { MOTOR_WAYS = 3, TELL_SLOW = 0x1E, TELL_WAY = 0x21, TELL_OTHER_WAY = 0x22, TELL_CAMERA = 0x28 };
typedef struct MotorTell { int way, gate, what; union { int i; float f; } a[5]; } MotorTell;
typedef struct MotorTrack {
    int id, parts, gates, dangers, laps;         /* how many laps make a race, 0 where there are none */
    MotorBounds bounds[MOTOR_PARTS];
    MotorFaces walls[MOTOR_PARTS][MOTOR_WALLS], roads[MOTOR_PARTS][MOTOR_ROADS], specials[MOTOR_SPECIALS];
    const MotorGate *gate, *way[MOTOR_WAYS];        /* the gates; and the computer's drivers have three ways through them to choose from */
    const MotorDanger* danger;
    const MotorTell* tell; int tells;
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

/* ---- The race ---- */
enum { PAD_GAS = 1, PAD_BRAKE = 2, PAD_SLIDE = 4, PAD_RAM_LEFT = 8, PAD_RAM_RIGHT = 16, PAD_LOOK_BACK = 32, PAD_FIRE = 64, PAD_FIRE_BACK = 128 };
typedef struct MotorPad { float steer; uint32_t held; } MotorPad;

typedef enum { DOES_DRIVE, DOES_FALL, DOES_SINK, DOES_SLIDE } MotorDoes;        /* slides: somebody has pushed it away */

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
    uint8_t in_danger;          /*@A:2*/
    uint8_t looks_back;         /*@A:7*/
    uint8_t wrong_way;          /*@B:1*/
    uint8_t no_wall;            /*@C:0*/
    uint8_t scraped;            /*@C:1*/
    uint8_t scrape_right;       /*@C:2*/
    uint8_t scraping;           /* along a wall, and sparks fly */
    uint8_t no_ground;          /*@C:6*/
    uint8_t on_special;         /*@C:7*/
    uint8_t dropping;           /*@D:0*/
    uint8_t held_down;          /*@D:1*/        /* sticks to the ground */
    uint8_t sunk;
    uint8_t sways;              /*@D:2.2*/      /* the body on its springs: 0 still, 1 up, 2 down */
    uint8_t slips;              /*@D:7*/
    uint8_t spin_on;            /*@10:0*/
    uint8_t pushed;             /*@10:1*/
    uint8_t spin_a;             /*@10:2*/
    uint8_t blown_up;           /*@10:3*/
    uint8_t spin_b;             /*@10:4*/
    uint8_t line_crossed;       /*@14:6*/
    uint8_t shielded;           /*@18:1*/       /* for a moment nobody can harm it */
    uint8_t boosting;           /*@18:2*/
    uint8_t levels_camera;      /*@18:3*/
    uint8_t carried;            /*@18:5*/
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
    float boost_more, boost_gain;       /*@1AC 1B0*/
    int fall;                   /* which of the track's four ways of falling; -1: none yet */
    float speed;                /*@270*/
    float wait;                 /*@274*/
    float push_side;            /*@278*/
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
    int blinks; uint32_t blink_until; uint8_t hidden;       /* as long as it is shielded */
    uint8_t retires;            /* the race is over for it as soon as it stands again */
    V3 was;                     /* where the step began */
    MotorBody body, driver, car;     /* where the kart is; the figure on it; and the car with its wheels */
    V3 shadow_pos, shadow_ang, shadow_size;
} Kart;

typedef struct MotorEye { int kart, was_back; V3 pos, ang; float right[3], up[3], ahead[3], seen_x, seen_y; int shake_on, shake_now, shake_left, shake_every, shake_wait; V3 shake; } MotorEye;

enum { SAY_CRASH, SAY_BUMP, SAY_SCRAPE, SAY_RAM, SAY_LAND, SAY_LAND_HARD, SAY_START, SAY_SCREAM, SAY_LAVA, SAY_LAP, SAY_LAST_LAP, SAY_FINISH, SAY_WRONG_WAY, SAY_AGAIN, SAY_KNOCK, SAY_BESIDE, SAY_PUSHED, SAY_GO, SAY_PLACE, SAY_WALL };
typedef struct MotorSaid { uint8_t kart, what, other; float how; } MotorSaid;

typedef struct Race {
    uint32_t tick, seed;
    int count, views, laps, going, over, last_lap, winner, level;       /* level: the difficulty, 0 to 4 */
    uint32_t start;
    int slot_next, place_wait;
    int order[MOTOR_KARTS];
    float reach;                /* how far a speed of 1 carries in a tick */
    float mean_top;             /* the yardstick for speed ups */
    MotorPad pad[MOTOR_KARTS];
    Kart kart[MOTOR_KARTS];
    MotorEye eye[MOTOR_VIEWS];
    MotorSaid said[64]; int said_count;         /* since the last step: for sounds and sparks */
} Race;

/* What never changes while a race runs. */
typedef struct MotorWorld { const MotorTrack* track; const MotorRules* rules; const MotorKind* kinds[MOTOR_KARTS]; const MotorRev *rev_up, *rev_down; const float* camera; } MotorWorld;

void motor_place(const MotorWorld* w, Race* race, int kart, V3 at, float heading);     /* on the grid */
void motor_step(const MotorWorld* w, Race* race);
void motor_go(const MotorWorld* w, Race* race);                                         /* until then they stand at the line */
void motor_drive(const MotorWorld* w, Race* race, Kart* k);                            /* one kart's own part of a step: a player's, */
void motor_think(const MotorWorld* w, Race* race, Kart* k);                            /* or the computer's */
void motor_meet(const MotorWorld* w, Race* race);                                      /* who is where, and who bumps into whom */
void motor_after(const MotorWorld* w, Race* race, Kart* k);
void motor_look(const MotorWorld* w, Race* race, MotorEye* eye);
void motor_axes(MotorBody* b);
extern float motor_sin(float a), motor_cos(float a), motor_atan(float y, float x);
#ifdef __cplusplus
}
#endif
#endif
