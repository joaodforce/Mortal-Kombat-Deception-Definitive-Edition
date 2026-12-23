#ifndef MKD_BUTTONS_H
#define MKD_BUTTONS_H
/* buttons.c: pictures of buttons and keys, drawn by the program itself. None of them is taken from a disc. */
enum { LOOK_KEYS, LOOK_PLAYSTATION, LOOK_XBOX, LOOK_NINTENDO, LOOK_REMOTE, LOOK_TOUCH };
/* A controller's buttons by place; for keys the number is SDL's scancode. */
enum { CONTROL_SOUTH, CONTROL_EAST, CONTROL_WEST, CONTROL_NORTH, CONTROL_L1, CONTROL_R1, CONTROL_L2, CONTROL_R2, CONTROL_L3, CONTROL_R3, CONTROL_START, CONTROL_SELECT,
       CONTROL_UP, CONTROL_DOWN, CONTROL_LEFT, CONTROL_RIGHT, CONTROL_P1, CONTROL_P2, CONTROL_P3, CONTROL_P4, CONTROL_TOUCHPAD, CONTROLS };
enum { BUTTON_SIDE = 128 };
/* RGBA, BUTTON_SIDE square, the same address every time. key: what is written on a key; only for LOOK_KEYS. */
const unsigned char* button_picture(int look, int control, const char* key);
#endif
