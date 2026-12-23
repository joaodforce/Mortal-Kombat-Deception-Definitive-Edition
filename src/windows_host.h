#include <stddef.h>
/* A part of the program by its name, in whole words; 0 and no size when there is none. */
void* windows_section(const char* name, size_t* size);
/* A Direct3D shader from its text: to be freed; 0 when it does not compile. */
void* windows_compile(const char* text, size_t size, const char* name, const char* model, size_t* made);
