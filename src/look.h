#ifndef MKD_LOOK_H
#define MKD_LOOK_H
/* flow.c: the settings that can change in the middle of a game are saved alone; nothing else that may have changed since goes with them. */
void look_save(int rules);      /* rules: also the blood and the dark fatalities */
#endif
