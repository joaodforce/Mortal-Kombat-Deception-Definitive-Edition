#ifndef MKD_FILES_H
#define MKD_FILES_H
#include <stddef.h>
typedef struct DiscFile { char name[64]; const unsigned char* data; size_t size; void* open; } DiscFile;     /* very large ones stay on the disk: open, and no data */
const DiscFile* disc_file(const char* name);        /* 0 if it is not there; never let go */
int disc_read(const DiscFile* file, void* to, size_t offset, size_t length);
#endif
