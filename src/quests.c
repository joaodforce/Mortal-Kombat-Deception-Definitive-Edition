/* The quests of Konquest, by realm: what people have asked of Shujinko, and what of it is done. The page opens from the pause menu and
   from the map. The game has no such list, but its scripts mark every quest they give as started and as done, and it has a line of
   text for nearly all of them. Both are read here and nothing is written, so quests from before this page existed are on it too. */
#include "game/game_info.h"
#include "game/konquest_items.h"
#include "game/konquest_pdata.h"
#include "game/konquest_save.h"
#include "game/menu.h"
#include "game/nbc.h"
#include "platform/display_metrics.h"
#include "runtime/asset.h"
#include "runtime/fonts.h"
#include "runtime/mk_cmdscript.h"
#include "scene.h"
#include "quests.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void sprite_add(int which, const RwTexture* texture, int from, int to, const SpriteVertex corners[4]);
extern void menu_sound(int sound);
extern int get_num_puis(void);

enum { EARTH, NETHER, CHAOS, OUTWORLD, ORDER, EDENIA, REALMS, YOUNG };       /* YOUNG: the Earthrealm of his youth, which he leaves for good */
enum { CLERIC = 114, CLERIC_CHEST = 621 };      /* the scripts call this one done when it is given; it is done when its chest is open */
enum { TEXTS = 0x40000, TEXT_FONT = 6 };
enum { STARTED = 2, DONE = 4 };         /* kinds of marks: get_konq_profile_value */
static const struct Quest { int realm, number, text; const char* ours; } quests[] = {
#include "quests.inc"
};
enum { QUESTS = sizeof quests / sizeof *quests, LINES = QUESTS * 4 + 8, LETTERS = 64 };
static const char* const names[REALMS] = {"EARTHREALM", "NETHERREALM", "CHAOSREALM", "OUTWORLD", "ORDERREALM", "EDENIA"};

/* The page, from the left and the top of the middle 640 */
enum { LEFT = 50, RIGHT = 590, TOP = 26, LIST = 112, END = 428, BOTTOM = 464, ROW = 19, APART = 7 };
enum { TITLE, WORDS, MORE };        /* MORE: a quest's further lines */
/* the letters that stand for the button that goes back: sprites.c */
#ifdef MKD_PS2
#define BACK_SIGN (pointer_usual_back() == PAD_1 ? '}' : pointer_usual_back() == PAD_4 ? '=' : '+')
#else
#define BACK_SIGN (pointer_usual_back() == PAD_1 ? '=' : pointer_usual_back() == PAD_4 ? '{' : '}')
#endif
static struct Line { int kind, state; char text[LETTERS + 32]; } lines[LINES];
static int open, over_map, closing, realm, first, count, found, whole, repeat;
static unsigned int before;

/* For tests: MKD_QUESTS=1 prints each page, 2 also makes up a state for every quest and leaves the save alone. */
static int made_up(const struct Quest* q) { const char* t = getenv("MKD_QUESTS"); return t && *t == '2' ? 1 + (q->number * 7 + q->text) % 4 : 0; }
static int done(const struct Quest* q) {
    if (made_up(q)) return made_up(q) == 2;
    if (!get_konq_profile_value(DONE, q->number)) return 0;
    return q->number != CLERIC || get_u8_bit(p1_profile_konquest->inventory_bits, get_num_puis(), CLERIC_CHEST);
}
static int met(const struct Quest* q) { return made_up(q) ? made_up(q) < 4 : get_konq_profile_value(STARTED, q->number) || get_konq_profile_value(DONE, q->number); }
static int lost(const struct Quest* q) { return q->realm == YOUNG && konquest_pdata->region_index != 1; }
static int in(const struct Quest* q, int r) { return q->realm == r || (q->realm == YOUNG && r == EARTH); }

static void add(int kind, int state, const char* text, int length) {
    if (count == LINES) return;
    lines[count].kind = kind; lines[count].state = state;
    snprintf(lines[count++].text, sizeof lines->text, "%.*s", length, text);
}
static float width(const char* text) {
    static PfxFontString s;
    PfxFontSlot* font = &font_table[TEXT_FONT].slot;
    if (font->face == 0) return 0;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    float w = s.width;
    pfxfont_string_cleanup(&s);
    return w;
}
/* one quest, over as many lines as it takes */
static void add_quest(int state, const char* text) {
    char line[LETTERS + 32];
    for (int kind = WORDS; *text; kind = MORE) {
        int fits = 0, i = 1;
        for (; i < LETTERS && text[i - 1]; i++) {
            if (text[i] != ' ' && text[i] != 0) continue;
            snprintf(line, sizeof line, "%.*s", i, text);
            if (fits && width(line) > RIGHT - LEFT - 74) break;
            fits = i;
        }
        if (fits == 0) fits = i;
        add(kind, state, text, fits);
        for (text += fits; *text == ' '; text++) {}
    }
}
/* what a line shows beside it, and the title of its group */
enum { GOING = 1, FINISHED, GONE };
static void show(int r) {
    static const char* const titles[] = {"", "ACTIVE", "FINISHED", "LEFT BEHIND IN YOUTH"};
    realm = r; first = count = found = whole = 0;
    for (int i = 0; i < QUESTS; i++) if (in(&quests[i], r)) { whole++; found += met(&quests[i]); }
    for (int state = GOING; state <= GONE; state++) {
        int any = 0;
        for (int i = 0; i < QUESTS; i++) {
            const struct Quest* q = &quests[i];
            if (!in(q, r) || !met(q) || (done(q) ? FINISHED : lost(q) ? GONE : GOING) != state) continue;
            if (!any++) { add(TITLE, state, titles[state], LETTERS); }
            const char* text = q->ours ? q->ours : get_string_by_id(TEXTS | q->text);
            add_quest(state, text ? text : "?");
        }
    }
    if (getenv("MKD_QUESTS")) {
        printf("quests %s %d of %d\n", names[r], found, whole);
        for (int i = 0; i < count; i++) printf("  %d %s\n", lines[i].state, lines[i].text);
    }
}

static int realm_of(int region) { static const int r[] = {EARTH, EARTH, EARTH, NETHER, CHAOS, OUTWORLD, ORDER, EDENIA, EARTH}; return r[region < 0 || region > 8 ? 0 : region]; }
int quests_up(void) { return open; }
void quests_shut(void) { open = 0; }
void quests_open(int region, int on_map) {
    if (region < 0) region = konquest_pdata->region_index;
    open = 1; over_map = on_map; closing = 0; before = ~0u; repeat = 0;
    show(realm_of(region));
}

static float above(int i) { return i == 0 ? 0 : lines[i].kind == TITLE ? 16 : lines[i].kind == WORDS ? APART : 0; }
static float tall(int from, int to) { float t = 0; for (int i = from; i < to; i++) t += (i > from ? above(i) : 0) + ROW; return t; }
/* The list moves by whole quests. The last place it goes to is the first from where all the rest is seen. */
static int next(int i, int way) { do i += way; while (i > 0 && i < count && lines[i].kind == MORE); return i; }
static int most(void) { int i = 0; while (i < count && tall(i, count) > END - LIST) i = next(i, 1); return i; }
static void scroll(int way) {
    int to = first;
    for (; way > 0 && to < most(); way--) to = next(to, 1);
    for (; way < 0 && to > 0; way++) to = next(to, -1);
    if (to != first) { first = to; menu_sound(0); }
}
static void turn(int way) { show((realm + REALMS + way) % REALMS); menu_sound(0); }

/* Every tick: takes the buttons while the page is up, and until the one that closed it is let go. */
void quests_step(unsigned int held[2]) {
    unsigned int now = held[0] | held[1], pressed = now & ~before;
    if (closing && !now) closing = 0;
    if (!open && !closing) return;
    before = now; held[0] = held[1] = 0;
    if (!open) return;
    if (!over_map && find_mkproc_pid(0x902B) == 0) { open = 0; return; }       /* the pause menu is gone */
    repeat = now & (PAD_UP | PAD_DOWN) ? repeat + 1 : 0;
    if (repeat > 24 && repeat % 5 == 0) pressed |= now & (PAD_UP | PAD_DOWN);
    if (pressed & (PAD_LEFT | PAD_STYLE)) turn(-1);
    else if (pressed & (PAD_RIGHT | PAD_THROW)) turn(1);
    else if (pressed & PAD_UP) scroll(-1);
    else if (pressed & PAD_DOWN) scroll(1);
    else if (pressed & (PAD_1 | PAD_2 | PAD_4 | PAD_START | PAD_ITEM)) { open = 0; closing = 1; menu_sound(0); }
}

/* The mouse, a finger or the wheel */
unsigned int quests_point(const Pointer* p) {
    float x = p->x * screen_width - (screen_width - 640) / 2, y = p->y * 480;
    if (p->back & 2) return PAD_2;
    if (p->wheel) scroll(p->wheel > 0 ? -2 : 2);
    if (!(p->choose & 2)) return 0;
    if (x < LEFT || x > RIGHT || y < TOP || y > BOTTOM) return PAD_2;
    if (y > END + 6) return PAD_2;
    if (y < LIST - 8) return x < (LEFT + RIGHT) / 2 ? PAD_LEFT : PAD_RIGHT;
    if (x > RIGHT - 40 && most()) scroll(y < (LIST + END) / 2 ? -5 : 5);
    return 0;
}

/* The top of Konquest's pause menu, from that menu's own pictures: a roof over each half with a strip between them, and the line
   that dips below the title. They stand to this frame as they stand to the menu's. Without them: a plain line. */
static void picture(const RwTexture* t, float l, float top, float r, float b, int side) {      /* l: where the picture's left side goes; side: only its left edge, drawn long */
    SpriteVertex v[4];
    const RwRaster* p = t->raster;
    float x[4] = {l, l, r, r}, y[4] = {b, top, top, b}, iu = 0.5f / p->unk0C, iv = 0.5f / p->unk10;
    memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) {
        v[i].pos[0] = (x[i] + (screen_width - 640) / 2) / screen_width; v[i].pos[1] = y[i] / screen_height;
        v[i].uv[0] = i < 2 || side ? iu : 1 - iu; v[i].uv[1] = i == 1 || i == 2 ? iv : 1 - iv;
        memset(v[i].color, 255, 4);
    }
    sprite_add(1, t, 5, 6, v);
}
static int roof(void) {
    enum { OUT = 25, WIDE = 128, HIGH = 32, UP = TOP - 20, BELT = TOP + 22 };
    int slot = get_pause_menu_ssh();
    const RwTexture *half = load_named_tga_from_slot(slot, "MC_FRAMEROOF"), *strip = load_named_tga_from_slot(slot, "MC_FRAMEBTM");
    const RwTexture *belt = load_named_tga_from_slot(slot, "MC_FRAMEBELT"), *dip = load_named_tga_from_slot(slot, "MC_FRAMEBELTMED");
    if (!half || !strip || !belt || !dip) return 0;
    float l = LEFT - OUT, r = RIGHT + OUT, middle = (LEFT + RIGHT) / 2;
    picture(strip, l + WIDE, UP + 10, r - WIDE, UP + 26, 0);
    picture(half, l + WIDE, UP, l, UP + HIGH, 0); picture(half, r - WIDE, UP, r, UP + HIGH, 0);
    /* the belt keeps its shape in the middle and is a straight line from there to the sides */
    picture(belt, LEFT, BELT, middle - 10 - WIDE, BELT + 16, 1); picture(belt, RIGHT, BELT, middle + 10 + WIDE, BELT + 16, 1);
    picture(belt, middle - 10 - WIDE, BELT, middle - 10, BELT + 16, 0); picture(belt, middle + 10 + WIDE, BELT, middle + 10, BELT + 16, 0);
    picture(dip, middle - 14, BELT + 9, middle, BELT + 17, 0); picture(dip, middle + 14, BELT + 9, middle, BELT + 17, 0);
    return 1;
}

static void shape(const float at[4][2], const unsigned char* c) {
    SpriteVertex v[4];
    memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) {
        v[i].pos[0] = (at[i][0] + (screen_width - 640) / 2) / screen_width; v[i].pos[1] = at[i][1] / screen_height;
        memcpy(v[i].color, c, 3); v[i].color[3] = 255;
    }
    sprite_add(1, 0, 5, 6, v);
}
static void box(float l, float t, float r, float b, const unsigned char* c) { const float at[4][2] = {{l, b}, {l, t}, {r, t}, {r, b}}; shape(at, c); }
/* its point, and how far its back is from it */
static void arrow(float x, float y, float wide, float high, const unsigned char* c) { const float at[4][2] = {{x, y}, {x, y}, {x + wide, y + high}, {x + wide, y - high}}; shape(at, c); }
static void words(const char* text, float x, float y, int middle, const unsigned char* colour) {
    static PfxFontString s;
    PfxFontSlot* font = &font_table[TEXT_FONT].slot;
    if (font->face == 0) return;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    for (PfxFontInstance* i = &s.instance0; i; i = i->next) memcpy(i->rgba, colour, 3);
    pfxfont_begin_render(); pfxfont_string_render(&s, middle ? x - s.width / 2 : x, screen_height - y); pfxfont_end_render();
    pfxfont_string_cleanup(&s);
}

void quests_draw(void) {
    static const unsigned char edge[3] = {95, 120, 118}, dark[3] = {15, 18, 18}, inner[3] = {60, 78, 77}, ground[3] = {22, 16, 12}, rule[3] = {80, 102, 100};
    static const unsigned char gold[3] = {214, 160, 40}, white[3] = {235, 235, 230}, grey[3] = {140, 150, 146}, dim[3] = {70, 74, 70};
    char text[64];
    float middle = (LEFT + RIGHT) / 2;
    if (!open || controls_shown()) return;
    native_menu_layer(1);
    box(LEFT - 5, TOP - 5, RIGHT + 5, BOTTOM + 5, edge); box(LEFT - 3, TOP - 3, RIGHT + 3, BOTTOM + 3, dark);
    box(LEFT - 1, TOP - 1, RIGHT + 1, BOTTOM + 1, inner); box(LEFT, TOP, RIGHT, BOTTOM, ground);
    if (!roof()) box(LEFT, TOP + 28, RIGHT, TOP + 30, rule);
    words("QUESTS", middle, TOP + 21, 1, gold);
    words(names[realm], middle, TOP + 56, 1, white);
    arrow(middle - 118, TOP + 49, 9, 8, gold); arrow(middle + 118, TOP + 49, -9, 8, gold);
    snprintf(text, sizeof text, "%d of %d found", found, whole);
    words(text, middle, TOP + 74, 1, grey);
    if (count == 0) words("Nobody here has asked you for anything yet.", middle, LIST + 120, 1, grey);
    float y = LIST;
    for (int i = first; i < count; i++) {
        const struct Line* l = &lines[i];
        const unsigned char* c = l->state == GOING ? white : grey;
        if (i > first) y += above(i);
        if (l->kind != MORE && y + tall(i, next(l->kind == TITLE ? i + 1 : i, 1)) > END) break;       /* never half a quest, nor a heading alone */
        if (l->kind == TITLE) words(l->text, LEFT + 18, y + 15, 0, l->state == GOING ? gold : grey);
        else words(l->text, LEFT + 40, y + 15, 0, c);
        if (l->kind == WORDS) {      /* a square, filled once it is done */
            float x = LEFT + 20, t = y + 4;
            box(x, t, x + 10, t + 10, l->state == GOING ? gold : l->state == FINISHED ? grey : dim);
            if (l->state != FINISHED) box(x + 2, t + 2, x + 8, t + 8, ground);
        }
        y += ROW;
    }
    if (most()) {
        float all = tall(0, count), high = END - LIST, part = high * high / all, at = LIST + (high - part) * first / most();
        box(RIGHT - 14, LIST, RIGHT - 10, END, dim); box(RIGHT - 14, at, RIGHT - 10, at + part, gold);
    }
    box(LEFT, END + 7, RIGHT, END + 8, rule);
    snprintf(text, sizeof text, "%c  Back", BACK_SIGN);
    words(text, LEFT + 20, BOTTOM - 7, 0, grey);
    native_menu_layer(0);
}
