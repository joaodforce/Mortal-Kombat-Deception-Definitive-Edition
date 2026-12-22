/* The sound player: what the game's sound.c asks of Midway's sound library, played from the PS2 disc's own banks. */
#ifndef MKD_MSL_H
#define MKD_MSL_H
enum { SOUND_RATE = 48000 };                        /* the PS2's */
void sound_mix(float* stereo, int frames);          /* the next frames; time passes only here */
void sound_forget(void);                            /* a rematch: everything that plays stops */
int sound_playing(void);
#endif
