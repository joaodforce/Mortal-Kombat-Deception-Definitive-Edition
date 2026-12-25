/* Motor Kombat's display, over the race: the place, who leads, the clock, the laps, the speed dial with the lunge that fills up again, and
   the signs of the countdown. Pictures and lettering are the original's own; it lays them out on 640 by 448 with y from the bottom, and so
   are the numbers here. */
#include "runtime/fonts.h"
#include "runtime/image.h"
#include "runtime/section.h"
#include "assets.h"
#include "motor.h"
#include "motorgame.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int screen_width;
extern void* arena_block(const char* name, int* size);
extern RwTexture* arena_picture(const char* name);
extern void set_screen_obj_alpha(ScreenObj* o, float alpha);     /* its header does not go with the system's */

enum { OID = 0x7350, HIGH = 448 };
#define TALLER (480.0f / HIGH)
typedef enum { LEFT, MIDDLE, RIGHT } Side;      /* where a thing goes on a wider screen */
static float over(Side s) { return s * (screen_width - 640) / 2.0f; }

typedef struct Letters { const char *picture, *metrics; PfxFontSlot font; } Letters;
enum { CLOCK, WINS, LAPS, LAP, NAMES, ROWS, SMALL, FONTS };
typedef struct Sign { ScreenObj* o; int which, view, step; float size; uint32_t until; } Sign;
typedef struct Line { StringObj* o; char text[80]; } Line;      /* a text that changes */

/* Where a player's things stand, as the original has it: with the whole screen, with its upper or lower half, or with a quarter (above on the left and
   the right, below on the left and the right). From the left, and from the top. Its names begin with more S's the smaller the pictures are. */
typedef struct Layout {
    const char *small, *bump;       /* what the pictures of the place, the weapon and the letters of BUMP begin with */
    int rank[2], frame[2], bump_x[4], bump_y, weapon[2], lap[2], slash[2], clock[2], number[2], laps[2]; float clock_size, number_size, slash_size; int laps_font;
    Side side, lap_side; int box, skull;
    struct { int x, y; float size; int swells; } first, back;       /* from the middle of the screen, y up */
    int fatal; float fatal_size;                                    /* up from the middle of the player's part to its lower edge */
} Layout;
static const Layout layouts[7] = {
    {"", "", {13, 26}, {0, 0}, {525, 535, 551, 565}, 430, {517, 364}, {498, 58}, {573, 47}, {630, 35}, {561, 72}, {588, 73}, 0.85f, 0.7f, 0.75f, LAPS, RIGHT, RIGHT, 413, 395, {-225, 180, 1, 2}, {0, 150, 0.5f, 3}, -64, 1},
    {"SS", "", {1, 30}, {548, 201}, {557, 569, 582, 595}, 209, {509, 184}, {503, 61}, {580, 50}, {645, 40}, {571, 75}, {594, 76}, 0.75f, 0.8f, 0.75f, LAPS, RIGHT, RIGHT, 224, 206, {-225, 180, 0.7f, 2}, {-240, 100, 0.5f, 3}, -32, 0.5f},
    {"SS", "", {5, 236}, {548, 411}, {557, 569, 582, 595}, 419, {509, 394}, {503, 264}, {580, 253}, {645, 240}, {571, 278}, {594, 279}, 0.75f, 0.8f, 0.75f, LAPS, RIGHT, RIGHT, 224, 206, {-225, -50, 0.7f, 2}, {-240, -130, 0.5f, 3}, 0, 0.5f},
    {"SSS", "SSS", {21, 37}, {37, 205}, {46, 58, 71, 84}, 213, {1, 187}, {205, 35}, {275, 24}, {0, 0}, {268, 49}, {290, 49}, 0, 0.7f, 0.75f, SMALL, LEFT, MIDDLE, 228, 210, {-245, 185, 0.5f, 2}, {-160, 175, 0.5f, 4}, -32, 0.5f},
    {"SSS", "SSS", {554, 37}, {548, 205}, {557, 569, 582, 595}, 213, {512, 187}, {335, 35}, {405, 24}, {0, 0}, {398, 49}, {420, 49}, 0, 0.7f, 0.75f, SMALL, RIGHT, MIDDLE, 228, 210, {270, 185, 0.5f, 2}, {160, 175, 0.5f, 4}, -32, 0.5f},
    {"SSS", "SSS", {16, 241}, {37, 416}, {46, 58, 71, 84}, 424, {1, 398}, {205, 425}, {275, 414}, {0, 0}, {268, 439}, {290, 439}, 0, 0.7f, 0.75f, SMALL, LEFT, MIDDLE, 228, 210, {-245, -30, 0.5f, 2}, {-160, -40, 0.5f, 4}, 0, 0.5f},
    {"SSS", "SSS", {554, 241}, {548, 416}, {557, 569, 582, 595}, 424, {512, 398}, {335, 425}, {405, 414}, {0, 0}, {398, 439}, {420, 439}, 0, 0.7f, 0.75f, SMALL, RIGHT, MIDDLE, 228, 210, {270, -30, 0.5f, 2}, {160, -40, 0.5f, 4}, 0, 0.5f}};
static const int layout_of[MOTOR_VIEWS][MOTOR_VIEWS] = {{0}, {1, 2}, {1, 5, 6}, {3, 4, 5, 6}};

/* One player's part of the display. */
typedef struct Part {
    const Layout* at;
    int place;
    ScreenObj *rank, *lap, *slash, *frame, *bump[4], *weapon, *fatal[2];
    Line clock, laps, lap_now;
    uint32_t first_again, fatal_at;
    struct { Line name; int strength, x, y; } other[MOTOR_VIEWS];     /* who the kart ahead is */
    ScreenObj* koin; Line worth; int koin_for;          /* the last one taken */
} Part;
static struct {
    unsigned char* data; Member* m; unsigned int count;
    RwTexture* read[256];
    Letters font[FONTS];
    int shown, views;
    Part part[MOTOR_VIEWS];
    ScreenObj *line, *line_end, *digit[4], *dial, *needle;      /* these only with the whole screen */
    Line name[4];
    float turned;
    Sign sign[2 * MOTOR_VIEWS + 1]; ScreenObj* passing[3]; float passes; int leaves, last;
    uint32_t laps_seen;
    int ended;                  /* ticks since the race was over */
    const char* texts; int texts_size; const int* deaths; int death_ways;
    ScreenObj *box, *skull; Line message, boost; int message_for, flashes, rests; float flash; uint32_t message_again;
    ScreenObj *flag, *ring, *medal, *board, *head[8], *purse[KOIN_KINDS]; Line won, wins_word, mine, row[8], whose[MOTOR_VIEWS], sum[MOTOR_VIEWS][KOIN_KINDS];
} h;

static RwTexture* picture(const char* name) {
    for (unsigned int i = 0; i < h.count && i < 256; i++) if ((h.m[i].type & 0x3FFFFFFF) == 2 && !strcmp(member_name(h.data, h.m, h.count, i), name)) {
        if (h.read[i] == 0) h.read[i] = read_texture(h.data, h.m, i);
        return h.read[i];
    }
    return 0;
}
static void away(ScreenObj** o) { if (*o) { pull_screen_obj(*o); destroy_screen_obj(*o); *o = 0; } }
static ScreenObj* put(const char* name, float x, float y, float size, Side side, int priority) {        /* y: of its top, from the top */
    RwTexture* t = picture(name); ScreenObj* o = t ? load_2d_pfxobj_with_texture(OID, t, 0, priority) : 0;
    if (o == 0) return 0;
    o->flag_bits.scaled = 1; o->scale_x = size; o->scale_y = size * TALLER;
    o->x = (int)(x + over(side)); o->y = (int)((HIGH - y - o->pfx2d->tex_h + 16) * TALLER);
    return o;
}
static void shows(ScreenObj* o, int yes) { if (o) o->flag_bits.hidden = !yes; }

/* y is where its line stands, from the bottom; halign 0: x is its left end, 1: its middle, 2: its right end */
static void write_line(Line* l, int font, const char* text, float x, float y, float size, int halign, Side side, int priority) {
    if (h.font[font].font.face == 0 || (l->o && !strcmp(l->text, text))) return;
    if (l->o) { pull_string_obj(l->o); destroy_string_obj(l->o); }
    snprintf(l->text, sizeof l->text, "%s", text);
    l->o = create_wrapped_string(OID + 1, &h.font[font].font, l->text, (int)(x + over(side)), (int)(y * TALLER), 0, 0, halign, 2);
    if (l->o == 0) return;
    float m[16] = {size, 0, 0, 0, 0, size * TALLER, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    pfxfont_set_transform(&l->o->pfx, m);
    l->o->priority = priority; insert_2d_obj((ScreenObj*)l->o);
}

/* ---- Signs in the middle, which swell and shrink: how much with every tick, and for how long ---- */
static const struct { float by; int ticks; } swells[5][4] = {{{1.01f, 18}, {0.96f, 36}}, {{1.01f, 18}, {1, 120}}, {{1.15f, 9}, {0.9f, 9}}, {{1.1f, 10}, {1, -1}, {0.9f, 10}}, {{1.05f, 10}, {1, -1}, {0.9f, 10}}};
extern void motorsound_sign(int which);
enum { SIGN_GO = 4, SIGN_FIRST = 7, SIGN_BACK = 14 };
enum { SIGNS = 2 * MOTOR_VIEWS + 1 };
static const struct { const char* name; int priority; } signs[] = {
    [1] = {"COUNTDOWN3", 54}, {"COUNTDOWN2", 54}, {"COUNTDOWN1", 54}, {"COUNTDOWNGO", 54},
    [SIGN_FIRST] = {"FLAREY", 62}, [SIGN_BACK] = {"UTURN", 62}};
static const Layout* seen_by(int view) { return h.part[view].at; }
static int swells_of(const Sign* s) { return s->which == SIGN_FIRST ? seen_by(s->view)->first.swells : s->which == SIGN_BACK ? seen_by(s->view)->back.swells : 0; }
/* The middle of a player's part of the screen, from the left and from the bottom. */
static float middle_x(int view) { const float* p = motor_place_of(view); return (p[0] + p[2] / 2) * screen_width; }
static float middle_y(int view) { const float* p = motor_place_of(view); return (1 - p[1] - p[3] / 2) * HIGH; }
static void centre(Sign* s) {
    ScreenObj* o = s->o; const Layout* l = seen_by(s->view); float sx = s->size, x = screen_width / 2.0f, y = HIGH / 2;
    if (s->which == SIGN_FIRST) { x += l->first.x + (l->first.x < 0 ? over(LEFT) - over(MIDDLE) : over(RIGHT) - over(MIDDLE)); y += l->first.y; }
    if (s->which == SIGN_BACK) { x = l->back.x == 0 || h.views == 2 ? x + l->back.x : middle_x(s->view); y += l->back.y; }
    o->scale_x = sx; o->scale_y = sx * TALLER;
    o->x = (int)(x - (int)(o->pfx2d->tex_w / 2 * sx)); o->y = (int)((y - (int)(o->pfx2d->tex_h / 2 * sx)) * TALLER);
}
static void sign(int which, int view, uint32_t tick) {
    motorsound_sign(which);
    for (int i = 0; i < SIGNS; i++) if (h.sign[i].o == 0) {
        Sign* s = &h.sign[i]; RwTexture* t = picture(signs[which].name); if (t) s->o = load_2d_pfxobj_with_texture(OID, t, 0, signs[which].priority);
        if (s->o == 0) return;
        s->which = which; s->view = view; s->step = 0; s->size = which == SIGN_FIRST ? seen_by(view)->first.size : which == SIGN_BACK ? seen_by(view)->back.size : 1;
        s->until = tick + swells[swells_of(s)][0].ticks; s->o->flag_bits.scaled = 1; centre(s); return;
    }
}
static int move_signs(uint32_t tick) {      /* -> whether GO has just come up */
    int go = 0;
    for (int i = 0; i < SIGNS; i++) {
        Sign* s = &h.sign[i]; if (s->o == 0) continue;
        const int kind = swells_of(s); s->size *= swells[kind][s->step].by; centre(s);
        if (swells[kind][s->step].ticks < 0 || tick < s->until) continue;
        s->step++;
        if (s->step >= 4 || swells[kind][s->step].ticks == 0) { int next = s->which + 1; away(&s->o); if (next <= SIGN_GO) { sign(next, 0, tick); go = next == SIGN_GO; } }
        else s->until = tick + swells[kind][s->step].ticks;
    }
    return go;
}
static void end_sign(int which, int view, uint32_t tick) {
    for (int i = 0; i < SIGNS; i++) { Sign* s = &h.sign[i]; if (s->o && s->which == which && s->view == view && swells[swells_of(s)][s->step].ticks < 0) { s->step++; s->until = tick + swells[swells_of(s)][s->step].ticks; } }
}

/* The number of the lap goes past from right to left, on a chequered dragon. */
static void pass(int lap, int last) {
    char name[4] = {'L', (char)('0' + lap), 0};
    for (int i = 0; i < 3; i++) away(&h.passing[i]);
    h.passing[0] = put("DRGNCKR", 0, 0, 1, LEFT, 58); h.passing[1] = put("LLAP", 0, 0, 1, LEFT, 56); h.passing[2] = put(last ? "LFINAL" : name, 0, 0, 1, LEFT, 56);
    h.passes = (float)screen_width; h.last = last;
}
static void move_pass(void) {
    static const int at[2][4] = {{80, 13, 187, 18}, {90, -1, 90, 25}};
    if (h.passing[0] == 0) return;
    h.passes -= 20;
    if (h.passes <= -h.passing[0]->pfx2d->tex_w - 10) { for (int i = 0; i < 3; i++) away(&h.passing[i]); return; }
    int y = HIGH - 75 + 16;
    for (int i = 0; i < 3; i++) if (h.passing[i]) { h.passing[i]->x = (int)h.passes + (i ? at[h.last][2 * i - 2] : 0); h.passing[i]->y = (int)((y + (i ? at[h.last][2 * i - 1] : 0)) * TALLER); }
}

/* ---- The dial ---- */
static void turn_needle(float speed) {
    if (h.needle == 0) return;
    float to = fmaxf(-2.3561945f, fminf(2.3561945f, speed * 2.6179938f - 2.3561945f)), by = to - h.turned; h.turned += fmaxf(-0.1f, fminf(0.1f, by));
    Pfx2dObj* p = h.needle->pfx2d; float c = cosf(h.turned), s = sinf(h.turned), w = (float)p->tex_w, half = (float)(p->tex_w >> 1), high = (float)p->tex_h, x = 2 - half * c, y = half * s;
    p->verts[0].x = x; p->verts[0].y = y; p->verts[1].x = x + s * high; p->verts[1].y = y + c * high;
    p->verts[2].x = c * w + p->verts[1].x; p->verts[2].y = p->verts[1].y - s * w; p->verts[3].x = x + c * w; p->verts[3].y = y - s * w;
}
/* BUMP lights up letter by letter until the next lunge is ready. */
static void light_bump(Part* p, const MotorKind* d, const Race* r, const Kart* k) {
    uint32_t all = (uint32_t)(int)d->ram_time, each = all >> 2, from = k->ram_until - all;
    for (int i = 0; i < 4; i++) shows(p->bump[i], (!k->ramming && r->going) || (i < 3 && r->going && from + each * (i + 1) < r->tick));
}

/* ---- After the race: the winner's name on a flag, then the player's place on a ring, and everybody's on a board at the side ---- */
static void paint(Line* l, int red, int green, int blue, float alpha) {
    if (l->o == 0) return;
    for (PfxFontInstance* i = &l->o->pfx.instance0; i; i = i->next) { i->rgba[0] = red; i->rgba[1] = green; i->rgba[2] = blue; i->rgba[3] = (unsigned char)(255 * fmaxf(0, fminf(1, alpha))); }
}
static void seen(ScreenObj* o, float alpha) { set_screen_obj_alpha(o, fmaxf(0, fminf(1, alpha))); }
static void leave(ScreenObj** o) { if (*o) { (*o)->x += (*o)->x < screen_width / 2 ? -4 : 4; if ((*o)->x < -(*o)->pfx2d->tex_w * (*o)->scale_x - 20 || (*o)->x > screen_width + 20) away(o); } }
static void wipe(Line* l) { if (l->o) { pull_string_obj(l->o); destroy_string_obj(l->o); l->o = 0; } }
static void leave_line(Line* l) {
    if (l->o == 0) return;
    int by = l->o->x < screen_width / 2 ? -4 : 4; l->o->x += by; l->o->render_x += by;
    if (l->o->x < -200 || l->o->x > screen_width + 200) { pull_string_obj(l->o); destroy_string_obj(l->o); l->o = 0; }
}
/* ---- The koins, by the pictures that the rest of the game has for them ---- */
extern const char* ladder_koin_type_to_string(int type);
static ScreenObj* koin_picture(int kind, float x, float y, float size) {        /* its middle, in this file's numbers from the top */
    ScreenObj* o = load_named_2d_pfxobj_xy(0x10005, OID + 2, ladder_koin_type_to_string(kind), 0, 0, 0, 55); if (o == 0) return 0;
    o->flag_bits.scaled = 1; o->scale_x = size; o->scale_y = size * TALLER;
    o->x = (int)(x - o->pfx2d->tex_w * size / 2); o->y = (int)((HIGH - y - o->pfx2d->tex_h * size / 2) * TALLER); return o;
}
/* What was taken stands below the kart for a moment. */
static void koin_taken(int view, int kind, int worth) {
    enum { FOR = 80 }; Part* p = &h.part[view]; const float* s = motor_place_of(view); char text[16];
    float x = middle_x(view), y = HIGH * (s[1] + s[3] * 0.82f), size = h.views > 1 ? 0.8f : 1;
    away(&p->koin); wipe(&p->worth); p->koin = koin_picture(kind, x - 20 * size, y, size); p->koin_for = FOR;
    snprintf(text, sizeof text, "%d", worth); write_line(&p->worth, NAMES, text, x, HIGH - y - 7, 1, 0, LEFT, 54);
}
static void koin_fades(Part* p) {
    if (p->koin_for <= 0) return;
    float to = --p->koin_for / 20.0f; if (p->koin_for == 0) { away(&p->koin); wipe(&p->worth); return; }
    seen(p->koin, to); for (PfxFontInstance* i = p->worth.o ? &p->worth.o->pfx.instance0 : 0; i; i = i->next) i->rgba[3] = (unsigned char)(255 * fminf(1, to));
}
/* And after the race, what each player has got in all. */
static void purses(const Race* r, const char* const* names) {
    int any[KOIN_KINDS] = {0}, kinds = 0, rows = 0, row = 0; char text[16];
    for (int v = 0; v < r->views; v++) { int all = 0; for (int k = 0; k < KOIN_KINDS; k++) { int n = r->kart[r->eye[v].kart].won[k]; any[k] |= n; all |= n; } rows += all != 0; }
    for (int k = 0; k < KOIN_KINDS; k++) kinds += any[k] != 0;
    if (kinds == 0) return;
    float left = screen_width - 24 - 44.0f * kinds, top = HIGH - 20 - 22.0f * rows;
    for (int k = 0, at = 0; k < KOIN_KINDS; k++) if (any[k]) h.purse[k] = koin_picture(k, left + 44 * at++ + 22, top - 14, 0.8f);
    for (int v = 0; v < r->views; v++) {
        const Kart* k = &r->kart[r->eye[v].kart]; int all = 0, at = 0; for (int i = 0; i < KOIN_KINDS; i++) all |= k->won[i]; if (!all) continue;
        float y = HIGH - top - 22 * ++row + 4; if (r->views > 1) write_line(&h.whose[v], NAMES, names[r->eye[v].kart], left - 6, y, 1, 2, LEFT, 54);
        for (int i = 0; i < KOIN_KINDS; i++) if (any[i]) { at++; if (k->won[i]) { snprintf(text, sizeof text, "%d", k->won[i]); write_line(&h.sum[v][i], NAMES, text, left + 44 * at - 22, y, 1, 1, LEFT, 54); } }
    }
}

static void hush(void);
static void all_leave(void) {
    hush(); leave_line(&h.boost); leave(&h.line); leave(&h.line_end); leave(&h.dial); leave(&h.needle);
    for (int i = 0; i < 4; i++) { leave(&h.digit[i]); leave_line(&h.name[i]); }
    for (Part* p = h.part; p < h.part + h.views; p++) {
        away(&p->fatal[0]); away(&p->fatal[1]); p->fatal_at = 0; away(&p->koin); wipe(&p->worth); leave(&p->weapon); leave(&p->rank); leave(&p->lap); leave(&p->slash); leave(&p->frame);
        for (int i = 0; i < 4; i++) leave(&p->bump[i]);
        for (int i = 0; i < MOTOR_VIEWS; i++) wipe(&p->other[i].name);
        leave_line(&p->clock); leave_line(&p->laps); leave_line(&p->lap_now);
    }
}
static int ending(const Race* r, const char* const* names, const char* const* heads) {      /* -> whether it is all told */
    enum { GROWN = 20, TOLD = GROWN + 9 + 210, BOARD = 120 }; static const char* const place[8] = {"EOM_1", "EOM_2", "EOM_3", "EOM_4", "EOM_5", "EOM_6", "EOM_7", "EOM_8"};
    int t = h.ended++, me = r->eye[0].kart; char text[32];
    int flag_y, winner_y = HIGH - 61 + 16, wins_y = HIGH - 153 + 16;
    if (t == 0) {
        for (int i = 0; i < SIGNS; i++) away(&h.sign[i].o);
        for (int i = 0; i < 3; i++) away(&h.passing[i]);
        h.flag = put("EOM_FLAG", 190, 26, 1, MIDDLE, 60);
        if (h.flag && h.views > 1) { flag_y = HIGH / 2 - h.flag->pfx2d->tex_h / 2; winner_y = flag_y + 95; wins_y = flag_y - 5; }
        write_line(&h.won, WINS, names[r->winner], 320, winner_y, 1, 1, MIDDLE, 54); write_line(&h.wins_word, WINS, "WINS!", 320, wins_y, 1, 1, MIDDLE, 54);
        paint(&h.won, 192, 32, 32, 0); paint(&h.wins_word, 192, 32, 32, 0);
    }
    if (h.flag && t <= GROWN) {
        float size = fminf(1, 0.25f + 0.04f * t); Pfx2dObj* p = h.flag->pfx2d;
        h.flag->scale_x = size; h.flag->scale_y = size * TALLER;
        h.flag->x = (int)(190 + over(MIDDLE) + p->tex_w / 2.0f * (1 - size)); h.flag->y = (int)((HIGH - 26 - p->tex_h + 16 + p->tex_h / 2.0f * (1 - size)) * TALLER);
        if (h.views > 1) { h.flag->x = (int)(screen_width / 2.0f - p->tex_w / 2.0f * size); h.flag->y = (int)((HIGH / 2 - p->tex_h / 2.0f * size) * TALLER); }      /* over the players' own karts, in the middle */
    }
    if (t >= GROWN && t <= GROWN + 9) { paint(&h.won, 192, 32, 32, 0.12f * (t - GROWN)); paint(&h.wins_word, 192, 32, 32, 0.12f * (t - GROWN)); }
    if (t == TOLD && h.views == 1) {
        int at = 0; for (int i = 0; i < r->count; i++) if (r->order[i] == me) at = i;
        h.ring = put("EOM_RING", 257, 39, 1, MIDDLE, 59); h.medal = put(place[at], 260, 76, 1, MIDDLE, 58);
        write_line(&h.mine, WINS, names[me], 320, HIGH - 153 + 16, 1, 1, MIDDLE, 54);
    }
    if (t >= TOLD && t <= TOLD + 20) { float to = 0.05f * (t - TOLD); seen(h.ring, to); seen(h.medal, to); paint(&h.mine, 192, 32, 32, to); paint(&h.won, 192, 32, 32, 1 - to); paint(&h.wins_word, 192, 32, 32, 1 - to); if (h.views > 1 && h.flag) { seen(h.flag, 1 - to); if (to >= 1) away(&h.flag); } }
    if (t < BOARD) return 0;
    if (t == BOARD) purses(r, names);
    if (t == BOARD) { h.board = put("EOM_FBOX", 0, 423, 1, LEFT, 60); if (h.board) h.board->x = -h.board->pfx2d->tex_w; }
    if (h.board == 0) return t > BOARD + 400;
    if (h.board->x < 0) { h.board->x = (int)fminf(0, (float)h.board->x + 6); h.leaves = t; return 0; }
    if (h.board->scale_y < 277 * TALLER) { h.board->scale_y = fminf(277 * TALLER, h.board->scale_y + 6 * TALLER); h.leaves = t; return 0; }
    int since = t - h.leaves - 1, i = since / 20;
    if (i < r->count) {
        if (since % 20 == 0) {
            int k = r->order[i]; snprintf(text, sizeof text, "%d. %s", i + 1, names[k]); write_line(&h.row[i], ROWS, text, 50, (float)(HIGH - 181 + 16 - 32 * i), 1, 0, LEFT, 54);
            RwTexture* face = picture(heads[k]); if (face && (h.head[i] = load_2d_pfxobj_with_texture(OID, face, 0, 59))) { h.head[i]->flag_bits.scaled = 1; h.head[i]->scale_y = TALLER; h.head[i]->x = 0; h.head[i]->y = (int)((HIGH - 190 + 16 - 32 * i) * TALLER); }
        }
        paint(&h.row[i], 255, 255, 255, (since % 20) * 12 / 255.0f);
        if (since % 20 == 19) paint(&h.row[i], 255, 255, 255, 1);
    }
    return since >= 20 * r->count + 240;
}

/* ---- What is told: who did what to whom, that the weapon is ready, and FATALITY ---- */
static const char* told(int which) {        /* a text of the disc's */
    const char* t = h.texts; if (t == 0 || which < 0) return 0;
    while (which-- > 0 && t < h.texts + h.texts_size) t += strlen(t) + 1;
    return t < h.texts + h.texts_size && *t ? t : 0;
}
static void fill(char* out, int size, const char* form, const char* first, const char* second) {        /* the disc's %s and %d are filled with these, and with nothing else */
    int n = 0;
    for (; *form && n < size - 1; form++) {
        if (form[0] == '%' && (form[1] == 's' || form[1] == 'd')) { for (const char* c = first ? first : ""; *c && n < size - 1; c++) out[n++] = *c; first = second; form++; }
        else out[n++] = *form;
    }
    out[n] = 0;
}
static void hush(void) { away(&h.box); away(&h.skull); if (h.message.o) { pull_string_obj(h.message.o); destroy_string_obj(h.message.o); h.message.o = 0; } h.message_for = 0; }
static void message(const char* text, float time, int skull, int now, uint32_t tick) {
    if (!now && tick < h.message_again) return;
    hush(); h.message_again = tick + 30; h.message_for = (int)time;
    h.box = put("MSGBOX", 0, (float)seen_by(0)->box, 1, MIDDLE, 60); if (h.box == 0) return;
    write_line(&h.message, NAMES, text, 320, 0, 1, 1, MIDDLE, 55); StringObj* o = h.message.o; if (o == 0) { hush(); return; }
    int left = o->render_x, y = (int)(h.box->y + (h.box->pfx2d->tex_h - o->text_h + 10) * TALLER);
    o->render_y += y - o->y; o->y = y; h.box->x = left - 8; h.box->scale_x = (float)(o->text_w + 16) / h.box->pfx2d->tex_w;
    if (skull && (h.skull = put("MISKULL", 0, (float)seen_by(0)->skull, 1, MIDDLE, 60))) h.skull->x = left + 9 - h.skull->pfx2d->tex_w;
}
static void died(const Race* r, int kart, int how) {
    char who[24], text[80]; const char* form = h.deaths && how < h.death_ways ? told(h.deaths[how]) : 0; if (form == 0) return;
    char number[8]; snprintf(number, sizeof number, "%d", kart + 1); fill(who, sizeof who, told(7) ? told(7) : "%d", number, 0); fill(text, sizeof text, form, who, 0); message(text, 120, 1, 1, r->tick);
}
static void hit(const MotorWorld* w, const Race* r, int victim, int by, int weapon) {
    int mine = r->kart[victim].here == 0; if (mine && !r->kart[by].here) return;
    const MotorWeapon* m = &w->weapons[weapon]; const char *what = told(weapon ? m->kill_text : 44), *form = told(mine ? 42 : 43); if (what == 0 || form == 0) return;
    char number[8], who[24], text[80]; snprintf(number, sizeof number, "%d", (mine ? victim : by) + 1); fill(who, sizeof who, told(7) ? told(7) : "%d", number, 0);
    fill(text, sizeof text, form, mine ? what : who, mine ? who : what); message(text, weapon ? m->kill_time : 120, 0, 1, r->tick);
}
static void flash_boost(void) {         /* three times, and the last stays a second */
    if (h.boost.o == 0 || --h.rests > 0) return;
    h.flash += h.flashes & 1 ? -50 / 255.0f : 50 / 255.0f;
    if (h.flash >= 1 || h.flash <= 0) { h.flash = h.flash >= 1; h.flashes++; h.rests = h.flash == 0 ? 3 : h.flashes < 5 ? 5 : 60; }
    if (h.flashes > 5) { pull_string_obj(h.boost.o); destroy_string_obj(h.boost.o); h.boost.o = 0; return; }
    paint(&h.boost, 32, 192, 32, h.flash);
}
static ScreenObj* put_fatality(int view, const char* name) {
    RwTexture* t = arena_picture(name); ScreenObj* o = t ? load_2d_pfxobj_with_texture(OID, t, 0, 42) : 0; if (o == 0) return 0;
    const Layout* l = seen_by(view); o->flag_bits.scaled = 1; o->scale_x = l->fatal_size; o->scale_y = l->fatal_size * TALLER;
    o->x = (int)(middle_x(view) - 192 * l->fatal_size); o->y = (int)((middle_y(view) + l->fatal) * TALLER); return o;
}
static void tell(const MotorWorld* w, const Race* r) {       /* what concerns them all */
    char text[80];
    if (h.message_for > 0 && --h.message_for == 0) hush();
    flash_boost();
    for (int i = 0; i < r->said_count; i++) {
        const MotorSaid* m = &r->said[i];
        if (m->what == SAY_LAVA && m->how == 1) died(r, m->kart, 0); else if (m->what == SAY_DIES) died(r, m->kart, (int)m->how);
        if (m->what == SAY_HIT) { if (m->other == 0xFF) died(r, m->kart, 3); else hit(w, r, m->kart, m->other, (int)m->how); }
        if (m->what == SAY_RAM && m->how == 0) hit(w, r, m->other, m->kart, 0);
        if (!r->kart[m->kart].here) continue;
        if (m->what == SAY_PICK && m->other == 1) { const MotorWeapon* g = &w->weapons[w->kinds[m->kart]->u04]; if (told(g->text)) { snprintf(text, sizeof text, "%s", told(g->text)); message(text, g->text_time, 0, 0, r->tick); } }
        if (m->what == SAY_PICK && m->other == 0 && h.views == 1) { if (h.boost.o == 0) write_line(&h.boost, WINS, told(16) ? told(16) : "BOOST", 320, 405, 1, 1, MIDDLE, 57); h.flash = 0; h.flashes = h.rests = 0; paint(&h.boost, 32, 192, 32, 0); }
    }
}
static void tell_one(const MotorWorld* w, const Race* r, int view) {
    static const char* const icon[10] = {"PUBLADE", "PUPUKE", "PUCAGE", "PUBOMB", "PUFIRE", "PUKSHIELD", "PUMBLUR", "PUBOLT", "PUSPEAR", "PUSNOW"}; char name[16];
    Part* p = &h.part[view]; const Layout* l = p->at; int me = r->eye[view].kart; const Kart* k = &r->kart[me];
    if (p->weapon == 0 && k->kind < 10) { snprintf(name, sizeof name, "%s%s", l->small, icon[k->kind]); p->weapon = put(name, (float)l->weapon[0], (float)l->weapon[1], 1, l->side, h.views > 1 ? 57 : 59); }
    shows(p->weapon, k->armed);
    for (int i = 0; i < r->said_count; i++) if (r->said[i].kart == me) {
        const MotorSaid* m = &r->said[i];
        if (m->what == SAY_BURST || (m->what == SAY_LAVA && m->how == 2) || ((m->what == SAY_FLAT || m->what == SAY_SPLAT) && w->track->id != TRACK_MOTORTOWN)) p->fatal_at = r->tick + 40;
        if (m->what == SAY_AGAIN) { p->fatal_at = 0; away(&p->fatal[0]); away(&p->fatal[1]); }
        if (m->what == SAY_WRONG_WAY) sign(SIGN_BACK, view, r->tick);
        if (m->what == SAY_PICK && m->other == PICK_KOIN) koin_taken(view, (int)m->how % KOIN_KINDS, (int)m->how / KOIN_KINDS);
    }
    if (p->fatal_at && r->tick >= p->fatal_at) {
        p->fatal_at = 0; away(&p->fatal[0]); away(&p->fatal[1]); p->fatal[0] = put_fatality(view, "FATALITY_A"); p->fatal[1] = put_fatality(view, "FATALITY_B");
        if (p->fatal[0] && p->fatal[1]) p->fatal[1]->x = p->fatal[0]->x + (int)(p->fatal[0]->pfx2d->tex_w * l->fatal_size);
    }
}

/* Whose kart is ahead, written over it for the others who share the screen: it comes when the kart is near or about in the middle of their view. */
static void name_others(const MotorWorld* w, const Race* r, int view) {
    enum { STEP = 25, NEAR = 128 };
    Part* p = &h.part[view]; const Kart* me = &r->kart[r->eye[view].kart]; int parts = w->track->parts;
    for (int i = 0; i < r->views; i++) {
        const Kart* o = &r->kart[r->eye[i].kart]; int *strength = &p->other[i].strength; Line* l = &p->other[i].name; if (o == me) continue;
        int apart = (o->part_next - me->part_next + parts) % parts; float at[3] = {o->body.pos.x, o->body.pos.y + 1, o->body.pos.z}, x, y, dx = o->body.pos.x - me->body.pos.x, dz = o->body.pos.z - me->body.pos.z;
        float ahead = (dx * sinf(me->body.ang.y) + dz * cosf(me->body.ang.y)) * (me->looks_back ? -1 : 1);
        if (fabsf(ahead) < 0.001f) ahead = o > me ? 0 : -1;        /* side by side at the start: only the first of two sees the other's name there */
        if (!r->going || (apart > 1 && apart != parts - 1) || ahead < 0 || !motor_sees(view, at, &x, &y)) { *strength = 0; wipe(l); continue; }
        const float* s = motor_place_of(view); x *= screen_width; y *= HIGH;
        float wide = (h.views == 1 ? 150 : s[2] < 1 ? 75 : 150) * (float)screen_width / 640, high = h.views == 1 ? 220 : s[2] < 1 ? 55 : 110;
        float left = x - 45, up = y + 10;       /* measured at the end of the name, as in the original */
        int comes = dx * dx + dz * dz <= NEAR || (fabsf(left - middle_x(view)) <= wide && fabsf(up - middle_y(view)) <= high);
        *strength += comes ? STEP : -STEP; if (*strength > 255) *strength = 255; if (*strength <= 0) { *strength = 0; wipe(l); continue; }
        char number[8], text[24]; snprintf(number, sizeof number, "%d", r->eye[i].kart + 1); fill(text, sizeof text, told(7) ? told(7) : "PLAYER %d", number, 0);
        if (l->o == 0) write_line(l, NAMES, text, 0, 0, 1, 0, LEFT, 63);
        if (l->o == 0) continue;
        int tx = (int)(x - l->o->text_w / 2.0f), ty = (int)((y + 10) * TALLER);
        for (int j = 0; j < i; j++) if (p->other[j].name.o && abs(p->other[j].x - tx) < 90 && abs(p->other[j].y - ty) < 14) ty = p->other[j].y + 14;     /* the original has one other player and no names over each other */
        p->other[i].x = tx; p->other[i].y = ty; l->o->render_x += tx - l->o->x; l->o->x = tx; l->o->render_y += ty - l->o->y; l->o->y = ty;
        for (PfxFontInstance* f = &l->o->pfx.instance0; f; f = f->next) f->rgba[3] = (unsigned char)*strength;
    }
}

/* ---- All of it ---- */
void motorhud_load(unsigned char* file) {
    static const char* const fonts[FONTS][2] = {{"ERAS_20", "ERAS_20_MET"}, {"MADEINCHINA40", "MADEINCHINA40_MET"}, {"MADEINCHINA_24", "MADEINCHINA_24_MET"}, {"MADEINCHINA_35", "MADEINCHINA_35_MET"}, {"PLYRNAME_MULTILNG", "PLYRNAME_MULTILNG_MET"}, {"MADEINCHINA_22", "MADEINCHINA_22_MET"}, {"MADEINCHINA_RED_20", "MADEINCHINA_RED_20_MET"}};
    unsigned char *keep = asset_file, *of = 0;
    memset(&h, 0, sizeof h);
    asset_file = file;
    if (find_member("COUNTDOWN1", &of, &h.m, &h.count, 0)) h.data = of;
    unsigned int size = 0; h.texts = find_member("TEXTS", 0, 0, 0, &size); h.texts_size = (int)size;
    asset_file = keep; h.deaths = arena_block("MOTOR_DEATHS", &h.death_ways); h.death_ways /= 4;
    for (int f = 0; f < FONTS && h.data; f++) {
        h.font[f].font.face = picture(fonts[f][0]);
        for (unsigned int i = 0; i < h.count; i++) if (!strcmp(member_name(h.data, h.m, h.count, i), fonts[f][1])) h.font[f].font.metrics = (FontMetrics*)(h.data + h.m[i].offset);
        if (h.font[f].font.metrics == 0) h.font[f].font.face = 0;
    }
    h.turned = -2.3561945f; for (int i = 0; i < MOTOR_VIEWS; i++) { h.part[i].place = -1; h.part[i].at = &layouts[0]; }
}
RwTexture* motorhud_picture(const char* name) { return picture(name); }
int motorhud_count(const Race* r) {         /* "3". -> 0: there is nothing to show */
    static const char letter[4][6] = {"BUMPB", "BUMPU", "BUMPM", "BUMPP"}; char name[16];
    if (h.data == 0) return 0;
    h.shown = 1; h.views = r->views;
    if (h.views == 1) {
        h.line = put("PLACE", 0, 98, 1, LEFT, 60); if (h.line) h.line->scale_x = 144;
        h.line_end = put("PLACEF", 144, 98, 1, LEFT, 60);
        for (int i = 0; i < 4; i++) { static const int row[4][2] = {{25, 101}, {24, 118}, {22, 136}, {21, 154}}; snprintf(name, sizeof name, "PLACE%d", i + 1); h.digit[i] = put(name, (float)row[i][0], (float)row[i][1], 1, LEFT, 59); }
        h.dial = put("DIAL", 486, 332, 1, RIGHT, 60);
    }
    for (int v = 0; v < h.views; v++) {
        Part* p = &h.part[v]; const Layout* l = p->at = &layouts[layout_of[h.views - 1][v]];
        p->lap = put("SLAP", (float)l->lap[0], (float)l->lap[1], 1, l->lap_side, 56); p->slash = put("SLASH", (float)l->slash[0], (float)l->slash[1], l->slash_size, l->lap_side, 56);
        if (l->frame[0]) p->frame = put("SSBUMP", (float)l->frame[0], (float)l->frame[1], 1, l->side, 60);
        for (int i = 0; i < 4; i++) { snprintf(name, sizeof name, "%s%s", l->bump, letter[i]); p->bump[i] = put(name, (float)l->bump_x[i], (float)l->bump_y, 1, l->side, 61); shows(p->bump[i], 0); }
    }
    if (h.views == 1) h.needle = put("NEEDLE", 550, 395, 1, RIGHT, 59);
    if (h.needle) { h.needle->x -= h.needle->pfx2d->tex_w >> 1; h.needle->y += (int)(h.needle->pfx2d->tex_h * TALLER); turn_needle(0); }
    sign(1, 0, r->tick);
    return h.sign[0].o != 0;
}
static void step_one(const MotorWorld* w, const Race* r, int view) {
    Part* p = &h.part[view]; const Layout* l = p->at; int me = r->eye[view].kart; const Kart* k = &r->kart[me]; char text[32];
    snprintf(text, sizeof text, "%d", (k->lap < 0 ? 0 : k->lap < r->laps ? k->lap : r->laps - 1) + 1); write_line(&p->lap_now, LAP, text, (float)l->number[0], (float)(HIGH - l->number[1] + 16), l->number_size, 0, l->lap_side, 55);
    snprintf(text, sizeof text, "%d", r->laps); write_line(&p->laps, l->laps_font, text, (float)l->laps[0], (float)(HIGH - l->laps[1] + 16), 1, 0, l->lap_side, 55);
    koin_fades(p); light_bump(p, w->kinds[me], r, k); tell_one(w, r, view); name_others(w, r, view);
    if (r->going) {
        uint32_t t = r->tick - r->start;
        if (l->clock[0] && (t % 6 == 0 || p->clock.o == 0)) { snprintf(text, sizeof text, "%.2u:%.2u:%.2u", t / 3600 % 100, t / 60 % 60, t % 60); write_line(&p->clock, CLOCK, text, (float)l->clock[0], (float)(HIGH - l->clock[1]), l->clock_size, 2, RIGHT, 55); }
        if (p->place != k->place) {
            snprintf(text, sizeof text, "%sRANK_%d", l->small, k->place + 1); away(&p->rank); p->rank = put(text, (float)l->rank[0], (float)l->rank[1], 1, h.views > 1 && l->rank[0] > 320 ? RIGHT : LEFT, 59);
            if (p->place > k->place && k->place == 0 && r->tick >= p->first_again) { sign(SIGN_FIRST, view, r->tick); p->first_again = r->tick + 600; }
            p->place = k->place;
        }
    }
    if (!k->wrong_way) end_sign(SIGN_BACK, view, r->tick);
}
MotorSays motorhud_step(const MotorWorld* w, const Race* r, const char* const* names, const char* const* heads) {
    const Kart* k = &r->kart[r->eye[0].kart];
    if (!h.shown) return r->over ? HUD_END : HUD_NOTHING;
    if (r->over) { all_leave(); return ending(r, names, heads) ? HUD_END : HUD_NOTHING; }
    int go = move_signs(r->tick);
    tell(w, r);
    for (int i = 0; i < h.views; i++) step_one(w, r, i);
    if (h.views > 1) return go ? HUD_GO : HUD_NOTHING;
    turn_needle(k->speed);
    if (r->going && ((r->tick - r->start) % 6 == 0 || h.name[0].o == 0))
        for (int i = 0; i < 4 && i < r->count; i++) { static const int row[4][2] = {{25, 101}, {24, 118}, {22, 136}, {21, 154}}; write_line(&h.name[i], NAMES, names[r->order[i]], row[i][0] + 30, HIGH - row[i][1] + 1, 1, 0, LEFT, 56); }
    if (k->laps_seen != h.laps_seen) { h.laps_seen = k->laps_seen; if (k->lap >= 0 && k->lap < r->laps) pass(k->lap + 1, k->lap == r->laps - 1); }
    move_pass();
    return go ? HUD_GO : HUD_NOTHING;
}
