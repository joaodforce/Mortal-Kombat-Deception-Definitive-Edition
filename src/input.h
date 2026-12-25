#ifndef MKD_INPUT_H
#define MKD_INPUT_H
/* input.c: the keyboard, the gamepads, the Apple TV's remote and touch, and which player each belongs to. */
#include "buttons.h"

/* What a player can do in play. Each has a button of the original controller (scene.h); the names say what that is in a fight. */
enum { DO_ATTACK_1, DO_ATTACK_2, DO_ATTACK_3, DO_ATTACK_4, DO_BLOCK, DO_STYLE, DO_THROW, DO_ITEM, PAD_DOES, DO_UP = PAD_DOES, DO_DOWN, DO_LEFT, DO_RIGHT,
       DO_LOOK_UP, DO_LOOK_DOWN, DO_LOOK_LEFT, DO_LOOK_RIGHT, KEY_DOES };
/* Three sets of buttons: what each player's gamepad does, and the keyboard. */
enum { SET_PAD_1, SET_PAD_2, SET_KEYS, SETS };
enum { HEARD_NOTHING = -1, HEARD_CANCEL = -2 };

int input_bound(int set, int what);                 /* a CONTROL_ or a scancode */
void input_bind(int set, int what, int control);    /* what had this button before gets the other one */
void input_reset(int set);
int input_usual(int set);                           /* nothing was changed */
int input_gone(int player);         /* nothing is his any more, such as after his gamepad's battery was empty */
int input_seats(void);                              /* how many could play here at once, with the keyboard */
int input_vibration(int player);
void input_set_vibration(int player, int on);

int input_look(int player);                         /* LOOK_ of what this player used last */
int input_pad_look(int player);                     /* the same, but of a gamepad even if a keyboard was used */
const char* input_pad_name(int player);             /* 0: there is none */
const char* input_key_name(int scancode);           /* as button_picture() wants it */
const unsigned char* input_picture(int set, int control);
const unsigned char* input_sign(int player, unsigned int bit, int playing);     /* what this player presses for one of the PAD_ buttons, in play or in a menu; 0: keep the game's own picture */

void input_listen(int set);                         /* the next button of that set is only told here */
int input_heard(void);
void input_used(int look);                          /* by touch and the remote */
void input_rumble(int player, int strength, int ticks);
#endif
