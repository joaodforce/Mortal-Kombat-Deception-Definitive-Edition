/* Services the console provided: memory, vector maths, global state. */
#include "dolphin/types.h"
#include "math/gxVect.h"
#include "math/gxQuat.h"
#include "mw/mwMem.h"
#include "platform/main.h"
#include "runtime/mk_mem.h"
#include "runtime/wide.h"
#include "platform/display.h"
#include "platform/fog.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

float game_speed = 1.0f, inverse_game_speed = 1.0f;
float sqrt_game_speed = 1.0f;
int exec_tick_ctr = 1;
void set_game_speed(float speed) {
    game_speed = speed;
    inverse_game_speed = speed != 0.0f ? 1.0f / speed : 1.0e9f;
    sqrt_game_speed = sqrtf(speed);
}

_mwMemHeap *mkproc_heap = (void*)1, *mkobj_heap = (void*)2, *mksobj_heap = (void*)3, *fixed_block_16_heap = (void*)4,
    *fixed_block_32_heap = (void*)5, *fixed_block_64_heap = (void*)6, *fixed_block_128_heap = (void*)7,
    *fixed_block_512_heap = (void*)8, *fixed_block_1024_heap = (void*)9, *tinystack_heap = (void*)10, *bigstack_heap = (void*)11,
    *wave_heap = (void*)0;      /* pool numbers, see gamemem.c */
extern void* game_alloc_in(int pool, size_t size);
void* _mwMemMalloc(_mwMemHeap* heap, u32 size, u32 flags, const char* file, const char* function, u32 line) {
    size_t pool = (size_t)heap;
    return game_alloc_in(pool < 16 ? (int)pool : 0, size);
}
void _mwMemFree(void* p, const char* file, u32 line) { game_free(p); }
void* get_mem(unsigned int size) { return game_alloc(size); }
void free_mem(void* p) { game_free(p); }
void free_mem_delayed(void* p, int ticks) { game_free(p); }     /* the wait was for the console's display lists */

void PSVECAdd(const Vec* a, const Vec* b, Vec* o) { o->x = a->x + b->x; o->y = a->y + b->y; o->z = a->z + b->z; }
void PSVECSubtract(const Vec* a, const Vec* b, Vec* o) { o->x = a->x - b->x; o->y = a->y - b->y; o->z = a->z - b->z; }
void PSVECScale(const Vec* a, Vec* o, float s) { o->x = a->x * s; o->y = a->y * s; o->z = a->z * s; }
float PSVECDotProduct(const Vec* a, const Vec* b) { return a->x * b->x + a->y * b->y + a->z * b->z; }
float PSVECMag(const Vec* a) { return sqrtf(PSVECDotProduct(a, a)); }
void PSVECNormalize(const Vec* a, Vec* o) { PSVECScale(a, o, 1.0f / PSVECMag(a)); }
void PSVECCrossProduct(const Vec* a, const Vec* b, Vec* o) {
    Vec r = {a->y * b->z - a->z * b->y, a->z * b->x - a->x * b->z, a->x * b->y - a->y * b->x};
    *o = r;
}
void PSQUATMultiply(const Quat* p, const Quat* q, Quat* o) {
    Quat r;
    r.x = p->w * q->x + p->x * q->w + p->y * q->z - p->z * q->y;
    r.y = p->w * q->y + p->y * q->w + p->z * q->x - p->x * q->z;
    r.z = p->w * q->z + p->z * q->w + p->x * q->y - p->y * q->x;
    r.w = p->w * q->w - p->x * q->x - p->y * q->y - p->z * q->z;
    *o = r;
}
void PSQUATNormalize(const Quat* q, Quat* o) {
    float m = q->x * q->x + q->y * q->y + q->z * q->z + q->w * q->w;
    m = m >= 0.00001f ? 1.0f / sqrtf(m) : 0.0f;
    o->x = q->x * m; o->y = q->y * m; o->z = q->z * m; o->w = q->w * m;
}
void PSMTXQuat(Mtx m, const Quat* q) {
    float s = 2.0f / (q->x * q->x + q->y * q->y + q->z * q->z + q->w * q->w);
    float xs = q->x * s, ys = q->y * s, zs = q->z * s;
    float wx = q->w * xs, wy = q->w * ys, wz = q->w * zs, xx = q->x * xs, xy = q->x * ys, xz = q->x * zs;
    float yy = q->y * ys, yz = q->y * zs, zz = q->z * zs;
    m[0][0] = 1 - (yy + zz); m[0][1] = xy - wz; m[0][2] = xz + wy; m[0][3] = 0;
    m[1][0] = xy + wz; m[1][1] = 1 - (xx + zz); m[1][2] = yz - wx; m[1][3] = 0;
    m[2][0] = xz - wy; m[2][1] = yz + wx; m[2][2] = 1 - (xx + yy); m[2][3] = 0;
}

#include <strings.h>
int stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
int strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }

float get_game_speed(void) { return game_speed; }
float get_inverse_game_speed(void) { return inverse_game_speed; }
void reset_game_speed(void) { set_game_speed(1.0f); }
int refresh_rate(void) { return 60; }

/* Things the GameCube compiler has built in. */
double __fabs(double x) { return x < 0 ? -x : x; }
int __abs(int x) { return x < 0 ? -x : x; }

/* The size the game lays its screen out in. */
int screen_width = 640, screen_height = 480;

/* The picture's empty background and its distance fog, set by arenas and by fatalities (platform/display.c, fog.c). */
RwRGBA background_color = {0, 0, 0, 0};
void set_background_color(int red, int green, int blue, int alpha) {
    background_color.red = red; background_color.green = green; background_color.blue = blue; background_color.alpha = 255;
}
int is_pal_mode(void) { return 0; }         /* both discs are the USA ones */
unsigned int __cntlzw(unsigned int x) { return x ? __builtin_clz(x) : 32; }
int use_feedback_effect, feedback_blendrate = 0xE0;       /* a blur of the picture over the ones before it */
