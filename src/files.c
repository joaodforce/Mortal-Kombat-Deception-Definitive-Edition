/* The disc's files in data/, each read once and kept: no screen has to wait for a file it has seen before.
   The two largest hold hundreds of pictures of which a screen shows a few, so those are read piece by piece. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "host_data.h"
#include "files.h"

enum { KEPT_WHOLE = 64 << 20 };
static DiscFile files[256];

const DiscFile* disc_file(const char* name) {
    char path[128];
    FILE* f;
    long size;
    int i = 0;
    while (i < 256 && files[i].size && strcmp(files[i].name, name)) i++;
    if (i == 256) { fprintf(stderr, "too many disc files\n"); return 0; }
    if (files[i].size) return &files[i];
    snprintf(path, sizeof path, "data/%s", name);
    f = fopen(path, "rb");
    if (f == 0) { fprintf(stderr, "missing disc file %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
    if (size <= 0) { fprintf(stderr, "empty disc file %s\n", path); fclose(f); return 0; }
    if (size > KEPT_WHOLE) files[i].open = f;
    else {
        unsigned char* data = malloc(size);
        if (data == 0 || fread(data, 1, size, f) != (size_t)size) { fprintf(stderr, "cannot read %s\n", path); free(data); fclose(f); return 0; }
        fclose(f);
        files[i].data = data;
    }
    snprintf(files[i].name, sizeof files[i].name, "%s", name);
    files[i].size = size;
    return &files[i];
}

int disc_read(const DiscFile* file, void* to, size_t offset, size_t length) {
    if (offset > file->size || length > file->size - offset) return 0;
    if (file->data) memcpy(to, file->data + offset, length);
    else if (fseek(file->open, (long)offset, SEEK_SET) || fread(to, 1, length, file->open) != length) { fprintf(stderr, "cannot read %s\n", file->name); return 0; }
    return 1;
}

/* Room for pictures that stay: not in the game's own memory, which is put back as it was when one goes back to the menus. */
void* picture_room(size_t size) { return calloc(size, 1); }
void picture_room_back(void* p) { free(p); }

/* A picture this build made itself, as four bytes a dot. */
unsigned char* picture_file(const char* name, int* width, int* height) {
    const DiscFile* f = disc_file(name);
    SDL_Surface *s = f && f->data ? SDL_LoadPNG_IO(SDL_IOFromConstMem(f->data, f->size), true) : 0, *plain = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : 0;
    unsigned char* p = plain ? malloc((size_t)plain->w * plain->h * 4) : 0;
    if (p) {
        for (int y = 0; y < plain->h; y++) memcpy(p + (size_t)y * plain->w * 4, (char*)plain->pixels + (size_t)y * plain->pitch, (size_t)plain->w * 4);
        *width = plain->w; *height = plain->h;
    }
    SDL_DestroySurface(plain); SDL_DestroySurface(s);
    return p;
}
