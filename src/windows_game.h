/* Built into every game-side file for Windows. */
#ifndef MKD_WINDOWS_GAME_H
#define MKD_WINDOWS_GAME_H
/* Windows' own longjmp goes back call by call and does not know the game's processes, each with a stack of its own. */
#ifndef __cplusplus
#include <setjmp.h>
int native_setjmp(void* buf) __attribute__((returns_twice));
void native_longjmp(void* buf, int value) __attribute__((noreturn));
#undef setjmp
#undef _setjmp
#undef longjmp
#undef _longjmp
#define setjmp(b) native_setjmp(b)
#define _setjmp(b) native_setjmp(b)
#define longjmp(b, v) native_longjmp(b, v)
#define _longjmp(b, v) native_longjmp(b, v)
#endif
#include <stddef.h>
#ifdef __cplusplus
extern "C"
#endif
void* memmem(const void* in, size_t size, const void* what, size_t length);
#endif
