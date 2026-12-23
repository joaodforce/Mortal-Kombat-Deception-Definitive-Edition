/* Going from one screen to the next puts all the game's variables back to how they were at the start (flow.c).
   The console only took down the screen, so what it remembered across them is kept out of that. Online play does go back in time with it (rewind.c), and starts from a fresh one (flow.c). */
#ifndef MKD_OUTLIVE_H
#define MKD_OUTLIVE_H
#ifdef _WIN32
#define OUTLIVES __attribute__((section(".keep")))
#else
#define OUTLIVES __attribute__((section("__KEEP,__data")))
#endif
#endif
