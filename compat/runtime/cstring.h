#ifndef MKD_RUNTIME_CSTRING_H
#define MKD_RUNTIME_CSTRING_H
#include "dolphin/types.h"
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
int stricmp(const char* a, const char* b);
int strnicmp(const char* a, const char* b, size_t n);
char* strupr(char* s);
char* strlwr(char* s);
#ifdef __cplusplus
}
#endif
#endif
