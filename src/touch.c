/* See touch.h. Sizes are in points, which are about as large on every iPhone and iPad; so are thumbs. */
#include "touch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"

enum { FINGERS = 10, BUTTONS = 9 };
enum { FREE, ON_STICK, ON_BUTTONS, ON_CAMERA, ON_MENU, ON_PAUSE, ON_BACK, ON_COMPASS, ON_CALENDAR };
typedef struct Finger { SDL_FingerID id; int use; float x, y, from[2], moved; int button; } Finger;
typedef struct Button { int sign; unsigned int bit; float x, y, r; } Button;

static Finger fingers[FINGERS];
static float width = 1, height = 1, safe[4];       /* the window, and what its corners and the camera leave free: left, top, right, below */
static int layout, shown, skips, was_layout = -1, menu_shown;
static unsigned int tapped;             /* pressed since the last step, however briefly */
static bool running, was_shown;        /* was_shown: no gamepad was there when the buttons were last wanted */
static int weapon_for;                  /* steps for which picking up is still offered, so that the button does not flicker at the edge */
static int skipping;                     /* steps since skipping was asked for. The game only listens once somebody speaks, so it is told until the talk ends */
static float owed[2];                   /* how far the camera still has to follow the finger */
static float stick_at[2];               /* the middle of the stick; in Konquest it is where the thumb comes down */
static Pointer pointed; static float pointed_at[2]; static bool pointed_any; static float wheel_way;

static const float STICK = 72, KNOB = 32, SMALL = 26, LARGE = 29, PAUSE = 17;

/* The attack buttons lie as on the controller. Round them: pick up, style, throw and block. */
static int buttons(Button* b) {
    float right = width - SDL_max(safe[2] - 23, 16), below = height - (height > 600 ? 60 : 17);
    float x = right - 134, y = below - 98, gap = 55;
    int n = 0;
    if (skips && !skipping) b[n++] = (Button){SIGN_SKIP, 0, width - SDL_max(safe[2], 16) - SMALL, SDL_max(safe[1], 16) + SMALL, SMALL};
    if (!shown) return n;
    if (layout == TOUCH_KONQUEST) {      /* the map and meditating are behind the compass and the calendar, see on_display */
        b[n++] = (Button){SIGN_INTERACT, PAD_3, right - 36, below - 36, 36};
        b[n++] = (Button){SIGN_PUNCH, PAD_1, right - 118, below - 29, LARGE};
        b[n++] = (Button){SIGN_ITEMS, PAD_2, right - 36, below - 114, SMALL};
        b[n++] = (Button){SIGN_RUN, 0, SDL_max(safe[0] + 9, 40) + 2 * STICK + 30, height - (height > 600 ? 106 : 63), 20};       /* beside where the stick rests */
        return n;
    }
    if (layout == TOUCH_PUZZLE) {       /* beside the right board, or on an iPad below it. Up and down drop the pieces */
        b[n++] = (Button){SIGN_TURN_LEFT, PAD_3, right - 97, below - 38, LARGE};
        b[n++] = (Button){SIGN_TURN_RIGHT, PAD_4, right - 29, below - 38, LARGE};
        b[n++] = (Button){SIGN_SUPER, PAD_1, right - 63, below - 105, LARGE};
        return n;
    }
    b[n++] = (Button){SIGN_1, PAD_1, x - gap, y, LARGE}; b[n++] = (Button){SIGN_3, PAD_3, x, y + gap, LARGE}; b[n++] = (Button){SIGN_4, PAD_4, x + gap, y, LARGE};
    b[n++] = (Button){SIGN_2, PAD_2, x, y - gap, LARGE};
    b[n++] = (Button){SIGN_BLOCK, PAD_BLOCK, right - 33, below - 33, 33};
    b[n++] = (Button){SIGN_THROW, PAD_THROW, x - gap - 50, y + gap - 3, SMALL};
    b[n++] = (Button){SIGN_STYLE, PAD_STYLE, right - 33, y - gap - 7, SMALL};
    if (weapon_for) b[n++] = (Button){SIGN_PICK_UP, PAD_ITEM, x - gap - 50, y - gap + 3, SMALL};
    return n;
}
static void stick_home(void) { stick_at[0] = SDL_max(safe[0] + 9, 40) + STICK - (layout == TOUCH_PUZZLE ? 10 : 0); stick_at[1] = height - (height > 600 ? 158 : 115); }
static void pause_at(float at[2]) { at[0] = width / 2; at[1] = height - 32; }
static void back_at(float at[2]) { at[0] = SDL_max(safe[0], 16) + PAUSE; at[1] = SDL_max(safe[1], 16) + PAUSE + (layout == TOUCH_CHESS ? 44 : 0); }      /* there the player's name is in the corner */
static bool near(const Finger* f, const float at[2], float r) { return hypotf(f->x - at[0], f->y - at[1]) <= r; }

/* A thumb covers more than it points at, so a button takes what is a little beside it, and the nearest one wins. A finger may slide
   from one to the next. */
static int button_under(const Finger* f) {
    Button b[BUTTONS];
    int n = buttons(b), best = -1;
    float least = 16;
    for (int i = 0; i < n; i++) { float d = hypotf(f->x - b[i].x, f->y - b[i].y) - b[i].r; if (d < least) { least = d; best = i; } }
    return best < 0 ? -1 : b[best].sign;
}
static unsigned int bit_of(int sign) {
    Button b[BUTTONS];
    int n = buttons(b);
    for (int i = 0; i < n; i++) if (b[i].sign == sign) return b[i].bit;
    return 0;
}
static void enter(Finger* f) {
    int now = button_under(f);
    if (now == f->button) return;
    f->button = now;
    tapped |= bit_of(now);
}

static unsigned int directions(void) {
    for (int i = 0; i < FINGERS; i++) if (fingers[i].use == ON_STICK) {
        float x = fingers[i].x - stick_at[0], y = fingers[i].y - stick_at[1], ax = fabsf(x), ay = fabsf(y);
        unsigned int b = 0;
        if (hypotf(x, y) < 0.24f * STICK) return 0;
        if (ax > 0.5f * ay) b |= x > 0 ? PAD_RIGHT : PAD_LEFT;         /* the straight directions get 53 degrees each, the slanted ones 37 */
        if (ay > 0.5f * ax) b |= y > 0 ? PAD_DOWN : PAD_UP;
        return b;
    }
    return 0;
}

/* Konquest's compass opens the map, and its calendar lets time pass. Both are in the game's own picture, which is 480 high and lies in
   the middle of the window. */
static int on_display(const Finger* f) {
    extern int screen_width, screen_height;
    if (!shown || layout != TOUCH_KONQUEST || !konquest_display()) return FREE;
    float k = SDL_min(width / screen_width, height / screen_height), x = (f->x - width / 2) / k + screen_width / 2.0f, y = (f->y - height / 2) / k + screen_height / 2.0f;
    if (x < 156 && y < 168) return ON_COMPASS;
    return x > screen_width - 236 && y < 136 ? ON_CALENDAR : FREE;
}

static void down(Finger* f) {
    float at[2];
    f->from[0] = f->x; f->from[1] = f->y; f->moved = 0; f->button = -1;
    pause_at(at);
    if ((shown || layout == TOUCH_CHESS) && near(f, at, PAUSE + 14)) { f->use = ON_PAUSE; tapped |= PAD_START; return; }
    if (layout == TOUCH_MENU || layout == TOUCH_CHESS) {
        back_at(at);
        if (menu_shown && near(f, at, PAUSE + 14)) { f->use = ON_BACK; pointed.back = 2; pointed_any = true; return; }
        for (int i = 0; i < FINGERS; i++) if (fingers[i].use == ON_MENU) { f->use = FREE; return; }       /* one finger at a time */
        f->use = ON_MENU; wheel_way = 0;
        return;
    }
    if ((f->use = on_display(f)) != FREE) { tapped |= f->use == ON_COMPASS ? PAD_THROW : PAD_4; return; }
    if (button_under(f) >= 0) {
        f->use = ON_BUTTONS; enter(f);
        if (f->button == SIGN_RUN) running = !running;
        if (f->button == SIGN_SKIP) skipping = 1;
        return;
    }
    if (!shown) { f->use = FREE; return; }
    bool taken = false;
    for (int i = 0; i < FINGERS; i++) taken |= fingers[i].use == ON_STICK;
    if (!taken && f->x < width * 0.36f && f->y > height * 0.3f) {
        f->use = ON_STICK;
        if (layout == TOUCH_KONQUEST) { stick_at[0] = SDL_max(f->x, safe[0] + STICK / 2); stick_at[1] = f->y; } else stick_home();
        tapped |= directions();
        return;
    }
    f->use = layout == TOUCH_KONQUEST ? ON_CAMERA : ON_BUTTONS;
}
static void point_there(const Finger* f) { pointed_at[0] = f->x / width; pointed_at[1] = f->y / height; pointed.moved = 1; pointed_any = true; }
static void moved(Finger* f, float dx, float dy) {
    f->moved = SDL_max(f->moved, hypotf(f->x - f->from[0], f->y - f->from[1]));
    if (f->use == ON_BUTTONS && f->button != SIGN_RUN) enter(f);
    if (f->use == ON_STICK) tapped |= directions();
    if (f->use == ON_CAMERA) { owed[0] += dx; owed[1] += dy; }
    if (f->use == ON_MENU && f->moved > 12) {
        /* a stroke up or down goes through a list, one line for each 30 points; sideways it drags, such as a volume */
        if (pointed.choose & 1) { point_there(f); return; }
        if (fabsf(f->x - f->from[0]) > 1.5f * fabsf(f->y - f->from[1])) { Finger start = *f; start.x = f->from[0]; start.y = f->from[1]; point_there(&start); pointed.choose = 3; return; }
        wheel_way += dy;
        while (fabsf(wheel_way) >= 30) { pointed.wheel += wheel_way > 0 ? 1 : -1; wheel_way -= wheel_way > 0 ? 30 : -30; pointed_any = true; }
    }
}
static void up(Finger* f) {
    if (f->use == ON_MENU) { if (pointed.choose & 1) pointed.choose &= ~1; else if (f->moved <= 12) { point_there(f); pointed.choose = 2; } pointed_any = true; }
    if (f->use == ON_STICK && layout == TOUCH_KONQUEST) stick_home();
    f->use = FREE; f->id = 0;
}

static void measure(SDL_Window* w) {
    int x, y; SDL_Rect r;
    if (w == 0 || !SDL_GetWindowSize(w, &x, &y) || x <= 0 || y <= 0) return;
    bool other = width != x || height != y;
    width = x; height = y;
    if (SDL_GetWindowSafeArea(w, &r)) { safe[0] = r.x; safe[1] = r.y; safe[2] = x - r.x - r.w; safe[3] = y - r.y - r.h; }
    if (other) stick_home();
}

void touch_event(const SDL_Event* e, SDL_Window* w) {
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_WILL_ENTER_BACKGROUND) { for (int i = 0; i < FINGERS; i++) fingers[i].use = FREE, fingers[i].id = 0; tapped = 0; pointed.choose = 0; return; }
    if (e->type < SDL_EVENT_FINGER_DOWN || e->type > SDL_EVENT_FINGER_CANCELED) return;
    measure(w);
    Finger* f = 0;
    for (int i = 0; i < FINGERS; i++) if (fingers[i].id == e->tfinger.fingerID) f = &fingers[i];
    if (f == 0 && e->type == SDL_EVENT_FINGER_DOWN) for (int i = 0; i < FINGERS && f == 0; i++) if (fingers[i].id == 0) f = &fingers[i];
    if (f == 0) return;
    float x = e->tfinger.x * width, y = e->tfinger.y * height, dx = x - f->x, dy = y - f->y;
    f->x = x; f->y = y;
    if (e->type == SDL_EVENT_FINGER_DOWN) { f->id = e->tfinger.fingerID; down(f); }
    else if (e->type == SDL_EVENT_FINGER_MOTION) moved(f, dx, dy);
    else if (e->type == SDL_EVENT_FINGER_CANCELED) { f->moved = 1e6f; up(f); }
    else up(f);
}

void touch_step(int gamepad) {
    measure(SDL_GetKeyboardFocus());
    layout = touch_layout();
    weapon_for = layout != TOUCH_FIGHT ? 0 : weapon_near() ? 20 : SDL_max(weapon_for - 1, 0);
    menu_shown = (layout == TOUCH_MENU || layout == TOUCH_CHESS) && flow_place() != PLACE_TITLE && flow_place() != PLACE_KRYPT && !pointer_no_back();      /* the Krypt has its own sign for it */
    shown = !gamepad && (layout == TOUCH_FIGHT || layout == TOUCH_PUZZLE || layout == TOUCH_KONQUEST);
    if (gamepad) was_shown = false; else if (shown) was_shown = true;
    skips = !gamepad && layout == TOUCH_TALK && touch_skips();
    if (layout != TOUCH_TALK) skipping = 0;
    if (skipping) skipping++;
    static int steps; steps++;
    if (layout == was_layout) return;
    if (getenv("MKD_INPUT")) printf("touch: layout %d after %d steps\n", layout, steps);
    was_layout = layout;       /* a finger that is still down from before does nothing here */
    for (int i = 0; i < FINGERS; i++) if (fingers[i].use != ON_PAUSE) fingers[i].use = FREE;
    pointed.choose = 0; owed[0] = owed[1] = 0;
    if (layout != TOUCH_KONQUEST && layout != TOUCH_MENU && layout != TOUCH_TALK) running = false;
    stick_home();
}

unsigned int touch_buttons(void) {
    unsigned int b = tapped;
    tapped = 0;
    if (shown) b |= directions();
    if (skipping % 8 >= 2 && skipping % 8 <= 4) b |= PAD_3;
    for (int i = 0; i < FINGERS; i++) {
        if (fingers[i].use == ON_BUTTONS) b |= bit_of(fingers[i].button);
        if (fingers[i].use == ON_PAUSE) b |= PAD_START;
        if (fingers[i].use == ON_COMPASS) b |= PAD_THROW;
        if (fingers[i].use == ON_CALENDAR) b |= PAD_4;
        if (fingers[i].use == ON_STICK && running && layout == TOUCH_KONQUEST) b |= PAD_BLOCK;
    }
    return b;
}

/* Konquest is walked with a stick and looked round with another. The camera turns as fast as that one is pushed, so a stroke is
   turned into pushes that together lead as far. Below 0.4 the game takes a push for none. */
int touch_sticks(float left[2], float right[2]) {
    static const float WHOLE = 7;        /* points that a full push for one tick is worth */
    left[0] = left[1] = right[0] = right[1] = 0;
    if (!shown || layout != TOUCH_KONQUEST) return 0;
    for (int i = 0; i < FINGERS; i++) if (fingers[i].use == ON_STICK) {
        float x = (fingers[i].x - stick_at[0]) / STICK, y = (fingers[i].y - stick_at[1]) / STICK, far = hypotf(x, y), k = far > 1 ? 1 / far : 1;
        left[0] = x * k; left[1] = y * k;
    }
    for (int i = 0; i < 2; i++) {
        owed[i] = SDL_clamp(owed[i], -20 * WHOLE, 20 * WHOLE);
        float push = SDL_clamp(owed[i] / WHOLE, -1, 1);
        if (fabsf(push) < 0.4f) continue;
        right[i] = push; owed[i] -= push * WHOLE;
    }
    return 1;
}

int touch_menu(Pointer* mouse, float at[2]) {
    if (!pointed_any && !(pointed.choose & 1)) return 0;
    if (pointed.moved) { at[0] = pointed_at[0]; at[1] = pointed_at[1]; mouse->moved = 1; }
    mouse->choose = pointed.choose; mouse->back |= pointed.back; mouse->wheel += pointed.wheel;
    pointed.moved = pointed.back = pointed.wheel = 0; pointed.choose &= 1; pointed_any = false;
    return 1;
}

int touch_shown(void) { return shown || skips || (was_shown && (layout == TOUCH_TALK || layout == TOUCH_WATCH)); }        /* what makes room for the buttons stays where it is while they are hidden */
static void sign(TouchSign* to, int* n, int most, int which, float x, float y, float r, int pressed, float strength) {
    if (*n == most) return;
    float full = r + 2;        /* the line round it */
    TouchSign* s = &to[(*n)++];
    *s = (TouchSign){x - full, y - full, 2 * full, 2 * full, {0}, strength};
    touch_part(which, pressed, s->part);
}
int touch_signs(TouchSign* to, int most) {
    Button b[BUTTONS];
    int n = 0, count = buttons(b);
    float at[2], knob[2] = {stick_at[0], stick_at[1]};
    if (menu_shown) { back_at(at); sign(to, &n, most, SIGN_BACK, at[0], at[1], PAUSE, 0, 0.7f); }
    if (shown || layout == TOUCH_CHESS) { pause_at(at); sign(to, &n, most, SIGN_PAUSE, at[0], at[1], PAUSE, 0, 0.7f); }
    for (int i = 0; i < FINGERS; i++) if (fingers[i].use == ON_STICK) {
        float x = fingers[i].x - stick_at[0], y = fingers[i].y - stick_at[1], far = hypotf(x, y), most_far = STICK - KNOB + 12, k = far > most_far ? most_far / far : 1;
        knob[0] += x * k; knob[1] += y * k;
    }
    if (shown) sign(to, &n, most, SIGN_STICK, stick_at[0], stick_at[1], STICK, 0, 0.8f);
    if (shown) sign(to, &n, most, SIGN_KNOB, knob[0], knob[1], KNOB, 0, 0.8f);
    for (int i = 0; i < count; i++) {
        int pressed = b[i].sign == SIGN_RUN && running;
        for (int k = 0; k < FINGERS; k++) pressed |= fingers[k].use == ON_BUTTONS && fingers[k].button == b[i].sign && b[i].sign != SIGN_RUN;
        sign(to, &n, most, b[i].sign, b[i].x, b[i].y, b[i].r, pressed, pressed ? 1 : 0.8f);
    }
    return n;
}

/* For tests: tick:finger:x:y, one after the other with commas. The finger comes down there or moves there, in hundredths of the window
   from the top left; without x and y it is lifted. */
void touch_pretend(const char* list, int tick) {
    static int done = -1;
    static bool is_down[FINGERS];
    if (tick == done) return;
    for (int from = done, at, which, n; list && *list; list = strchr(list, ',') ? strchr(list, ',') + 1 : 0) {
        float x = 0, y = 0;
        if ((n = SDL_sscanf(list, "%d:%d:%f:%f", &at, &which, &x, &y)) < 2 || at <= from || at > tick || which < 1 || which > FINGERS) continue;
        SDL_Event e = {0};
        e.type = n < 4 ? SDL_EVENT_FINGER_UP : is_down[which - 1] ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_DOWN;
        is_down[which - 1] = n == 4;
        e.tfinger.fingerID = which; e.tfinger.x = x / 100; e.tfinger.y = y / 100;
        if (n < 4) for (int i = 0; i < FINGERS; i++) if (fingers[i].id == (SDL_FingerID)which) { e.tfinger.x = fingers[i].x / width; e.tfinger.y = fingers[i].y / height; }
        touch_event(&e, SDL_GetKeyboardFocus());
    }
    done = tick;
}
