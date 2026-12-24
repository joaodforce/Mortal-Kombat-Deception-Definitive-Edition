/* The controls page: what each button does, for the gamepads of both players and for the keyboard, shown with the pictures of the
   gamepad that is plugged in. It takes the place of the original's page for the controller, on that page's own background, and also
   comes up over a paused fight. While it is up, the game gets no buttons. input.c keeps what is chosen here. */
#include "libmkparticle/pfxfont.h"
#include "platform/display_metrics.h"
#include "runtime/fonts.h"
#include "input.h"
#include "scene.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const char* const does[KEY_DOES] = {"ATTACK 1", "ATTACK 2", "ATTACK 3", "ATTACK 4", "BLOCK", "CHANGE STYLE", "THROW", "PICK UP WEAPON",
    "UP", "DOWN", "LEFT", "RIGHT", "LOOK UP", "LOOK DOWN", "LOOK LEFT", "LOOK RIGHT"};
static const char* const tabs[SETS] = {"PLAYER 1", "PLAYER 2", "KEYBOARD"};
enum { LEFT = 60, RIGHT = 580, GAP = 20, TOP = 138, TAB_TOP = 66, FOOT = 436 };
enum { SHUT, SHOWN, LISTENS };
static int state, set, at, over_game, before, closing, own, behind;      /* at: a line, first the buttons, then the vibration, then the reset */

static int buttons(void) { return set == SET_KEYS ? KEY_DOES : PAD_DOES; }
static int vibrates(void) { return set != SET_KEYS; }
static int lines(void) { return buttons() + vibrates() + 1; }
static int is_reset(int i) { return i == lines() - 1; }
static int half(void) { return buttons() / 2; }
static float tall(void) { return set == SET_KEYS ? 29 : 44; }

int controls_shown(void) { return state != SHUT; }
void controls_gone(void) { state = SHUT; behind = 0; }      /* the original's page is gone, for whatever reason */
/* What of the original's page stays: its background. */
int controls_hides(const char* picture) { return behind && !own && strncmp(picture, "CONTROLLERLBACK", 15) != 0; }
void controls_open(int in_game) {
    if (state != SHUT) return;
    state = SHOWN; over_game = in_game; behind = !in_game; before = ~0; closing = 0; at = 0;
    set = input_look(0) == LOOK_KEYS ? SET_KEYS : SET_PAD_1;
}

/* Where a line is, for the picture and the mouse alike. */
static void place(int i, float* l, float* t, float* r, float* b) {
    float middle = (LEFT + RIGHT) / 2.0f, high = tall();
    if (i < buttons()) {
        *l = i < half() ? LEFT : middle + GAP / 2; *r = i < half() ? middle - GAP / 2 : RIGHT; *t = TOP + (i % half()) * high; *b = *t + high - 3;
        return;
    }
    *t = TOP + half() * high + 12; *b = *t + 27;
    if (!vibrates()) { *l = LEFT; *r = RIGHT; return; }
    *l = is_reset(i) ? middle + GAP / 2 : LEFT; *r = is_reset(i) ? RIGHT : middle - GAP / 2;
}
static void tab_place(int i, float* l, float* r) { float each = (RIGHT - LEFT - 80) / 3.0f; *l = LEFT + 40 + i * each; *r = *l + each - 6; }

static void turn(int way) { set = (set + SETS + way) % SETS; at = 0; }
static void choose(void) {
    if (at < buttons()) { state = LISTENS; input_listen(set); }
    else if (is_reset(at)) input_reset(set);
    else { input_set_vibration(set, !input_vibration(set)); if (input_vibration(set)) input_rumble(set, 10, 30); }
}

/* Every tick: takes the buttons while the page is up. */
unsigned int controls_step(unsigned int held) {
    if (closing) {          /* until the button is let go; then the original's page behind is told to go, too */
        if (held) return 0;
        closing = 0;
        return behind ? pointer_usual_back() : 0;
    }
    if (state == SHUT) return held;
    unsigned int pressed = held & ~before;
    float x, y, l, t, r, b;
    int click, back, moved = pointer_page(&x, &y, &click, &back);
    before = held;
    if (state == LISTENS) {
        int heard = input_heard();
        if (back) { input_listen(-1); heard = HEARD_CANCEL; }
        if (heard == HEARD_NOTHING) return 0;
        if (heard != HEARD_CANCEL) input_bind(set, at, heard);
        state = SHOWN; before = ~0;
        return 0;
    }
    int hit = -1, column = at < buttons() ? at / half() : is_reset(at) && vibrates(), row = at < buttons() ? at % half() : half();
    for (int i = 0; i < lines(); i++) { place(i, &l, &t, &r, &b); if (x >= l && x <= r && y >= t && y <= b) hit = i; }
    if ((moved || click) && hit >= 0) at = hit;
    if (click && hit >= 0) { choose(); return 0; }
    if (click) for (int i = 0; i < SETS; i++) { tab_place(i, &l, &r); if (x >= l && x <= r && y >= TAB_TOP - 6 && y <= TAB_TOP + 24) { set = i; at = 0; return 0; } }
    if (click && y >= FOOT - 8 && x > (LEFT + RIGHT) / 2) back = 1;

    if (pressed & (PAD_UP | PAD_DOWN)) row = (row + (pressed & PAD_UP ? half() : 1)) % (half() + 1);
    if (pressed & (PAD_LEFT | PAD_RIGHT)) column = !column;
    if (pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) at = row < half() ? column * half() + row : buttons() + (column && vibrates());
    if (pressed & PAD_STYLE) turn(-1);
    else if (pressed & PAD_THROW) turn(1);
    else if (back || pressed & pointer_usual_back()) {
        state = SHUT; closing = 1;
    }
    else if (pressed & PAD_3) choose();
    return 0;
}

/* ---- the picture ---- */
#define sign page_sign
#define words page_words

static void corner(SpriteVertex* v, float x, float y, float u, float w, const unsigned char c[4]) {
    memset(v, 0, sizeof *v);
    v->pos[0] = (x + (screen_width - 640) / 2) / screen_width; v->pos[1] = y / screen_height; v->uv[0] = u; v->uv[1] = w;
    v->box[2] = v->box[3] = 1;
    memcpy(v->color, c, 4);
}
static void box(float l, float t, float r, float b, int lit, int solid) {        /* lit as the sky behind the tower */
    unsigned char c[4] = {lit ? 38 : 0, lit ? 112 : 0, lit ? 92 : 0, (unsigned char)solid};
    SpriteVertex v[4];
    corner(&v[0], l, b, 0, 1, c); corner(&v[1], l, t, 0, 0, c); corner(&v[2], r, t, 1, 0, c); corner(&v[3], r, b, 1, 1, c);
    sprite_pixels(1, 0, 0, 0, 0x3300, 5, 6, v);
}
void page_sign(const unsigned char* picture, float x, float y, float size) {       /* its middle */
    static const unsigned char white[4] = {255, 255, 255, 255};
    SpriteVertex v[4];
    float h = size / 2;
    if (picture == 0) return;
    corner(&v[0], x - h, y + h, 0, 1, white); corner(&v[1], x - h, y - h, 0, 0, white); corner(&v[2], x + h, y - h, 1, 0, white); corner(&v[3], x + h, y + h, 1, 1, white);
    sprite_pixels(1, picture, BUTTON_SIDE, BUTTON_SIDE, 0x3300, 5, 6, v);
}
enum { LETTER = 11, PAUSE_LETTER = 5 };      /* half as high as a capital, in the menus' font and in the pause menu's smaller one */
/* side: 0 begins at x, 1 around x, 2 ends at x; y is the middle of the line. Gives the width. */
extern PfxFontSlot* pause_font(int which);
float page_words(const char* text, float x, float y, float size, int side, int shade) {
    static const int liked[] = {6, 5, 4, 3, 2, 1, 0, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    static PfxFontString s;
    PfxFontSlot* font = over_game ? pause_font(3) : 0;
    int letter = font ? PAUSE_LETTER : LETTER;
    if (font) size *= 1.35f;
    for (size_t i = 0; i < sizeof liked / sizeof *liked && font == 0; i++) if (font_table[liked[i]].slot.face && font_table[liked[i]].slot.metrics) font = &font_table[liked[i]].slot;
    if (font == 0) return 0;
    pfxfont_string_init(&s); pfxfont_string_set(&s, font, text, 0, 0);
    float (*m)[4] = (float (*)[4])s.transform->elements, wide = s.width * size;
    m[0][0] = m[1][1] = size;
    for (PfxFontInstance* i = &s.instance0; i; i = i->next) i->rgba[0] = i->rgba[1] = i->rgba[2] = (unsigned char)shade;
    pfxfont_begin_render(); pfxfont_string_render(&s, x - wide * side / 2, screen_height - (y + letter * size)); pfxfont_end_render();
    pfxfont_string_cleanup(&s);
    return wide;
}
/* A gamepad's name comes from its maker: in capitals, without what the font lacks, and not longer than the page. */
static void tidy(char* to, size_t room, const char* from) {
    size_t n = 0;
    for (; *from && n + 1 < room; from++) if (*from >= ' ' && *from < 127 && !strchr("[]{}|<>=+", *from)) to[n++] = *from >= 'a' && *from <= 'z' ? *from - 32 : *from;
    to[n] = 0;
}

void controls_draw(void) {
    float l, t, r, b;
    char name[48];
    if (state == SHUT) return;
    own = 1;
    native_menu_layer(1);
    if (over_game) { sprites_clear(1); box(-400, 0, 1040, 480, 0, 215); }
    words("CONTROLS", 320, 38, 1.3f, 1, 255);
    sign(input_sign(0, PAD_STYLE, 0), LEFT + 14, TAB_TOP + 9, 34); sign(input_sign(0, PAD_THROW, 0), RIGHT - 14, TAB_TOP + 9, 34);
    for (int i = 0; i < SETS; i++) {
        tab_place(i, &l, &r);
        box(l, TAB_TOP - 6, r, TAB_TOP + 24, i == set, i == set ? 190 : 120);
        words(tabs[i], (l + r) / 2, TAB_TOP + 9, 0.9f, 1, i == set ? 255 : 130);
    }
    const char* pad = set == SET_KEYS ? 0 : input_pad_name(set);
    if (pad) tidy(name, sizeof name, pad);
    if (state == LISTENS) { snprintf(name, sizeof name, "PRESS THE %s FOR %s", set == SET_KEYS ? "KEY" : "BUTTON", does[at]); words(name, 320, 116, 0.75f, 1, 255); }
    else words(set == SET_KEYS ? "ONE PLAYER CAN USE THE KEYBOARD" : pad ? name : set == SET_PAD_2 ? "PRESS START ON A SECOND CONTROLLER TO JOIN A FIGHT" : "NO CONTROLLER CONNECTED", 320, 116, 0.75f, 1, 170);
    for (int i = 0; i < lines(); i++) {
        int lit = i == at, waits = lit && state == LISTENS;
        place(i, &l, &t, &r, &b);
        float y = (t + b) / 2;
        box(l, t, r, b, lit, lit ? 190 : 130);
        if (i >= buttons()) {
            if (is_reset(i)) words("RESET TO DEFAULTS", (l + r) / 2, y, 0.85f, 1, lit ? 255 : input_usual(set) ? 90 : 170);
            else { words("VIBRATION", l + 12, y, 0.85f, 0, lit ? 255 : 170); words(input_vibration(set) ? "ON" : "OFF", r - 12, y, 0.85f, 2, lit ? 255 : 170); }
            continue;
        }
        words(does[i], l + 12, y, 0.85f, 0, lit ? 255 : 170);
        if (waits) words("?", r - 22, y, 1, 1, 255);
        else sign(input_picture(set, input_bound(set, i)), r - 22, y, set == SET_KEYS ? 25 : 34);
    }
    if (state == LISTENS) {
        sign(set == SET_KEYS ? input_sign(0, pointer_usual_back(), 0) : input_picture(set, CONTROL_START), 280, FOOT + 8, 26); words("CANCEL", 300, FOOT + 8, 0.85f, 0, 200);
    } else {
        sign(input_sign(0, PAD_3, 0), 190, FOOT + 8, 26); words("CHANGE", 210, FOOT + 8, 0.85f, 0, 200);
        sign(input_sign(0, pointer_usual_back(), 0), 380, FOOT + 8, 26); words("BACK", 400, FOOT + 8, 0.85f, 0, 200);
    }
    native_menu_layer(0);
    own = 0;
}
