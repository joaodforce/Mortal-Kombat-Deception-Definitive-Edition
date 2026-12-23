/* What the game's own video code (MkMovies.cpp) and its screens ask of the console's video library. */
#include "game/settings.h"
#include "movie/MovieManager.h"
#include "rw/rwcore_types.h"
#include "runtime/mk_proc.h"
#include "movies.h"
#include "msl.h"
#include "scene.h"
#include <string.h>

extern RwRaster* RwRasterCreate(int width, int height, int depth, int flags);
void MovieShutdownSystem(void) { films_stop(); }

RwTexture* MovieNewTexture(int width, int height) {
    RwRaster* r = RwRasterCreate(width, height, 32, 0x504 | 0x80);
    RwTexture* t;
    r->unk04 = memset(malloc(width * height * 4), 0, width * height * 4); r->unk18 = width * 4; r->unk28 = width; r->unk2C = height;
    t = RwTextureCreate(r);
    t->filter_flags = 0x3302;
    strcpy(t->name, "MOVIE");
    return t;
}
void MovieDeleteTexture(RwTexture* texture) {}      /* goes with the screen */

MoviePlayer* MovieNewModeSelect(RwRaster* raster, int width, int height) {
    static int turn;
    MoviePlayer* m = calloc(1, sizeof *m);
    m->raster = raster; m->handle = (_mwMovPlayer*)(size_t)(turn ^= 1);
    return m;
}
void MoviePlayModeSelect(MoviePlayer* m, const char* path) { m->state = window_film_start((int)(size_t)m->handle, path); }
void MovieStop(MoviePlayer* m) { window_film_stop((int)(size_t)m->handle); m->state = 0; }
void MovieDelete(MoviePlayer* m) { MovieStop(m); }
int MovieIsPlaying(MoviePlayer* m) { return m->state != 0; }
int MovieUpdate(MoviePlayer* m) {
    if (m->state && window_film_step((int)(size_t)m->handle, m->raster->unk04, m->raster->unk0C, m->raster->unk10)) renderer_changed(m->raster->unk04);
    return 0;
}

/* The asking process waits here while the video plays. */
int native_film(const char* path, MovieTapoutFn enough) {
    sound_forget();
    if (!film_start(path, game_settings.volume[0])) return 0;
    while (film_step()) {
        _mkproc_sleep_ticks = 1.0f;
        aproc->vtbl->sleep();
        if (enough && enough()) break;
    }
    film_stop();
    return 1;
}
