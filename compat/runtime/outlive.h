/* Going from one screen to the next puts all the game's variables back to how they were at the start (flow.c).
   The console only took down the screen, so what it remembered across them is kept out of that. */
#ifndef MKD_OUTLIVE_H
#define MKD_OUTLIVE_H
#ifdef _WIN32
#define OUTLIVES __attribute__((section(".host")))
#else
#define OUTLIVES __attribute__((section("__HOST,__data")))
#endif
#endif
