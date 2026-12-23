#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "movie_file.h"
#include "movies.h"
#include "msl.h"

typedef struct Film { MovieFile* file; double time; int shown; } Film;     /* seconds gone, pictures shown */
static Film whole, windows[2];
static unsigned char* picture;
static int turn, heard_before, silent, wide;

static MovieFile* open_film(const char* name) {
    char path[256];
    size_t start = snprintf(path, sizeof path, "data/movies/");
    snprintf(path + start, sizeof path - start, "%s", name);
    for (char* p = path + start; *p; p++) *p = toupper(*p);     /* as setup.py names them; the game's list is not that strict */
    MovieFile* m = movie_open(path);
    if (m == 0) fprintf(stderr, "no video %s\n", path);
    return m;
}
static void close_film(Film* f) { movie_close(f->file); memset(f, 0, sizeof *f); }

/* To what screens show, the colours at half the size as the console did it. */
static void to_pixels(const unsigned char* planes[3], const int strides[2], unsigned char* out, int width, int height) {
    static unsigned char limit[1024];
    if (limit[600] == 0) for (int i = 0; i < 1024; i++) limit[i] = i < 256 ? 0 : i > 511 ? 255 : i - 256;
    for (int y = 0; y < height; y++) {
        const unsigned char *l = planes[0] + y * strides[0], *u = planes[1] + y / 2 * strides[1], *v = planes[2] + y / 2 * strides[1];
        for (int x = 0; x < width; x++, out += 4) {
            int a = (l[x] - 16) * 298 + 128, b = u[x / 2] - 128, r = v[x / 2] - 128;
            out[0] = limit[256 + ((a + 409 * r) >> 8)]; out[1] = limit[256 + ((a - 100 * b - 208 * r) >> 8)]; out[2] = limit[256 + ((a + 516 * b) >> 8)]; out[3] = 255;
        }
    }
}

/* ---- over the whole screen ---- */

static void send_sound(void) {      /* keeps half a second ready */
    short some[2 * MOVIE_SOUND];
    int n;
    while (sound_film_waiting() < SOUND_RATE / 2 && (n = movie_sound(whole.file, some))) sound_film(some, n);
}

int film_start(const char* name, float volume) {
    const char* folder = strrchr(name, '\\');
    if (folder) name = folder + 1;      /* KRYPT\V_...: ours are all in one folder */
    film_stop();
    whole.file = open_film(name);
    if (whole.file == 0) return 0;
    size_t n = strlen(name);
    wide = n > 5 && toupper(name[n - 5]) == 'W' && toupper(name[0]) != 'V';       /* LOGOW.SFD, but not the Krypt's V_... */
    picture = calloc(movie_width(whole.file) * movie_height(whole.file), 4);
    sound_film_start(volume);
    silent = !movie_has_sound(whole.file); heard_before = 0;
    send_sound();
    turn++;
    return 1;
}

int film_step(void) {
    const unsigned char* planes[3];
    int strides[2], fresh = 0;
    if (whole.file == 0) return 0;
    if (!silent) send_sound();
    /* the sound leads: the pictures follow it when they have come apart, unless nothing plays it */
    int heard = sound_film_heard();
    whole.time += 1 / 60.0;
    if (!silent && heard > heard_before && sound_film_waiting() && fabs(heard / (double)SOUND_RATE - whole.time) > 0.05) whole.time = heard / (double)SOUND_RATE;
    heard_before = heard;
    while (whole.shown <= whole.time * movie_rate(whole.file)) {
        if (!movie_next(whole.file, planes, strides)) { film_stop(); return 0; }
        whole.shown++; fresh = 1;
    }
    if (fresh) { to_pixels(planes, strides, picture, movie_width(whole.file), movie_height(whole.file)); turn++; }
    return 1;
}

void film_stop(void) {
    if (whole.file == 0) return;
    close_film(&whole);
    sound_film_start(0);
    free(picture); picture = 0;
}

float film_shape(void) { return wide ? 16 / 9.0f : 4 / 3.0f; }
const unsigned char* film_picture(int* width, int* height, int* which) {
    if (whole.file == 0) return 0;
    *width = movie_width(whole.file); *height = movie_height(whole.file); *which = turn;
    return picture;
}

/* ---- in the menus ---- */

int window_film_start(int which, const char* name) { close_film(&windows[which]); return (windows[which].file = open_film(name)) != 0; }
void window_film_stop(int which) { close_film(&windows[which]); }

/* The lower half of these videos says how solid the upper half is. */
int window_film_step(int which, unsigned char* pixels, int width, int height) {
    Film* f = &windows[which];
    const unsigned char* planes[3];
    int strides[2], fresh = 0;
    if (f->file == 0) return 0;
    f->time += 1 / 60.0;
    while (f->shown <= f->time * movie_rate(f->file)) {
        if (!movie_next(f->file, planes, strides)) {
            movie_rewind(f->file); f->time = f->shown = 0;
            if (!movie_next(f->file, planes, strides)) { close_film(f); return 0; }
        }
        f->shown++; fresh = 1;
    }
    if (!fresh || movie_width(f->file) < width || movie_height(f->file) < height) return 0;
    to_pixels(planes, strides, pixels, width, height);
    if (movie_height(f->file) >= 2 * height) for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
        int a = (planes[0][(y + height) * strides[0] + x] - 16) * 298 >> 8;
        pixels[(y * width + x) * 4 + 3] = a < 0 ? 0 : a > 255 ? 255 : a;
    }
    return 1;
}

void films_stop(void) { film_stop(); window_film_stop(0); window_film_stop(1); }
