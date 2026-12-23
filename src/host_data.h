/* First in each file whose variables are the program's own and not the game's: snapshot.c leaves this segment alone. */
#ifdef _WIN32
#pragma clang section bss=".hostb" data=".host"
#else
#pragma clang section bss="__HOST,__bss" data="__HOST,__data"
#endif
