#ifndef MKD_TOUCH_H
#define MKD_TOUCH_H
/* Playing on the screen of an iPhone or iPad: a stick, buttons and the pause sign in fights and Konquest, taps in the menus. */
#include <SDL3/SDL.h>
#include "scene.h"
typedef struct TouchSign { float x, y, w, h; float part[4]; float strength; } TouchSign;      /* in points; its place in the picture of all signs, 0 to 1; 0 to 1 */
#ifdef MKD_PHONE
void touch_event(const SDL_Event* e, SDL_Window* w);
void touch_step(int gamepad);                       /* once a tick, before the next three. With a gamepad there are no buttons, but the menus can still be tapped */
unsigned int touch_buttons(void);                   /* player 1's, PAD_ bits */
int touch_sticks(float left[2], float right[2]);    /* 0: they are not used */
int touch_menu(Pointer* mouse, float at[2]);        /* what the fingers do in the menus, like a mouse; at is in the window, 0 to 1. 0: nothing */
void touch_pretend(const char* list, int tick);      /* for tests */
int touch_shown(void);                              /* the buttons are there */
int touch_signs(TouchSign* to, int most);
/* touchart.c: all signs in one picture, dots for each point; the caller frees it */
enum { SIGN_STICK, SIGN_KNOB, SIGN_1, SIGN_2, SIGN_3, SIGN_4, SIGN_BLOCK, SIGN_STYLE, SIGN_THROW, SIGN_PICK_UP, SIGN_PAUSE, SIGN_BACK, SIGN_RUN, SIGN_INTERACT, SIGN_PUNCH, SIGN_ITEMS, SIGN_SKIP, SIGN_TURN_LEFT, SIGN_TURN_RIGHT, SIGN_SUPER, SIGNS };
unsigned char* touch_picture(float dots, int* w, int* h);
void touch_part(int sign, int pressed, float part[4]);
#else
static inline int touch_shown(void) { return 0; }
#endif
#endif
