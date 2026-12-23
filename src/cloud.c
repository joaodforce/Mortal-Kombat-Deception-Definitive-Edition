/* Which shared place there is, and the one for tests: a folder. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include "host_data.h"
#include "cloud.h"

static const char* folder;
static int on;

int cloud_start(void) {
    folder = SDL_getenv("MKD_SYNC");
    if (folder) return on = 1;
#ifdef MKD_ICLOUD
    if (SDL_getenv("MKD_SAVES") == 0 || SDL_getenv("MKD_ICLOUD_TEST")) return on = icloud_start();       /* saves in a folder of their own are a test's */
#endif
    return 0;
}

void cloud_stop(void) {
#ifdef MKD_ICLOUD
    if (on && !folder) icloud_stop();
#endif
    on = 0;
}

int cloud_news(void) {
    if (!on) return 0;
#ifdef MKD_ICLOUD
    if (!folder) return icloud_news();
#endif
    return 1;
}

void cloud_put(const char* name, const void* data, size_t size) {
    char file[1024], fresh[1040];
    if (!on) return;
#ifdef MKD_ICLOUD
    if (!folder) { icloud_put(name, data, size); return; }
#endif
    snprintf(file, sizeof file, "%s/%s", folder, name); snprintf(fresh, sizeof fresh, "%s/new.%s", folder, name);
    if (!SDL_SaveFile(fresh, data, size) || !SDL_RenamePath(fresh, file)) fprintf(stderr, "cannot share saves: %s\n", SDL_GetError());
}

void cloud_each(void (*with)(const void* data, size_t size)) {
    int count = 0;
    if (!on) return;
#ifdef MKD_ICLOUD
    if (!folder) { icloud_each(with); return; }
#endif
    char** names = SDL_GlobDirectory(folder, "saves.*", 0, &count);
    for (int i = 0; i < count; i++) {
        char file[1024];
        size_t size;
        snprintf(file, sizeof file, "%s/%s", folder, names[i]);
        void* data = SDL_LoadFile(file, &size);
        if (data) with(data, size);
        SDL_free(data);
    }
    SDL_free(names);
}
