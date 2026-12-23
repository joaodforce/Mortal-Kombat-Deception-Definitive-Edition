#ifndef MKD_INPUT_HOST_H
#define MKD_INPUT_HOST_H
/* The part of input.c that main.c drives. */
#include <SDL3/SDL.h>
void input_event(const SDL_Event* e, int on_tv);
void input_step(int together);          /* before each step of the game; together: online, where every device is this player's */
void input_touch(int here, unsigned int buttons, const float left[2], const float right[2]);       /* a phone's touch buttons, before input_step(); not here: a gamepad took over */
unsigned int input_buttons(int player);
SDL_Gamepad* input_remote(void);        /* the Apple TV's, or 0 */
int input_pads(void);                   /* how many gamepads there are */
int input_lost(void);                   /* once after a gamepad that was in use went away */
int input_free_key(int scancode), input_free_control(int control);
#endif
