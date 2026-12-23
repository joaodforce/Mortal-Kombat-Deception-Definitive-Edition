#ifndef MKD_MOVIE_FILE_H
#define MKD_MOVIE_FILE_H
typedef struct MovieFile MovieFile;
MovieFile* movie_open(const char* path);        /* 0 if it cannot be read */
void movie_close(MovieFile* m);
int movie_width(const MovieFile* m);
int movie_height(const MovieFile* m);
double movie_rate(const MovieFile* m);          /* pictures a second */
/* The next picture in the order they are shown: brightness and the two colour planes of half its size. 0 at the end. */
int movie_next(MovieFile* m, const unsigned char* planes[3], int strides[2]);
void movie_rewind(MovieFile* m);
int movie_has_sound(const MovieFile* m);
enum { MOVIE_SOUND = 192 };
/* The next pairs of samples, 48000 a second and at most MOVIE_SOUND; returns how many there are, 0 at the end. */
int movie_sound(MovieFile* m, short* pairs);
#endif
