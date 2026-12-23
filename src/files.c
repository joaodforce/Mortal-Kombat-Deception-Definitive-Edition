/* The disc's files in data/, each read once and kept: no screen has to wait for a file it has seen before.
   The two largest hold hundreds of pictures of which a screen shows a few, so those are read piece by piece. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
