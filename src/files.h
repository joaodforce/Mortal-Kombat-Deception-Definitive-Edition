#ifndef MKD_FILES_H
#define MKD_FILES_H
#include <stddef.h>
typedef struct DiscFile { char name[64]; const unsigned char* data; size_t size; } DiscFile;
const DiscFile* disc_file(const char* name);        /* 0 if it is not there; never let go */
#endif
