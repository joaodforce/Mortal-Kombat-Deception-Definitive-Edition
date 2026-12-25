/* What the players press. Every device belongs to player one until a second player joins from another one: with Start in a fight
   against the computer, with any button on a select screen that waits for a second player. The keyboard is one player's.
   In play the buttons do what the players chose on the controls page (controls.c). In menus they always do the same, so that no
   choice there can lock anybody out. The game itself keeps the original controller's buttons and never learns of any of this,
   which also keeps two computers in step online. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "input.h"
#include "input_host.h"
#include "savefile.h"
#include "scene.h"

enum { MOST_PADS = 8, STICK = 16000, TRIGGER = 8000, IDLE = 120 };
static const unsigned int bits[KEY_DOES] = {PAD_1, PAD_2, PAD_3, PAD_4, PAD_BLOCK, PAD_STYLE, PAD_THROW, PAD_ITEM, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT,
    PAD_LOOK_UP, PAD_LOOK_DOWN, PAD_LOOK_LEFT, PAD_LOOK_RIGHT};
static const int usual_pad[PAD_DOES] = {CONTROL_WEST, CONTROL_NORTH, CONTROL_SOUTH, CONTROL_EAST, CONTROL_R2, CONTROL_L1, CONTROL_R1, CONTROL_L2};
/* the keys of Mortal Kombat 9 on the PC; its key to change partners picks up weapons here */
static const int usual_keys[KEY_DOES] = {SDL_SCANCODE_T, SDL_SCANCODE_U, SDL_SCANCODE_G, SDL_SCANCODE_J, SDL_SCANCODE_SPACE, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_TAB,
    SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_R, SDL_SCANCODE_F, SDL_SCANCODE_Q, SDL_SCANCODE_E};

/* the usual keys of the first version of the controls page */
static const int first_keys[PAD_DOES] = {SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_SPACE, SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_Y};

/* ---- what the players chose, kept on this device alone: another one has other gamepads ---- */

static struct Chosen { char mark[4]; Sint32 bound[SETS][KEY_DOES], still[2]; } chosen;
static int ready;
static void usual(int set) { for (int i = 0; i < KEY_DOES; i++) chosen.bound[set][i] = set == SET_KEYS ? usual_keys[i] : i < PAD_DOES ? usual_pad[i] : -1; }
static int good(const struct Chosen* c) {
    if (memcmp(c->mark, "MKC1", 4)) return 0;
    for (int s = 0; s < SETS; s++) for (int i = 0; i < (s == SET_KEYS ? KEY_DOES : PAD_DOES); i++) {
        if (c->bound[s][i] < 0 || c->bound[s][i] >= (s == SET_KEYS ? SDL_SCANCODE_COUNT : CONTROLS)) return 0;
        for (int k = 0; k < i; k++) if (c->bound[s][k] == c->bound[s][i]) return 0;
    }
    return 1;
}
static void prepare(void) {
    size_t n = 0;
    if (ready) return;
    ready = 1;
    struct Chosen* kept = save_beside_read("controls", &n);
    if (kept && n == sizeof chosen && good(kept)) {
        chosen = *kept;
        int same = 1;           /* nobody chose these: they were only saved along with something else */
        for (int i = 0; i < KEY_DOES; i++) same &= chosen.bound[SET_KEYS][i] == (i < PAD_DOES ? first_keys[i] : usual_keys[i]);
        if (same) usual(SET_KEYS);
    }
    else { memcpy(chosen.mark, "MKC1", 4); for (int s = 0; s < SETS; s++) usual(s); }
    SDL_free(kept);
}
static void keep(void) { save_beside_write("controls", &chosen, sizeof chosen); }

int input_bound(int set, int what) { prepare(); return chosen.bound[set][what]; }
void input_bind(int set, int what, int control) {
    prepare();
    for (int i = 0; i < KEY_DOES; i++) if (chosen.bound[set][i] == control) chosen.bound[set][i] = chosen.bound[set][what];
    chosen.bound[set][what] = control;
    keep();
}
void input_reset(int set) { prepare(); usual(set); keep(); }
int input_usual(int set) { prepare(); for (int i = 0; i < (set == SET_KEYS ? KEY_DOES : PAD_DOES); i++) if (chosen.bound[set][i] != (set == SET_KEYS ? usual_keys[i] : usual_pad[i])) return 0; return 1; }
int input_vibration(int player) { prepare(); return !chosen.still[player]; }
void input_set_vibration(int player, int on) { prepare(); chosen.still[player] = !on; keep(); }

/* ---- the devices ---- */

enum { KEYBOARD = MOST_PADS, REMOTE, TOUCH, DEVICES };
typedef struct Device {
    int here, player, look;
    SDL_Gamepad* pad;
    Uint32 down, tapped;                    /* by CONTROL_: held now, and pressed since the last step, however briefly */
    unsigned int means[CONTROLS];           /* what a held button was when it went down; it stays that until it is let go */
    int pressed, started;                   /* in this step: anything new, and Start */
} Device;
static Device device[DEVICES] = {[KEYBOARD] = {1, 0, LOOK_KEYS}};
static bool key_down[SDL_SCANCODE_COUNT], key_tapped[SDL_SCANCODE_COUNT];
static unsigned int key_means[SDL_SCANCODE_COUNT];
enum { SEATS = 4 };                         /* the third and the fourth only in Motor Kombat; their buttons do what the second player's do */
static int current[SEATS] = {-1, -1, -1, -1};           /* what each player used last */
static Uint64 current_at[SEATS], steps;         /* counted in steps of the game, 60 a second */
static int listening = -1, heard = HEARD_NOTHING, lost;

SDL_Gamepad* input_remote(void) { return device[REMOTE].pad; }
int input_pads(void) { int n = 0; for (int i = 0; i < MOST_PADS; i++) n += device[i].here; return n; }
int input_seats(void) { if (SDL_getenv("MKD_SEATS")) return SDL_atoi(SDL_getenv("MKD_SEATS")); int n = input_pads() + !!device[KEYBOARD].here; return n > SEATS ? SEATS : n; }
int input_gone(int player) { return current[player] < 0 && input_pads() > 0; }       /* he had one, and others are there */
int input_lost(void) { int was = lost; lost = 0; return was; }

/* MKD_PAD_LOOK=playstation, xbox or nintendo says it for a gamepad that is taken for another. */
static int look_of(SDL_Gamepad* g) {
    const char* said = SDL_getenv("MKD_PAD_LOOK");
    if (said) return *said == 'p' ? LOOK_PLAYSTATION : *said == 'n' ? LOOK_NINTENDO : LOOK_XBOX;
    switch (SDL_GetGamepadType(g)) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return LOOK_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return LOOK_NINTENDO;
    case SDL_GAMEPAD_TYPE_XBOX360: case SDL_GAMEPAD_TYPE_XBOXONE: return LOOK_XBOX;
    default: break;
    }
    /* another maker's: what is written on its lower button, if the system knows; most are like the Xbox's */
    SDL_GamepadButtonLabel l = SDL_GetGamepadButtonLabel(g, SDL_GAMEPAD_BUTTON_SOUTH);
    return l == SDL_GAMEPAD_BUTTON_LABEL_CROSS ? LOOK_PLAYSTATION : l == SDL_GAMEPAD_BUTTON_LABEL_B ? LOOK_NINTENDO : LOOK_XBOX;
}

static const struct { SDL_GamepadButton button; int control; } places[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, CONTROL_SOUTH}, {SDL_GAMEPAD_BUTTON_EAST, CONTROL_EAST}, {SDL_GAMEPAD_BUTTON_WEST, CONTROL_WEST}, {SDL_GAMEPAD_BUTTON_NORTH, CONTROL_NORTH},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, CONTROL_L1}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, CONTROL_R1}, {SDL_GAMEPAD_BUTTON_LEFT_STICK, CONTROL_L3}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK, CONTROL_R3},
    {SDL_GAMEPAD_BUTTON_START, CONTROL_START}, {SDL_GAMEPAD_BUTTON_BACK, CONTROL_SELECT}, {SDL_GAMEPAD_BUTTON_DPAD_UP, CONTROL_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, CONTROL_DOWN},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, CONTROL_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, CONTROL_RIGHT}, {SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, CONTROL_P1}, {SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, CONTROL_P2},
    {SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, CONTROL_P3}, {SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, CONTROL_P4}, {SDL_GAMEPAD_BUTTON_TOUCHPAD, CONTROL_TOUCHPAD}};
static Uint32 held_on(SDL_Gamepad* g) {
    Uint32 d = 0;
    for (size_t i = 0; i < SDL_arraysize(places); i++) if (SDL_GetGamepadButton(g, places[i].button)) d |= 1u << places[i].control;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > TRIGGER) d |= 1u << CONTROL_R2;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > TRIGGER) d |= 1u << CONTROL_L2;
    int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
    if (x > STICK) d |= 1u << CONTROL_RIGHT; if (x < -STICK) d |= 1u << CONTROL_LEFT;
    if (y > STICK) d |= 1u << CONTROL_DOWN; if (y < -STICK) d |= 1u << CONTROL_UP;
    return d;
}

/* The Apple TV's remote counts as a very small gamepad. */
static int is_remote(SDL_Gamepad* g) { return !SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) && !SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_START); }

/* Windows asks about Sticky Keys when Shift is pressed five times, which changing styles does all the time. The question is off while the
   game has the keyboard, as Microsoft advises games; the setting is put back afterwards and never saved. Who uses Sticky Keys keeps them.
   A note beside the saves tells the next start to put it back, if the game was killed in between. */
static void sticky_question(int ask) {
#ifdef _WIN32
    static STICKYKEYS before; static int off;
    if (ask == !off) return;
    if (!ask) {
        size_t n = 0;
        DWORD* left = save_beside_read("sticky", &n);
        before.cbSize = sizeof before;
        if (left && n == sizeof *left && *left && SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof before, &before, 0) && !(before.dwFlags & (SKF_HOTKEYACTIVE | SKF_STICKYKEYSON))) {
            before.dwFlags = *left;
            SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof before, &before, 0);
        }
        SDL_free(left);
        if (!SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof before, &before, 0) || (before.dwFlags & SKF_STICKYKEYSON) || !(before.dwFlags & SKF_HOTKEYACTIVE)) return;
        STICKYKEYS quiet = before;
        quiet.dwFlags &= ~(DWORD)(SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY);
        save_beside_write("sticky", &before.dwFlags, sizeof before.dwFlags);
        off = SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof quiet, &quiet, 0) != 0;
    } else { SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof before, &before, 0); off = 0; DWORD none = 0; save_beside_write("sticky", &none, sizeof none); }
    if (SDL_getenv("MKD_INPUT")) fprintf(stderr, "sticky keys: %s\n", off ? "no question" : "as before");
#else
    (void)ask;
#endif
}
static void sticky_back(void) { sticky_question(1); }

void input_event(const SDL_Event* e, int on_tv) {
    if (e->type == SDL_EVENT_WINDOW_FOCUS_GAINED) { static int told; if (!told++) atexit(sticky_back); sticky_question(0); }
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) sticky_question(1);
    if (e->type == SDL_EVENT_KEY_DOWN || e->type == SDL_EVENT_KEY_UP) {
        if (e->key.scancode <= 0 || e->key.scancode >= SDL_SCANCODE_COUNT) return;
        key_down[e->key.scancode] = e->type == SDL_EVENT_KEY_DOWN;
        if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) key_tapped[e->key.scancode] = true;
    }
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) memset(key_down, 0, sizeof key_down);
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        for (int i = 0; i < MOST_PADS; i++) if (device[i].pad && SDL_GetGamepadID(device[i].pad) == e->gbutton.which)
            for (size_t k = 0; k < SDL_arraysize(places); k++) if (places[k].button == e->gbutton.button) device[i].tapped |= 1u << places[k].control;
    if (e->type == SDL_EVENT_GAMEPAD_ADDED) {
        SDL_Gamepad* g = SDL_OpenGamepad(e->gdevice.which);
        if (g == 0) return;
        for (int i = 0; i < DEVICES; i++) if (device[i].pad == g) { SDL_CloseGamepad(g); return; }        /* told of twice */
        int at = 0;
        if (on_tv && is_remote(g)) at = REMOTE; else while (at < MOST_PADS && device[at].here) at++;
        if (at == MOST_PADS || device[at].here) { SDL_CloseGamepad(g); return; }
        device[at] = (Device){1, 0, at == REMOTE ? LOOK_REMOTE : look_of(g), g};
        if (SDL_getenv("MKD_INPUT")) fprintf(stderr, "gamepad %d: %s, type %d, look %d\n", at, SDL_GetGamepadName(g), SDL_GetGamepadType(g), device[at].look);
    }
    if (e->type == SDL_EVENT_GAMEPAD_REMOVED) for (int i = 0; i < DEVICES; i++) if (device[i].pad && SDL_GetGamepadID(device[i].pad) == e->gdevice.which) {
        SDL_CloseGamepad(device[i].pad);
        for (int p = 0; p < SEATS; p++) if (current[p] == i) { current[p] = -1; lost = 1; }
        device[i] = (Device){0};
    }
}

/* ---- what the buttons mean ---- */

/* In menus. On the Xbox's and Nintendo's gamepads the button that goes back is where their own menus have it. */
static unsigned int menu_pad(int look, int control) {
    unsigned int back = pointer_usual_back();
    static const unsigned int usual[CONTROLS] = {PAD_3, PAD_4, PAD_1, PAD_2, PAD_STYLE, PAD_THROW, PAD_ITEM, PAD_BLOCK, 0, 0, PAD_START, 0, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT};
    unsigned int b = usual[control];
    if (look == LOOK_XBOX) return control == CONTROL_EAST ? back : b == back ? PAD_4 : b;
    if (look == LOOK_NINTENDO) return control == CONTROL_EAST ? PAD_3 : control == CONTROL_SOUTH ? back : b == back ? PAD_4 : b;
    return b;
}
static const struct { SDL_Scancode key; unsigned int bit; } menu_keys[] = {       /* the first of each is the one shown */
    {SDL_SCANCODE_T, PAD_1}, {SDL_SCANCODE_U, PAD_2}, {SDL_SCANCODE_J, PAD_4}, {SDL_SCANCODE_LSHIFT, PAD_STYLE}, {SDL_SCANCODE_LCTRL, PAD_THROW}, {SDL_SCANCODE_TAB, PAD_ITEM}, {SDL_SCANCODE_H, PAD_BLOCK},
    {SDL_SCANCODE_SPACE, PAD_START}, {SDL_SCANCODE_G, PAD_3},
    {SDL_SCANCODE_UP, PAD_UP}, {SDL_SCANCODE_DOWN, PAD_DOWN}, {SDL_SCANCODE_LEFT, PAD_LEFT}, {SDL_SCANCODE_RIGHT, PAD_RIGHT},
    {SDL_SCANCODE_W, PAD_UP}, {SDL_SCANCODE_S, PAD_DOWN}, {SDL_SCANCODE_A, PAD_LEFT}, {SDL_SCANCODE_D, PAD_RIGHT}};
static int is_enter(int k) { return k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER; }
static unsigned int key_meaning(int k, int menu) {
    if (menu) {
        if (is_enter(k)) return pointer_main();
        if (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_BACKSPACE) return pointer_back();
        for (size_t i = 0; i < SDL_arraysize(menu_keys); i++) if (menu_keys[i].key == k) return menu_keys[i].bit;
        return 0;
    }
    for (int i = 0; i < KEY_DOES; i++) if (chosen.bound[SET_KEYS][i] == k) return bits[i];
    if (is_enter(k) || k == SDL_SCANCODE_ESCAPE) return PAD_START;
    return k == SDL_SCANCODE_UP ? PAD_UP : k == SDL_SCANCODE_DOWN ? PAD_DOWN : k == SDL_SCANCODE_LEFT ? PAD_LEFT : k == SDL_SCANCODE_RIGHT ? PAD_RIGHT : 0;
}
static unsigned int pad_meaning(int player, int look, int control, int menu) {
    if (menu) return menu_pad(look, control);
    if (control == CONTROL_START) return PAD_START;
    if (control >= CONTROL_UP && control <= CONTROL_RIGHT) return bits[DO_UP + control - CONTROL_UP];
    for (int i = 0; i < PAD_DOES; i++) if (chosen.bound[player > 1 ? 1 : player][i] == control) return bits[i];
    return 0;
}

/* The button that was pressed goes to whoever listens, and to nobody else. */
static int hears(void) {
    if (listening < 0) return 0;
    if (listening == SET_KEYS) {
        for (int k = 1; k < SDL_SCANCODE_COUNT; k++) if (key_tapped[k]) {
            if (is_enter(k) || (k >= SDL_SCANCODE_LGUI && k <= SDL_SCANCODE_LGUI) || k == SDL_SCANCODE_RGUI) continue;
            heard = k == SDL_SCANCODE_ESCAPE ? HEARD_CANCEL : k; break;
        }
    } else if (key_tapped[SDL_SCANCODE_ESCAPE]) heard = HEARD_CANCEL;
    for (int i = 0; i < MOST_PADS; i++) if (device[i].here && device[i].pressed) {
        Uint32 fresh = (Uint32)device[i].pressed;
        for (int c = 0; c < CONTROLS && heard == HEARD_NOTHING; c++) if (fresh & 1u << c) {
            if (c == CONTROL_START) heard = HEARD_CANCEL;
            else if (listening != SET_KEYS && !(c >= CONTROL_UP && c <= CONTROL_RIGHT)) heard = c;
        }
    }
    if (heard == HEARD_NOTHING) return 1;
    listening = -1;
    return 1;
}
void input_listen(int set) { listening = set; heard = HEARD_NOTHING; }
int input_heard(void) { return heard; }

static void used(int i) {
    int p = device[i].player, menu = pointer_wanted();
    Uint64 t = steps;
    /* somebody else who tries out another gamepad during a fight does not become the one who plays */
    if (current[p] != i && current[p] >= 0 && !menu && t - current_at[p] < IDLE) return;
    current[p] = i; current_at[p] = t;
}
void input_used(int look) { int i = look == LOOK_TOUCH ? TOUCH : look == LOOK_REMOTE ? REMOTE : KEYBOARD; device[i].look = look; used(i); }

static unsigned int touched, touched_before;
static float touch_stick[2][2];
void input_touch(int here, unsigned int buttons, const float left[2], const float right[2]) {
    device[TOUCH].here = here; device[TOUCH].look = LOOK_TOUCH;
    if (!here && current[0] == TOUCH) current[0] = -1;       /* so the gamepad that took over is not a second player's */
    touched = here ? buttons : 0;
    memcpy(touch_stick[0], left, sizeof touch_stick[0]); memcpy(touch_stick[1], right, sizeof touch_stick[1]);
}

/* Before each step of the game: what is held on every device, and who it belongs to. */
static unsigned int now[SEATS];
void input_step(int together) {
    int menu = pointer_wanted(), second = together ? SECOND_NONE : flow_second(), more = together ? 0 : motor_seats(), open = together ? -1 : motor_seat_open();
    prepare(); steps++;
    memset(now, 0, sizeof now);
    for (int i = 0; i < MOST_PADS; i++) if (device[i].here) {
        Device* d = &device[i];
        Uint32 held = held_on(d->pad) | d->tapped, fresh = held & ~d->down;
        d->tapped = 0; d->pressed = (int)fresh; d->started = fresh >> CONTROL_START & 1; d->down = held;
    }
    if (SDL_getenv("MKD_INPUT")) {
        static int was = -1, second_was = -1;
        if (menu != was || second != second_was) fprintf(stderr, "step %d: %s, second player %d\n", (int)steps, menu ? "menu" : "play", second);
        was = menu; second_was = second;
    }
    Device* k = &device[KEYBOARD];
    k->pressed = k->started = 0;
    for (int i = 1; i < SDL_SCANCODE_COUNT; i++) if (key_tapped[i]) { k->pressed = 1; if (is_enter(i)) k->started = 1; }

    int taken = hears(), theirs = 0;
    if (second == SECOND_NONE) for (int i = 0; i < DEVICES; i++) device[i].player = 0;
    if (second == SECOND_NONE) current[1] = -1;
    for (int i = 0; i < DEVICES; i++) theirs += device[i].here && device[i].player == 1;
    if (!taken && !theirs && second != SECOND_NONE && current[0] >= 0) for (int i = 0; i <= KEYBOARD; i++) {
        if (!device[i].here || i == current[0] || !(second == SECOND_MAY ? device[i].started : device[i].pressed)) continue;
        device[i].player = 1; current[1] = i; current_at[1] = steps;
        break;
    }

    for (int p = 2; p < SEATS; p++) {      /* the third and the fourth: they come with Start as well, and whose gamepad went away gets the next one that is used */
        int may = open == p, sits = 0; if (!may && !(more >> p & 1)) { for (int i = 0; i < DEVICES; i++) if (device[i].player == p) device[i].player = 0; current[p] = -1; continue; }
        for (int i = 0; i < DEVICES; i++) sits += device[i].here && device[i].player == p;
        for (int i = 0; i <= KEYBOARD && !taken && !sits && current[0] >= 0; i++) if (device[i].here && device[i].player == 0 && i != current[0] && (may ? device[i].started : device[i].pressed)) { device[i].player = p; current[p] = i; current_at[p] = steps; sits = 1; }
    }

    for (int i = 0; i < MOST_PADS; i++) if (device[i].here) {
        Device* d = &device[i];
        if (d->pressed && !taken) used(i);
        for (int c = 0; c < CONTROLS; c++) {
            if (!(d->down & 1u << c)) { d->means[c] = 0; continue; }
            if ((Uint32)d->pressed & 1u << c) d->means[c] = taken ? 0 : pad_meaning(d->player, d->look, c, menu);
            now[d->player] |= d->means[c];
        }
    }
    if (k->pressed && !taken) used(KEYBOARD);
    for (int i = 1; i < SDL_SCANCODE_COUNT; i++) {
        if (!key_down[i] && !key_tapped[i]) { key_means[i] = 0; continue; }
        if (key_tapped[i]) key_means[i] = taken ? 0 : key_meaning(i, menu);
        now[k->player] |= key_means[i];
        key_tapped[i] = false;
    }
    if (device[TOUCH].here) {
        if (touched & ~touched_before) used(TOUCH);
        if (!taken) now[0] |= touched;
    }
    touched_before = touched;
    if (SDL_getenv("MKD_INPUT")) { static unsigned int before[SEATS]; for (int p = 0; p < SEATS; p++) { if (now[p] & ~before[p]) fprintf(stderr, "step %d: player %d presses %x\n", (int)steps, p + 1, now[p] & ~before[p]); before[p] = now[p]; } }
    for (int p = 0; p < SEATS; p++) {           /* of several gamepads, the stick that is pushed furthest */
        float best[2][2] = {{0}};
        if (p == 0 && device[TOUCH].here) memcpy(best, touch_stick, sizeof best);
        for (int i = 0; i < MOST_PADS; i++) if (device[i].here && device[i].player == p) for (int s = 0; s < 2; s++) {
            float at[2]; for (int a = 0; a < 2; a++) at[a] = SDL_GetGamepadAxis(device[i].pad, SDL_GAMEPAD_AXIS_LEFTX + s * 2 + a) / 32767.0f;
            if (hypotf(at[0], at[1]) > hypotf(best[s][0], best[s][1])) memcpy(best[s], at, sizeof at);
        }
        fight_sticks(p, best[0], best[1]);
    }
}
unsigned int input_buttons(int player) { return now[player]; }

/* Whether a control outside the game's own buttons is free for something else, such as the texture filter. */
int input_free_key(int scancode) { prepare(); for (int i = 0; i < KEY_DOES; i++) if (chosen.bound[SET_KEYS][i] == scancode) return 0; return listening < 0; }
int input_free_control(int control) { prepare(); for (int p = 0; p < 2; p++) for (int i = 0; i < PAD_DOES; i++) if (chosen.bound[p][i] == control) return 0; return listening < 0; }

/* ---- what the players see ---- */

static int pad_of(int player) {
    if (current[player] >= 0 && current[player] < MOST_PADS) return current[player];
    for (int i = 0; i < MOST_PADS; i++) if (device[i].here && device[i].player == player) return i;
    if (player == 1) for (int i = 0, n = 0; i < MOST_PADS; i++) if (device[i].here && n++) return i;       /* who may be the second one */
    return -1;
}
static int look_for_tests(void) {       /* MKD_SIGNS=keys, playstation, xbox, nintendo or remote */
    static const char* const names[] = {"keys", "playstation", "xbox", "nintendo", "remote"};
    const char* said = SDL_getenv("MKD_SIGNS");
    for (int i = 0; said && i < 5; i++) if (!SDL_strcmp(said, names[i])) return i;
    return -1;
}
int input_look(int player) {
    int said = look_for_tests();
    if (said >= 0) return said;
    int c = current[player];
    if (c >= 0) return device[c].look;
    c = pad_of(player);
    return player == 0 && c >= 0 ? device[c].look : player == 0 && device[TOUCH].here ? LOOK_TOUCH : player == 0 && device[REMOTE].here ? LOOK_REMOTE : c >= 0 ? device[c].look : LOOK_KEYS;
}
int input_pad_look(int player) { int said = look_for_tests(); if (said > LOOK_KEYS && said < LOOK_REMOTE) return said; int c = pad_of(player); return c >= 0 ? device[c].look : player == 1 && pad_of(0) >= 0 ? device[pad_of(0)].look : LOOK_XBOX; }
const char* input_pad_name(int player) { int c = pad_of(player); return c >= 0 ? SDL_GetGamepadName(device[c].pad) : 0; }

const char* input_key_name(int k) {
    static const struct { int key; const char* name; } names[] = {{SDL_SCANCODE_UP, "^up"}, {SDL_SCANCODE_DOWN, "^down"}, {SDL_SCANCODE_LEFT, "^left"}, {SDL_SCANCODE_RIGHT, "^right"},
        {SDL_SCANCODE_RETURN, "^enter"}, {SDL_SCANCODE_KP_ENTER, "^enter"}, {SDL_SCANCODE_SPACE, "^space"}, {SDL_SCANCODE_LSHIFT, "^shift"}, {SDL_SCANCODE_RSHIFT, "^shift"}, {SDL_SCANCODE_TAB, "^tab"},
        {SDL_SCANCODE_BACKSPACE, "^back"}, {SDL_SCANCODE_ESCAPE, "ESC"}, {SDL_SCANCODE_LCTRL, "CTRL"}, {SDL_SCANCODE_RCTRL, "CTRL"}, {SDL_SCANCODE_LALT, "ALT"}, {SDL_SCANCODE_RALT, "ALT"},
        {SDL_SCANCODE_CAPSLOCK, "CAPS"}, {SDL_SCANCODE_DELETE, "DEL"}, {SDL_SCANCODE_INSERT, "INS"}, {SDL_SCANCODE_HOME, "HOME"}, {SDL_SCANCODE_END, "END"}, {SDL_SCANCODE_PAGEUP, "PGUP"}, {SDL_SCANCODE_PAGEDOWN, "PGDN"},
        {SDL_SCANCODE_KP_PLUS, "N+"}, {SDL_SCANCODE_KP_MINUS, "N-"}, {SDL_SCANCODE_KP_MULTIPLY, "NX"}, {SDL_SCANCODE_KP_DIVIDE, "N/"}, {SDL_SCANCODE_KP_PERIOD, "N."}, {SDL_SCANCODE_KP_0, "N0"}};
    static char text[8];
    for (size_t i = 0; i < SDL_arraysize(names); i++) if (names[i].key == k) return names[i].name;
    if (k >= SDL_SCANCODE_KP_1 && k <= SDL_SCANCODE_KP_9) { SDL_snprintf(text, sizeof text, "N%d", k - SDL_SCANCODE_KP_1 + 1); return text; }
    const char* n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)k, SDL_KMOD_NONE, false));     /* what this keyboard has written there */
    if (*n == 0) n = SDL_GetScancodeName((SDL_Scancode)k);
    SDL_strlcpy(text, n, sizeof text);
    if ((unsigned char)n[0] == 0xC3 && ((unsigned char)n[1] == 0xA7 || (unsigned char)n[1] == 0xB1)) text[1] = (char)(n[1] - 0x20);
    return SDL_strlen(text) > 5 ? (text[5] = 0, text) : text;
}
const unsigned char* input_picture(int set, int control) {
    if (set == SET_KEYS) return button_picture(LOOK_KEYS, control, input_key_name(control));
    return button_picture(input_pad_look(set), control, 0);
}
const unsigned char* input_sign(int player, unsigned int bit, int playing) {
    int look = input_look(player);
    prepare();
    if (look == LOOK_TOUCH) {               /* the signs on the glass, and in menus the ones on the disc are to be touched */
        for (int i = 0; i < 4; i++) if (bits[i] == bit) return button_picture(LOOK_PLAYSTATION, usual_pad[i], 0);
        return 0;
    }
    if (look == LOOK_REMOTE) {
        int c = playing ? bit == PAD_3 ? CONTROL_SOUTH : bit == PAD_START ? CONTROL_START : bit == PAD_1 && flow_is_puzzle() ? CONTROL_EAST : -1
            : bit == PAD_3 ? CONTROL_SOUTH : bit == pointer_back() ? CONTROL_EAST : bit == PAD_START || bit == pointer_outfit_button() ? CONTROL_START : -1;
        return c < 0 ? 0 : button_picture(look, c, 0);
    }
    if (look == LOOK_KEYS) {
        int k = 0;
        if (playing) for (int i = 0; i < KEY_DOES; i++) { if (bits[i] == bit) k = chosen.bound[SET_KEYS][i]; }
        else if (bit == PAD_3) k = SDL_SCANCODE_RETURN;
        else if (bit == pointer_back()) k = SDL_SCANCODE_ESCAPE;
        else for (size_t i = 0; k == 0 && i < SDL_arraysize(menu_keys); i++) if (menu_keys[i].bit == bit) k = menu_keys[i].key;
        if (k == 0 && bit == PAD_START) k = SDL_SCANCODE_RETURN;
        return k ? button_picture(look, k, input_key_name(k)) : 0;
    }
    for (int c = 0; c < CONTROLS; c++) if (pad_meaning(player, look, c, !playing) == bit) return button_picture(look, c, 0);
    return 0;
}

void input_rumble(int player, int strength, int ticks) {
    int c = current[player];
    prepare();
    if (c < 0 || c >= MOST_PADS || chosen.still[player > 1 ? 1 : player]) return;
    Uint16 much = ticks ? 0xFFFF : 0;
    SDL_RumbleGamepad(device[c].pad, much, much, (Uint32)ticks * 1000 / 60);
}
