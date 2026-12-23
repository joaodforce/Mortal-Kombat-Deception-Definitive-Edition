#ifndef MKD_CLOUD_H
#define MKD_CLOUD_H
#include <stddef.h>
/* The place that a player's devices share: iCloud (icloud.m) in a build with it, or a folder named by MKD_SYNC, for tests.
   Every device writes one piece of data under its own name and reads the others'. */
int cloud_start(void);      /* 0: there is none */
void cloud_stop(void);
int cloud_news(void);       /* 1: something may have come since this was last asked */
void cloud_put(const char* name, const void* data, size_t size);
void cloud_each(void (*with)(const void* data, size_t size));

int icloud_start(void);
void icloud_stop(void);
int icloud_news(void);
void icloud_put(const char* name, const void* data, size_t size);
void icloud_each(void (*with)(const void* data, size_t size));
#endif
