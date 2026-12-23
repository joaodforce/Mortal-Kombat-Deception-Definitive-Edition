/* The disc's files in data/, each read once and kept: no screen has to wait for a file it has seen before. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_data.h"
#include "files.h"

static DiscFile files[256];

const DiscFile* disc_file(const char* name) {
    char path[128];
    FILE* f;
    long size;
    int i = 0;
    while (i < 256 && files[i].data && strcmp(files[i].name, name)) i++;
    if (i == 256) { fprintf(stderr, "too many disc files\n"); return 0; }
    if (files[i].data) return &files[i];
    snprintf(path, sizeof path, "data/%s", name);
    f = fopen(path, "rb");
    if (f == 0) { fprintf(stderr, "missing disc file %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
    unsigned char* data = malloc(size > 0 ? size : 1);
    if (data == 0 || fread(data, 1, size, f) != (size_t)size) { fprintf(stderr, "cannot read %s\n", path); free(data); fclose(f); return 0; }
    fclose(f);
    snprintf(files[i].name, sizeof files[i].name, "%s", name);
    files[i].size = size; files[i].data = data;
    return &files[i];
}
