/* Plays the disc's videos: one filling the screen, and up to two in windows of the menus. */
#ifndef MKD_MOVIES_H
#define MKD_MOVIES_H
int film_start(const char* file, float volume);         /* fills the screen; 0 if there is none */
int film_step(void);                                    /* a 60th of a second; 0 when it is over */
void film_stop(void);
float film_shape(void);                                 /* its width over its height, on the screen */
const unsigned char* film_picture(int* width, int* height, int* turn);      /* 0: none is on; turn changes with the picture */

int window_film_start(int which, const char* file);     /* over and over, without sound */
int window_film_step(int which, unsigned char* pixels, int width, int height);      /* a 60th of a second; 1 when it wrote a new picture */
void window_film_stop(int which);
void films_stop(void);
#endif
